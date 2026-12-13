//! The clicked row identifies the player. The CO's current assignment supplies the room.
class GC_CommanderPlayerPullAction : GC_ContextMenuAction
{
	//------------------------------------------------------------------------------------------------
	override string GetGroupLabel(GC_ContextMenuContext context)
	{
		return "#GC-Voice_Command";
	}

	//------------------------------------------------------------------------------------------------
	override string GetLabel(GC_ContextMenuContext context)
	{
		return "#GC-Voice_PullPlayer";
	}

	//------------------------------------------------------------------------------------------------
	override bool IsVisible(GC_ContextMenuContext context)
	{
		return CanExecute(context);
	}

	//------------------------------------------------------------------------------------------------
	override bool CanExecute(GC_ContextMenuContext context)
	{
		if (!context)
			return false;

		if (context.GetTargetType() == GC_EContextTargetType.SLOT)
		{
			if (!context.GetSlot() || context.GetSlot().GetPlayerId() != context.GetPlayerId())
				return false;
		}
		else if (context.GetTargetType() != GC_EContextTargetType.PLAYER)
			return false;

		GC_LobbyManager manager = GC_LobbyManager.GetManager();
		return manager && manager.CanPullPlayerVoice(context.GetRequesterPlayerId(), context.GetPlayerId(), context.GetPlayerIdentity());
	}

	//------------------------------------------------------------------------------------------------
	override void Execute(GC_ContextMenuContext context)
	{
		GC_LobbyPlayerController controller = GC_LobbyPlayerController.Cast(GetGame().GetPlayerController());
		if (controller && CanExecute(context) && controller.GetPlayerId() == context.GetRequesterPlayerId())
			controller.RequestPlayerVoicePull(context.GetPlayerId(), context.GetPlayerIdentity());
	}
}
