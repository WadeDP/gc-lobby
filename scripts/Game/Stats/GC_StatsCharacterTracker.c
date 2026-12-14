//! Per-identity subscriptions. A disconnected living body retains its current-life damage history.
class GC_StatsCharacterTracker
{
	protected GC_MissionStatsComponent m_Stats;
	protected GC_StatsPlayer m_Record;
	protected int m_iPlayerId;
	protected IEntity m_Character;
	protected EventHandlerManagerComponent m_Events;
	protected SCR_CharacterControllerComponent m_Controller;
	protected SCR_DamageManagerComponent m_Damage;
	protected ref GC_StatsRole m_Role;
	protected int m_iSlotId = -1;
	protected float m_fRoleFrom;
	protected float m_fMovementFrom;
	protected vector m_vPreviousPosition;
	protected IEntity m_MovementEntity;
	protected int m_iMovementKind = -1;
	protected int m_iDamageInstigator;
	protected string m_sDamageWeapon;
	protected float m_fDamageImpactTime = -1;
	protected EntityID m_DamageCharacterId;
	protected EntityID m_RespawnVictim;
	protected EntityID m_LifeCharacterId;

	//------------------------------------------------------------------------------------------------
	void Start(GC_MissionStatsComponent stats, int playerId, GC_StatsPlayer record)
	{
		m_Stats = stats;
		m_iPlayerId = playerId;
		m_Record = record;
	}

	//------------------------------------------------------------------------------------------------
	GC_StatsPlayer GetRecord()
	{
		return m_Record;
	}

	//------------------------------------------------------------------------------------------------
	int GetPlayerId()
	{
		return m_iPlayerId;
	}

	//------------------------------------------------------------------------------------------------
	bool TracksLife(IEntity victim)
	{
		return victim && victim.GetID() == m_LifeCharacterId;
	}

	//------------------------------------------------------------------------------------------------
	void Disconnect(float until)
	{
		SyncRole(until);
		m_Role = null;
		m_iSlotId = -1;
		m_Record.SyncAssignment(until);
		m_Record.m_ActiveAssignment = null;
		m_iPlayerId = 0;
		m_MovementEntity = null;
	}

	//------------------------------------------------------------------------------------------------
	void Detach()
	{
		if (m_Events)
		{
			m_Events.RemoveScriptHandler("OnProjectileShot", this, OnShot);
			m_Events.RemoveScriptHandler("OnGrenadeThrown", this, OnGrenade);
		}
		if (m_Controller)
			m_Controller.m_OnItemUseEndedInvoker.Remove(OnItemUsed);
		if (m_Damage)
			m_Damage.GetOnDamage().Remove(OnDamage);
		m_Events = null;
		m_Controller = null;
		m_Damage = null;
		m_Character = null;
		m_MovementEntity = null;
		m_iMovementKind = -1;
		// Spectator possession can precede the game-mode death callback. Keep the
		// last impact keyed to its victim; a new body must never inherit it.
		m_fDamageImpactTime = -1;
	}

	//------------------------------------------------------------------------------------------------
	protected void Attach(IEntity character)
	{
		Detach();
		SCR_ChimeraCharacter player = SCR_ChimeraCharacter.Cast(character);
		if (!player || player.FindComponent(GC_LobbySpectatorBodyComponent))
			return;
		m_Character = player;
		m_LifeCharacterId = player.GetID();
		m_Events = EventHandlerManagerComponent.Cast(player.FindComponent(EventHandlerManagerComponent));
		if (m_Events)
		{
			m_Events.RegisterScriptHandler("OnProjectileShot", this, OnShot);
			m_Events.RegisterScriptHandler("OnGrenadeThrown", this, OnGrenade);
		}
		m_Controller = SCR_CharacterControllerComponent.Cast(player.GetCharacterController());
		if (m_Controller)
			m_Controller.m_OnItemUseEndedInvoker.Insert(OnItemUsed);
		m_Damage = SCR_DamageManagerComponent.Cast(player.FindComponent(SCR_DamageManagerComponent));
		if (m_Damage)
			m_Damage.GetOnDamage().Insert(OnDamage);
	}

	//------------------------------------------------------------------------------------------------
	void SyncRole(float until)
	{
		if (m_Role)
			m_Role.m_fSeconds += Math.Max(0, until - m_fRoleFrom);
		m_fRoleFrom = until;
	}

	//------------------------------------------------------------------------------------------------
	void UpdateRole(GC_LobbyManager manager)
	{
		SyncRole(m_Stats.GetDuration());
		GC_Slot slot = m_Stats.UpdateAssignment(m_iPlayerId, m_Record);
		if (!slot)
		{
			m_iSlotId = -1;
			m_Role = null;
			return;
		}
		if (slot.GetID() != m_iSlotId)
		{
			m_iSlotId = slot.GetID();
			m_Role = null;
			foreach (GC_StatsRole role : m_Record.m_aRoles)
			{
				if (role.m_iSlotId == m_iSlotId && role.m_sPrefab == slot.GetAuthoredPrefab())
					m_Role = role;
			}
			if (!m_Role)
			{
				m_Role = new GC_StatsRole();
				m_Role.m_iSlotId = m_iSlotId;
				m_Role.m_sPrefab = slot.GetAuthoredPrefab();
				SCR_UIInfo info = GC_Slot.GetPrefabRoleInfo(slot.GetAuthoredPrefab());
				if (info)
					m_Role.m_sName = info.GetName();
				m_Record.m_aRoles.Insert(m_Role);
			}
			if (m_Record.m_iLastSlotId != m_iSlotId)
				m_Role.m_iSelections++;
			m_Record.m_iLastSlotId = m_iSlotId;
		}
		Faction faction = manager.GetPlayerFaction(m_iPlayerId);
		if (faction && manager.GetFactionCommanderPlayerId(faction.GetFactionKey()) == m_iPlayerId)
			m_Record.m_iCommanderMissions = 1;
		SCR_AIGroup group = manager.GetPlayerGroup(m_iPlayerId);
		if (group && group.GetLeaderID() == m_iPlayerId)
			m_Record.m_iLeaderMissions = 1;
	}

	//------------------------------------------------------------------------------------------------
	void BindCharacter(IEntity character)
	{
		if (m_Character != character)
		{
			// Losing possession during reconnect does not end a living character's life.
			if (!character && m_Character && SCR_AIDamageHandling.IsAlive(m_Character))
				return;
			Attach(character);
		}
	}

	//------------------------------------------------------------------------------------------------
	bool SampleMovement(float now)
	{
		float elapsed = now - m_fMovementFrom;
		m_fMovementFrom = now;
		if (!m_Character || !SCR_AIDamageHandling.IsAlive(m_Character))
		{
			m_MovementEntity = null;
			return false;
		}
		IEntity moving = m_Character;
		int kind = 0;
		CompartmentAccessComponent access = CompartmentAccessComponent.Cast(m_Character.FindComponent(CompartmentAccessComponent));
		if (access && access.IsInCompartment())
		{
			BaseCompartmentSlot seat = access.GetCompartment();
			moving = CompartmentAccessComponent.GetVehicleIn(m_Character);
			kind = -1;
			if (moving && seat && seat.GetType() == ECompartmentType.PILOT)
			{
				kind = 1;
				if (moving.FindComponent(HelicopterControllerComponent) || moving.FindComponent(AirplaneControllerComponent))
					kind = 2;
			}
		}
		if (!moving || kind < 0)
		{
			m_MovementEntity = null;
			return true;
		}
		vector position = moving.GetOrigin();
		if (moving == m_MovementEntity && kind == m_iMovementKind && elapsed > 0)
		{
			float distance = vector.Distance(position, m_vPreviousPosition);
			float maximumSpeed = 15;
			if (kind == 1)
				maximumSpeed = 100;
			else if (kind == 2)
				maximumSpeed = 400;
			// Discard teleport-sized jumps; never convert them to credited capped distance.
			if (distance <= maximumSpeed * elapsed)
			{
				if (kind == 0)
					m_Record.m_fWalkMetres += distance;
				else if (kind == 1)
					m_Record.m_fDriveMetres += distance;
				else
					m_Record.m_fPilotMetres += distance;
			}
		}
		m_MovementEntity = moving;
		m_iMovementKind = kind;
		m_vPreviousPosition = position;
		return true;
	}

	//------------------------------------------------------------------------------------------------
	protected void OnShot(int playerId, BaseWeaponComponent weapon, IEntity projectile)
	{
		if (!m_Stats || !m_Stats.IsCollecting() || m_iPlayerId <= 0 || playerId != m_iPlayerId)
			return;
		m_Stats.EnsureAssignment(m_iPlayerId, m_Record);
		m_Record.m_iShots++;
		GC_SessionLogComponent logs = GC_SessionLogComponent.GetInstance();
		if (logs)
			logs.RecordShot("shot", playerId, weapon, projectile);
		RecordAmmo(weapon, projectile);
		m_Stats.ObserveProjectile(weapon, projectile);
	}

	//------------------------------------------------------------------------------------------------
	protected void OnGrenade(int playerId, BaseWeaponComponent weapon, IEntity projectile)
	{
		if (!m_Stats || !m_Stats.IsCollecting() || m_iPlayerId <= 0 || playerId != m_iPlayerId)
			return;
		m_Stats.EnsureAssignment(m_iPlayerId, m_Record);
		m_Record.m_iGrenades++;
		GC_SessionLogComponent logs = GC_SessionLogComponent.GetInstance();
		if (logs)
			logs.RecordShot("grenade", playerId, weapon, projectile);
		RecordAmmo(weapon, projectile);
		m_Stats.ObserveProjectile(weapon, projectile);
	}

	//------------------------------------------------------------------------------------------------
	protected void OnItemUsed(IEntity item, bool completed, ItemUseParameters parameters)
	{
		if (!m_Stats || !m_Stats.IsCollecting() || m_iPlayerId <= 0 || !item || !completed)
			return;
		SCR_ConsumableItemComponent consumable = SCR_ConsumableItemComponent.Cast(item.FindComponent(SCR_ConsumableItemComponent));
		if (!consumable || consumable.GetConsumableType() != SCR_EConsumableType.BANDAGE)
			return;
		IEntity target = consumable.GetTargetCharacter();
		if (consumable.GetCharacterOwner() == m_Character && target && target != m_Character
			&& GetGame().GetPlayerManager().GetPlayerIdFromControlledEntity(target) > 0)
		{
			m_Stats.EnsureAssignment(m_iPlayerId, m_Record);
			m_Record.m_iBandagesOthers++;
		}
	}

	//------------------------------------------------------------------------------------------------
	protected void RecordAmmo(BaseWeaponComponent weapon, IEntity projectile)
	{
		GC_StatsAssignment assignment = m_Record.m_ActiveAssignment;
		if (!assignment)
			return;
		GC_StatsAmmunition.Record(m_Stats, assignment, weapon, projectile, true);
	}

	//------------------------------------------------------------------------------------------------
	protected void OnDamage(notnull BaseDamageContext context)
	{
		if (!m_Stats || !m_Stats.IsCollecting() || context.damageType == EDamageType.HEALING
			|| context.damageType == EDamageType.REGENERATION)
			return;
		// The engine follows projectile impacts with an empty notification. It must
		// not erase the source captured by the actual impact callback.
		if (context.damageType == EDamageType.KINETIC && context.instigator
			&& context.instigator.GetInstigatorPlayerID() == m_iDamageInstigator
			&& GetGame().GetWorld().GetWorldTime() == m_fDamageImpactTime
			&& !context.damageSource && context.hitPosition.LengthSq() < 0.0001
			&& context.impactVelocity.LengthSq() < 0.0001)
			return;
		GC_SessionLogComponent logs = GC_SessionLogComponent.GetInstance();
		if (logs)
			logs.RecordDamage(context, m_Character, m_Stats, m_Record);
		// Native bleed-out Kill() emits a source-less TRUE damage notification with
		// the retained instigator. Keep that event, but do not call it a new hit.
		if (context.damageType == EDamageType.BLEEDING
			|| (context.damageType == EDamageType.TRUE && m_Character && GetDeathCause(m_Character) != "other"))
			return;
		m_iDamageInstigator = 0;
		if (context.instigator)
			m_iDamageInstigator = context.instigator.GetInstigatorPlayerID();
		m_sDamageWeapon = m_Stats.GetProjectileWeapon(context.damageSource);
		m_fDamageImpactTime = GetGame().GetWorld().GetWorldTime();
		if (m_Character)
			m_DamageCharacterId = m_Character.GetID();

	}

	//------------------------------------------------------------------------------------------------
	void MarkRespawn(IEntity victim)
	{
		if (victim)
			m_RespawnVictim = victim.GetID();
	}

	//------------------------------------------------------------------------------------------------
	string GetDeathCause(IEntity victim)
	{
		if (victim && victim.GetID() == m_RespawnVictim)
			return "respawn";
		SCR_CharacterDamageManagerComponent damage = SCR_CharacterDamageManagerComponent.Cast(victim.FindComponent(SCR_CharacterDamageManagerComponent));
		if (damage && damage.GetBloodHitZone() && damage.GetBloodHitZone().GetDamageState() == ECharacterBloodState.DESTROYED)
			return "bleeding";
		return "other";
	}

	//------------------------------------------------------------------------------------------------
	string GetDamageWeapon(int killerId, IEntity victim)
	{
		if (!victim || victim.GetID() != m_DamageCharacterId || killerId != m_iDamageInstigator)
			return string.Empty;
		return m_sDamageWeapon;
	}
}
