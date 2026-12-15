[ComponentEditorProps(category: "GC Lobby/Player", description: "Disables visibility and physics on the dedicated spectator body")]
class GC_LobbySpectatorBodyComponentClass : ScriptComponentClass
{
}

class GC_LobbySpectatorBodyComponent : ScriptComponent
{
	// Owner teleports replicate back later. Keep a second simultaneous jump
	// from choosing the same point before the first body has moved.
	protected vector m_vFollowDestination;
	protected float m_fFollowDestinationExpiry;
	protected int m_iVoiceSignal = -1;
	protected float m_fPreviousVoiceSignal;
	protected static const float LOWERED_VOICE_MARKER = 2;
	protected static const float SPECTATOR_VOICE_MARKER = 3;

	//------------------------------------------------------------------------------------------------
	//! Native VoN copies only a fixed set of sender signals into each stream. These
	//! invisible bodies never enter vehicles. The receive graph bypasses radio
	//! processing for both normal (3) and lowered (2) spectator speech.
	void SetLobbyVoiceLowered(bool lowered)
	{
		SignalsManagerComponent signals = SignalsManagerComponent.Cast(GetOwner().FindComponent(SignalsManagerComponent));
		if (!signals || !GC_LobbyManager.GetManager())
			return;
		if (m_iVoiceSignal < 0)
		{
			m_iVoiceSignal = signals.AddOrFindSignal("IsInPlayerVehicle");
			if (m_iVoiceSignal < 0)
				return;
			m_fPreviousVoiceSignal = signals.GetSignalValue(m_iVoiceSignal);
		}
		GetGame().GetCallqueue().Remove(SetLobbyVoiceLowered);
		if (lowered)
		{
			signals.SetSignalValue(m_iVoiceSignal, LOWERED_VOICE_MARKER);
			GetGame().GetCallqueue().CallLater(SetLobbyVoiceLowered, 250, false, false);
		}
		else
			signals.SetSignalValue(m_iVoiceSignal, SPECTATOR_VOICE_MARKER);
	}

	//------------------------------------------------------------------------------------------------
	protected void RestoreVoiceSignal()
	{
		if (m_iVoiceSignal < 0)
			return;
		GetGame().GetCallqueue().Remove(SetLobbyVoiceLowered);
		SignalsManagerComponent signals = SignalsManagerComponent.Cast(GetOwner().FindComponent(SignalsManagerComponent));
		if (signals && (signals.GetSignalValue(m_iVoiceSignal) == LOWERED_VOICE_MARKER || signals.GetSignalValue(m_iVoiceSignal) == SPECTATOR_VOICE_MARKER))
			signals.SetSignalValue(m_iVoiceSignal, m_fPreviousVoiceSignal);
		m_iVoiceSignal = -1;
	}

	//------------------------------------------------------------------------------------------------
	void ReserveFollowDestination(vector position)
	{
		m_vFollowDestination = position;
		// A dropped unreliable move must not reserve empty space indefinitely.
		m_fFollowDestinationExpiry = GetGame().GetWorld().GetWorldTime() + 1500;
	}

	//------------------------------------------------------------------------------------------------
	bool IsFollowingTo(vector position, float distanceSq)
	{
		return vector.DistanceSq(m_vFollowDestination, position) < distanceSq
			&& GetGame().GetWorld().GetWorldTime() < m_fFollowDestinationExpiry;
	}

	//------------------------------------------------------------------------------------------------
	protected void ConfigureSpectatorBody()
	{
		if (!GC_LobbyManager.GetManager())
			return;
		// Replicated character initialization restores visibility after EOnInit.
		// The call queue also runs for remote proxies without frame callbacks.
		SetLobbyVoiceLowered(false);
		GetOwner().ClearFlags(EntityFlags.VISIBLE, true);
		// Keep native storage and radio processing, but never expose an equipment
		// inventory or drive this invisible body with ordinary character controls.
		SCR_InventoryStorageManagerComponent inventory = SCR_InventoryStorageManagerComponent.Cast(GetOwner().FindComponent(SCR_InventoryStorageManagerComponent));
		if (inventory)
			inventory.AllowInventoryAccess(false);
		DisableCharacterControls();
		OnControlChanged(GetOwner(), true);
		// This dedicated body is a voice listener, never a physical participant.
		CharacterAnimationComponent animation = CharacterAnimationComponent.Cast(GetOwner().FindComponent(CharacterAnimationComponent));
		if (animation)
			animation.PhysicsEnableGravity(false);
		Physics physics = GetOwner().GetPhysics();
		if (physics)
		{
			physics.SetVelocity(vector.Zero);
			physics.SetAngularVelocity(vector.Zero);
			physics.EnableGravity(false);
			physics.ChangeSimulationState(SimulationState.NONE);
			physics.SetActive(ActiveState.INACTIVE);
			physics.SetInteractionLayer(0);
			for (int i; i < physics.GetNumGeoms(); i++)
				physics.SetGeomInteractionLayer(i, 0);
		}
		SCR_CharacterDamageManagerComponent damage = SCR_CharacterDamageManagerComponent.Cast(GetOwner().FindComponent(SCR_CharacterDamageManagerComponent));
		if (damage && Replication.IsServer())
			damage.EnableDamageHandling(false);
	}

	//------------------------------------------------------------------------------------------------
	//! Reapply when native phase/menu handling changes the local control flags.
	void DisableCharacterControls()
	{
		if (!GC_LobbyManager.GetManager())
			return;
		CharacterControllerComponent controller = CharacterControllerComponent.Cast(GetOwner().FindComponent(CharacterControllerComponent));
		if (!controller)
			return;
		controller.SetDisableMovementControls(true);
		controller.SetDisableWeaponControls(true);
		controller.SetDisableViewControls(true);
	}

	//------------------------------------------------------------------------------------------------
	//! The character registers this separate shortcut immediately before firing its possession invoker.
	protected void OnControlChanged(IEntity owner, bool controlled)
	{
		if (!controlled || owner != SCR_PlayerController.GetLocalControlledEntity() || !GC_LobbyManager.GetManager())
			return;

		SCR_CharacterControllerComponent controller = SCR_CharacterControllerComponent.Cast(owner.FindComponent(SCR_CharacterControllerComponent));
		if (controller)
			GetGame().GetInputManager().RemoveActionListener("CharacterNextWeapon", EActionTrigger.DOWN, controller.ActionNextWeapon);

		GC_LobbyWeaponSwitchingUI slots = GC_LobbyWeaponSwitchingUI.Cast(SCR_WeaponSwitchingBaseUI.GetWeaponSwitchingBaseUI());
		if (slots)
			slots.CancelForSpectator();
	}

	//------------------------------------------------------------------------------------------------
	override protected void EOnInit(IEntity owner)
	{
		SCR_CharacterControllerComponent controller = SCR_CharacterControllerComponent.Cast(owner.FindComponent(SCR_CharacterControllerComponent));
		if (controller)
			controller.m_OnControlledByPlayer.Insert(OnControlChanged);
		GetGame().GetCallqueue().CallLater(ConfigureSpectatorBody, 0);
	}

	//------------------------------------------------------------------------------------------------
	override protected void OnDelete(IEntity owner)
	{
		SCR_CharacterControllerComponent controller = SCR_CharacterControllerComponent.Cast(owner.FindComponent(SCR_CharacterControllerComponent));
		if (controller)
			controller.m_OnControlledByPlayer.Remove(OnControlChanged);
		if (GetGame())
		{
			RestoreVoiceSignal();
			GetGame().GetCallqueue().Remove(ConfigureSpectatorBody);
		}
		super.OnDelete(owner);
	}

	//------------------------------------------------------------------------------------------------
	override protected void OnPostInit(IEntity owner)
	{
		super.OnPostInit(owner);
		SetEventMask(owner, EntityEvent.INIT);
	}
}
