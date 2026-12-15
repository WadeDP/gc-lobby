//! Copy uses an identity-bound server snapshot, including disconnected session players.
class GC_AdminCopyPlayerDetailsAction : GC_ContextMenuAction
{
	//------------------------------------------------------------------------------------------------
	override string GetLabel(GC_ContextMenuContext context)
	{
		return "Copy player details";
	}

	//------------------------------------------------------------------------------------------------
	override bool IsVisible(GC_ContextMenuContext context)
	{
		return context && context.GetTargetType() == GC_EContextTargetType.MODERATION_PLAYER && CanExecute(context);
	}

	//------------------------------------------------------------------------------------------------
	override bool CanExecute(GC_ContextMenuContext context)
	{
		SCR_PlayerController local = SCR_PlayerController.Cast(GetGame().GetPlayerController());
		return context && !context.GetPlayerIdentity().IsEmpty() && GC_AdminSession.GetManager()
			&& local && SCR_Global.IsAdmin(local.GetPlayerId());
	}

	//------------------------------------------------------------------------------------------------
	override void Execute(GC_ContextMenuContext context)
	{
		SCR_PlayerController controller = SCR_PlayerController.Cast(GetGame().GetPlayerController());
		if (controller && CanExecute(context))
			controller.RequestCopyPlayerDetails(context.GetPlayerIdentity());
	}
}
