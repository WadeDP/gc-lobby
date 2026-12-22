//! Lobby bypasses the deploy menu that normally clears the death filter.
class GC_LobbyNoiseFilterEffect : SCR_NoiseFilterEffect
{
	protected static const ResourceName AUDIO_VARIABLES = "{A60F08955792B575}Sounds/_SharedData/Variables/GlobalVariables.conf";

	//------------------------------------------------------------------------------------------------
	override protected void DisplayControlledEntityChanged(IEntity from, IEntity to)
	{
		// Let vanilla release the previous damage listener and bind the new one first.
		super.DisplayControlledEntityChanged(from, to);
		if (!GC_LobbyGameMode.GetGameMode())
			return;

		ECharacterLifeState state = ECharacterLifeState.ALIVE;
		bool spectator = to && to.FindComponent(GC_LobbySpectatorBodyComponent);
		if (!m_bDisplaySuspended && m_pCharacterEntity && !spectator)
		{
			CharacterControllerComponent controller = m_pCharacterEntity.GetCharacterController();
			if (controller)
				state = controller.GetLifeState();
		}

		RplId previous = RplId.Invalid();
		RplId current = RplId.Invalid();
		if (from)
			previous = Replication.FindItemId(from);
		if (to)
			current = Replication.FindItemId(to);

		SetHearingState(state, string.Format("control-change fromRpl=%1 toRpl=%2 spectator=%3 suspended=%4",
			previous, current, spectator, m_bDisplaySuspended));
	}

	//------------------------------------------------------------------------------------------------
	static void SetHearingState(ECharacterLifeState state, string context)
	{
		float before = AudioSystem.GetVariableValue("CharacterLifeState", AUDIO_VARIABLES);
		bool written = AudioSystem.SetVariableByName("CharacterLifeState", state, AUDIO_VARIABLES);
		float after = AudioSystem.GetVariableValue("CharacterLifeState", AUDIO_VARIABLES);

		LogLevel severity = LogLevel.NORMAL;
		if (!written || after != state)
			severity = LogLevel.WARNING;

		PrintFormat("GC | Hearing | player=%1 event=%2 CharacterLifeState before=%3 requested=%4 after=%5 written=%6",
			SCR_PlayerController.GetLocalPlayerId(), context, before, state, after, written, level: severity);
	}
}
