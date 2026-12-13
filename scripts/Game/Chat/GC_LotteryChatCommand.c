//! Only locally generated lottery notices receive the announcement styling.
class GC_LotteryChatMessage : SCR_ChatMessage
{
	void GC_LotteryChatMessage(string message) {}
}

//! Use native slash-command parsing. Unrelated modes retain their command handler.
modded class SCR_ChatPanelManager
{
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
		if (command != "join" || !GC_LobbyManager.GetManager())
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
