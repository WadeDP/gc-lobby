//! The AI pilot consumes its own ActionManager during preparation. Frame writes
//! alone are overwritten by native AI controls. Leave unrelated characters untouched.
modded class SCR_CharacterControllerComponent
{
	GC_SeatDrive m_GC_SeatDrive;

	//------------------------------------------------------------------------------------------------
	override void OnPrepareControls(IEntity owner, ActionManager am, float dt, bool player)
	{
		if (!player && am && m_GC_SeatDrive && GC_LobbyGameMode.GetGameMode())
			m_GC_SeatDrive.PreparePilot(owner, am);

		if (player && GC_LobbyGameMode.GetGameMode())
		{
			int playerId = GetGame().GetPlayerManager().GetPlayerIdFromControlledEntity(owner);
			GC_LobbyPlayerController controller = GC_LobbyPlayerController.Cast(GetGame().GetPlayerManager().GetPlayerController(playerId));
			if (controller)
				controller.GC_FilterRestrictedActions(am);
		}
		super.OnPrepareControls(owner, am, dt, player);
	}

	//------------------------------------------------------------------------------------------------
	override bool SCR_GetDisableMovementControls()
	{
		if (GC_LobbyGameMode.GetGameMode())
		{
			int playerId = GetGame().GetPlayerManager().GetPlayerIdFromControlledEntity(GetOwner());
			GC_LobbyPlayerController controller = GC_LobbyPlayerController.Cast(GetGame().GetPlayerManager().GetPlayerController(playerId));
			if (controller && (controller.GC_IsSetupFrozen() || controller.GC_AreAdminControlsFrozen()))
				return true;
		}
		return super.SCR_GetDisableMovementControls();
	}
}
