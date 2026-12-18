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
	protected GC_LobbyManager m_VoiceManager;
	protected int m_iReceivedVoiceSlot;
	protected int m_iVoiceSender;
	protected GC_LobbyPlayerController m_VoiceListener;
	protected static const float LOWERED_VOICE_MARKER = 2;
	protected static const float SPECTATOR_VOICE_MARKER = 3;

	//------------------------------------------------------------------------------------------------
	//! Keep the current receive route for the same 500 ms as the speaking indicator.
	//! Priority can arrive after playback starts or end between packets.
	void ReceiveLobbyVoice(GC_LobbyManager manager, int playerId, int slot)
	{
		GC_LobbyPlayerController listener = GC_LobbyPlayerController.Cast(GetGame().GetPlayerController());
		if (!listener)
			return;
		if (m_VoiceManager != manager || m_iVoiceSender != playerId || m_VoiceListener != listener)
		{
			EndLobbyVoice();
			m_VoiceManager = manager;
			m_iVoiceSender = playerId;
			m_VoiceListener = listener;
			listener.m_OnLobbyVoiceReset.Insert(EndLobbyVoice);
			manager.m_OnPriorityVoiceChanged.Insert(RefreshLobbyVoiceGain);
		}
		m_iReceivedVoiceSlot = slot;
		SetLobbyVoiceLowered(manager.ShouldLowerLobbyVoice(playerId, listener.GetPlayerId(), slot));
		GetGame().GetCallqueue().Remove(EndLobbyVoice);
		GetGame().GetCallqueue().CallLater(EndLobbyVoice, 500);
	}

	//------------------------------------------------------------------------------------------------
	protected void RefreshLobbyVoiceGain()
	{
		int senderId = GetGame().GetPlayerManager().GetPlayerIdFromControlledEntity(GetOwner());
		IEntity listener = SCR_PlayerController.GetLocalControlledEntity();
		if (!m_VoiceManager || m_VoiceManager != GC_LobbyManager.GetManager() || senderId != m_iVoiceSender)
			return;
		if (!m_VoiceListener || GetGame().GetPlayerController() != m_VoiceListener)
			return;
		if (!listener || !listener.FindComponent(GC_LobbySpectatorBodyComponent))
			return;

		SetLobbyVoiceLowered(m_VoiceManager.ShouldLowerLobbyVoice(senderId, m_VoiceListener.GetPlayerId(), m_iReceivedVoiceSlot));
	}

	//------------------------------------------------------------------------------------------------
	protected void EndLobbyVoice()
	{
		if (m_VoiceManager)
			m_VoiceManager.m_OnPriorityVoiceChanged.Remove(RefreshLobbyVoiceGain);
		m_VoiceManager = null;
		if (m_VoiceListener)
			m_VoiceListener.m_OnLobbyVoiceReset.Remove(EndLobbyVoice);
		if (m_iVoiceSignal >= 0)
		{
			SignalsManagerComponent signals = SignalsManagerComponent.Cast(GetOwner().FindComponent(SignalsManagerComponent));
			if (signals && signals.GetSignalValue(m_iVoiceSignal) == LOWERED_VOICE_MARKER)
				signals.SetSignalValue(m_iVoiceSignal, SPECTATOR_VOICE_MARKER);
		}
		m_VoiceListener = null;
		GetGame().GetCallqueue().Remove(EndLobbyVoice);
	}

	//------------------------------------------------------------------------------------------------
	//! VoN copies this sender signal into each playback stream. Invisible bodies never
	//! enter vehicles, so both markers bypass radio effects and only 2 lowers gain.
	protected void SetLobbyVoiceLowered(bool lowered)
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
		if (lowered)
			signals.SetSignalValue(m_iVoiceSignal, LOWERED_VOICE_MARKER);
		else
			signals.SetSignalValue(m_iVoiceSignal, SPECTATOR_VOICE_MARKER);
	}

	//------------------------------------------------------------------------------------------------
	protected void RestoreVoiceSignal()
	{
		EndLobbyVoice();
		if (m_iVoiceSignal < 0)
			return;
		SignalsManagerComponent signals = SignalsManagerComponent.Cast(GetOwner().FindComponent(SignalsManagerComponent));
		if (signals && signals.GetSignalValue(m_iVoiceSignal) == SPECTATOR_VOICE_MARKER)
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
