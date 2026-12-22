//! Lobby bypasses the deploy menu that normally clears the death filter.
class GC_LobbyNoiseFilterEffect : SCR_NoiseFilterEffect
{
	//------------------------------------------------------------------------------------------------
	override protected void DisplayControlledEntityChanged(IEntity from, IEntity to)
	{
		// Let vanilla release the previous damage listener and bind the new one first.
		super.DisplayControlledEntityChanged(from, to);
		if (!GC_LobbyGameMode.GetGameMode())
			return;

		ECharacterLifeState state = ECharacterLifeState.ALIVE;
		if (!m_bDisplaySuspended && m_pCharacterEntity && !to.FindComponent(GC_LobbySpectatorBodyComponent))
		{
			CharacterControllerComponent controller = m_pCharacterEntity.GetCharacterController();
			if (controller)
				state = controller.GetLifeState();
		}

		SetHearingState(state);
	}

	//------------------------------------------------------------------------------------------------
	static void SetHearingState(ECharacterLifeState state)
	{
		AudioSystem.SetVariableByName("CharacterLifeState", state, "{A60F08955792B575}Sounds/_SharedData/Variables/GlobalVariables.conf");
	}
}
