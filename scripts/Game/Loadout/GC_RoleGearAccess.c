//! Only the server resolves the occupied role, switches and personal stock.
modded class GC_LobbyManager
{
	[Attribute("0", UIWidgets.EditBox, "Seconds from Match start. Zero uses each player's enrolled Setup Zone timer.", "0 3600 1", category: "Role gear")]
	protected int m_iGC_RoleGearSeconds;

	protected ref map<string, int> m_mGC_GearIssues = new map<string, int>();
	protected ref map<string, ref GC_RoleGearLocker> m_mGC_GearLockers = new map<string, ref GC_RoleGearLocker>();

	//------------------------------------------------------------------------------------------------
	void GC_EnrollRoleGear(GC_LobbyPlayerController pc)
	{
		if (!Replication.IsServer() || GC_RoleGearSeconds(pc) <= 0)
			return;
		GC_ResolveRoleGear(pc, GC_LobbyPlayerController.GC_GearEntityId(pc.GetControlledEntity()));
	}

	//------------------------------------------------------------------------------------------------
	void GC_CloseRoleGear()
	{
		foreach (string key, GC_RoleGearLocker locker : m_mGC_GearLockers)
			locker.Close();
		m_mGC_GearLockers.Clear();
	}

	//------------------------------------------------------------------------------------------------
	int GC_RoleGearSeconds(GC_LobbyPlayerController controller)
	{
		if (!controller || GetManager() != this || m_bShutdown || GetLobbyPhase() != SCR_EGameModeState.GAME)
			return 0;
		IEntity body = controller.GetControlledEntity();
		if (!body || !body.FindComponent(GC_RoleGearComponent))
			return 0;
		if (m_iGC_RoleGearSeconds == 0)
			return controller.GC_SetupSecondsLeft();
		int elapsed = GetPhaseElapsedSeconds();
		if (elapsed < 0)
			return 0;
		return Math.Max(0, Math.Min(m_iGC_RoleGearSeconds, 3600) - elapsed);
	}

	//------------------------------------------------------------------------------------------------
	//! The client cannot choose a faction, recipient, quantity or allowance.
	GC_RoleGearOffer GC_ResolveRoleGear(GC_LobbyPlayerController controller, RplId bodyId)
	{
		if (!Replication.IsServer() || GC_RoleGearSeconds(controller) <= 0 || !bodyId.IsValid())
			return null;
		PlayerManager players = GetGame().GetPlayerManager();
		int id = controller.GetPlayerId();
		if (id <= 0 || !players.IsPlayerConnected(id) || players.GetPlayerController(id) != controller)
			return null;
		IEntity body = controller.GetControlledEntity();
		GC_Slot slot = GetSlotByPlayerId(id);
		Faction faction = GetPlayerFaction(id);
		if (!body || !slot || !faction || slot.GetPlayerId() != id || slot.GetEntity() != body || slot.IsKIA()
			|| slot.GetState() == GC_SlotState.DISCONNECTED || GC_LobbyPlayerController.GC_GearEntityId(body) != bodyId
			|| !SCR_AIDamageHandling.IsAlive(body))
			return null;

		string identity = SCR_PlayerIdentityUtils.GetPlayerIdentityId(id);
		if (identity.IsEmpty())
			return null;
		GC_RoleGearOffer offer = new GC_RoleGearOffer();
		offer.m_sIdentity = identity;
		offer.m_iSlot = slot.GetID();
		GC_RoleGearComponent gear = GC_RoleGearComponent.Cast(body.FindComponent(GC_RoleGearComponent));
		if (!gear)
			return null;
		gear.Resolve(this, faction.GetFactionKey(), offer);
		SCR_InventoryStorageManagerComponent inventory = SCR_InventoryStorageManagerComponent.Cast(body.FindComponent(SCR_InventoryStorageManagerComponent));
		if (!inventory)
			return null;
		GC_RoleGearLocker locker = m_mGC_GearLockers.Get(identity);
		// A mid-setup parameter change can revoke all new choices. Keep the same
		// player's originals and previous returns accessible without granting new stock.
		if (offer.m_mLimits.IsEmpty() && (!locker || locker.m_Manager != inventory))
			return null;
		if (!locker || locker.m_Manager != inventory)
		{
			if (locker)
				locker.Close();
			locker = new GC_RoleGearLocker();
			locker.Bind(this, inventory);
			m_mGC_GearLockers.Set(identity, locker);
		}
		controller.GC_BindRoleGearLock(bodyId);
		offer.m_Locker = locker;
		// A base-only item can be put back and retrieved, but never manufactured.
		foreach (ResourceName name, int count : locker.m_mBase)
			offer.m_mLimits.Set(name, Math.Max(0, offer.m_mLimits.Get(name) - count));
		return offer;
	}

	//------------------------------------------------------------------------------------------------
	int GC_GearRemaining(GC_RoleGearOffer offer, ResourceName item)
	{
		if (!offer || !offer.m_Locker)
			return 0;
		IEntity available;
		return offer.m_Locker.Stored(item, available) + Math.Max(0, offer.m_mLimits.Get(item) - m_mGC_GearIssues.Get(offer.Key(item)));
	}

	//------------------------------------------------------------------------------------------------
	//! Reserve before calling the native inventory operation, which may complete synchronously.
	bool GC_ReserveGear(GC_RoleGearOffer offer, ResourceName item)
	{
		if (!Replication.IsServer() || GetManager() != this || !offer || offer.m_mLimits.Get(item) <= m_mGC_GearIssues.Get(offer.Key(item)))
			return false;
		string key = offer.Key(item);
		m_mGC_GearIssues.Set(key, m_mGC_GearIssues.Get(key) + 1);
		return true;
	}

	//------------------------------------------------------------------------------------------------
	void GC_RefundGear(string key)
	{
		int count;
		if (Replication.IsServer() && m_mGC_GearIssues.Find(key, count) && count > 0)
			m_mGC_GearIssues.Set(key, count - 1);
	}
}

class GC_RoleGearOffer
{
	GC_RoleGearLocker m_Locker;
	int m_iMagazineWellLimit;
	string m_sIdentity;
	int m_iSlot;
	ref map<ResourceName, int> m_mLimits = new map<ResourceName, int>();

	//------------------------------------------------------------------------------------------------
	string Key(ResourceName resource)
	{
		return m_sIdentity + "/" + resource;
	}
}
