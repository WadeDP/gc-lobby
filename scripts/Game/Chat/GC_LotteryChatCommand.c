//! Only locally generated lottery notices receive the announcement styling.
class GC_LotteryChatMessage : SCR_ChatMessage
{
	void GC_LotteryChatMessage(string message) {}
}

//! Use native slash-command parsing. Unrelated modes retain their command handler.
modded class SCR_ChatPanelManager
{
	protected static const string GC_LOTTERY_COMMAND = "join";

	//------------------------------------------------------------------------------------------------
	//! Native invokers persist across sessions. Keep mode-only commands local to this list.
	void GC_CollectChatCommands(GC_ChatCompletion list, bool allowPrivateMessages)
	{
		list.Add(GC_LOTTERY_COMMAND, "Enter lottery");
		if (allowPrivateMessages)
			list.Add(GC_ChatArguments.PM, "Private message");

		foreach (string name : GetAllRegisteredCommands())
		{
			if (name != GC_ChatArguments.PM)
				list.Add(name);
		}
	}

	//------------------------------------------------------------------------------------------------
	void GC_ShowLotteryMessage(string message)
	{
		if (!GC_LobbyManager.GetManager() || message.IsEmpty())
			return;

		// Native delivery wakes the history panel without opening the editor or taking focus.
		OnNewMessage(new GC_LotteryChatMessage("SLOT LOTTERY  |  " + message));
		GC_AdminMessagePopupComponent.PlayNotificationSound();
	}

	//------------------------------------------------------------------------------------------------
	override void Internal_OnChatCommand(SCR_ChatPanel panel, string command, string otherData)
	{
		if (command == GC_ChatArguments.PM && GC_LobbyManager.GetManager())
		{
			GC_LobbyPlayerController sender = GC_LobbyPlayerController.Cast(GetGame().GetPlayerController());
			if (!sender || !panel || !panel.GC_CanUsePrivateMessages())
			{
				GC_AdminActionLogger.Log(SCR_PlayerController.GetLocalPlayerId(), "chat-pm", "chat", "rejected-admin-chat-required");
				return;
			}

			sender.GC_RequestPrivateMessage(otherData, panel.GC_SelectedRecipient());
			return;
		}

		if (command != GC_LOTTERY_COMMAND || !GC_LobbyManager.GetManager())
		{
			super.Internal_OnChatCommand(panel, command, otherData);
			return;
		}
		otherData.TrimInPlace();
		if (!otherData.IsEmpty())
		{
			GC_ShowLotteryMessage("Type /join to enter the newest open lottery.");
			return;
		}
		GC_LobbyPlayerController controller = GC_LobbyPlayerController.Cast(GetGame().GetPlayerController());
		if (controller)
			controller.RequestEnterSlotLottery();
	}
}
