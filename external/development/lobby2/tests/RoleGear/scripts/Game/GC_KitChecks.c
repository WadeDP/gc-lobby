#ifdef WORKBENCH
modded class GC_LobbyManager
{
	//------------------------------------------------------------------------------------------------
	string KitPhase(int action, int index)
	{
		GC_LobbyPlayerController pc = GC_LobbyPlayerController.Cast(GetGame().GetPlayerController());
		if (!pc)
			return "No endpoint";
		int id = pc.GetPlayerId();
		if (action == 1)
		{
			if (!TryAdvanceLobbyPhase(id, SCR_EGameModeState.SLOTTING))
				return "Slotting failed";
			if (!TryAssignPlayerToSlot(id, index))
				return "Claim failed";
			if (!TryAdvanceLobbyPhase(id, SCR_EGameModeState.BRIEFING))
				return "Briefing failed";
		}
		if (action == 2 && !TryAdvanceLobbyPhase(id, SCR_EGameModeState.GAME))
			return "Match failed";
		GC_Slot slot = GetSlotByPlayerId(id);
		IEntity body = pc.GetControlledEntity();
		if (!slot || !body)
			return "Waiting";
		if (action == 3)
			pc.GC_RequestGearOpen();
		if (action == 4)
		{
			SCR_InventoryStorageManagerComponent manager = SCR_InventoryStorageManagerComponent.Cast(body.FindComponent(SCR_InventoryStorageManagerComponent));
			if (!manager)
				return "No inventory";
			manager.OpenInventory();
		}
		SCR_InventoryMenuUI menu = SCR_InventoryMenuUI.GetInventoryMenu();
		if (action == 5 && menu)
			menu.Close();
		if (action == 6 && Replication.IsServer() && RplSession.Mode() == RplMode.None && GetGame().GetPlayerManager().GetPlayerController(id) == pc)
		{
			PlayerManager players = GetGame().GetPlayerManager();
			if (players.HasPlayerRole(id, EPlayerRole.SESSION_ADMINISTRATOR))
				players.ClearPlayerRole(id, EPlayerRole.SESSION_ADMINISTRATOR);
			if (players.HasPlayerRole(id, EPlayerRole.ADMINISTRATOR))
				players.ClearPlayerRole(id, EPlayerRole.ADMINISTRATOR);
		}
		return string.Format("role=%1 owner=%2 elapsed=%3 admin=%4 menu=%5 gear=%6", slot.GetAuthoredPrefab(), slot.GetEntity() == body, GetPhaseElapsedSeconds(), SCR_Global.IsAdmin(id), menu != null, GC_GearSession.IsActive(body));
	}
}
#endif
