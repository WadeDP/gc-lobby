class GC_AdminDuplicateGroupAction : GC_ContextMenuAction
{
	//------------------------------------------------------------------------------------------------
	override string GetGroupLabel(GC_ContextMenuContext context)
	{
		return "ADMIN";
	}

	//------------------------------------------------------------------------------------------------
	override string GetLabel(GC_ContextMenuContext context)
	{
		return "Duplicate player slots";
	}

	//------------------------------------------------------------------------------------------------
	override bool IsVisible(GC_ContextMenuContext context)
	{
		return context && context.GetTargetType() == GC_EContextTargetType.GROUP
			&& GC_LobbyManager.GetManager() && SCR_Global.IsAdmin(context.GetRequesterPlayerId());
	}

	//------------------------------------------------------------------------------------------------
	override bool CanExecute(GC_ContextMenuContext context)
	{
		if (!IsVisible(context))
			return false;

		GC_LobbyManager manager = GC_LobbyManager.GetManager();
		int count = manager.GetGroupSlotCount(context.GetGroup());
		return manager.GetLobbyPhase() != SCR_EGameModeState.POSTGAME && count > 0
			&& manager.GetSlots().Count() + count <= GC_LobbyManager.MAX_ROSTER_SLOTS;
	}

	//------------------------------------------------------------------------------------------------
	override void Execute(GC_ContextMenuContext context)
	{
		if (!CanExecute(context))
			return;

		GC_LobbyPlayerController controller = GC_LobbyPlayerController.Cast(GetGame().GetPlayerController());
		if (controller)
			controller.RequestAdminDuplicateGroup(GC_LobbyManager.GetManager().GetSlotsForGroup(context.GetGroup())[0].GetID());
	}
}
