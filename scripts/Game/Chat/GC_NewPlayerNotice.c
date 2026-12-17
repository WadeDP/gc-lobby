//! A server notice uses the Admin channel style without sending chat or relaying to Discord.
class GC_NewPlayerNotice : SCR_ChatMessageGeneral
{
	void GC_NewPlayerNotice(string message, BaseChatChannel channel, int senderId, string senderName) {}
}

[BaseContainerProps(configRoot: true)]
modded class SCR_ChatPanelManager
{
	void GC_ShowNewPlayerNotice(string playerName)
	{
		BaseChatChannel channel = GC_AdminChannel();
		if (channel && GC_LobbyManager.GetManager() && GC_AdminSession.HasAccess(GetGame().GetPlayerController()))
			OnNewMessage(new GC_NewPlayerNotice(playerName + " has joined the server.", channel, -1, string.Empty));
	}
}

modded class GC_LobbyPlayerController
{
	//! Ordinary Admin chat can also reach players who recently asked for help.
	void GC_SendNewPlayerNotice(string playerName)
	{
		if (!Replication.IsServer() || !GC_LobbyManager.GetManager() || !GC_AdminSession.HasAccess(this))
			return;

		if (GetGame().GetPlayerController() == this)
			GC_RpcDoNewPlayerNotice(playerName);
		else
			Rpc(GC_RpcDoNewPlayerNotice, playerName);
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Owner)]
	protected void GC_RpcDoNewPlayerNotice(string playerName)
	{
		if (GetGame().GetPlayerController() != this || !GC_LobbyManager.GetManager())
			return;

		SCR_ChatPanelManager chat = SCR_ChatPanelManager.GetInstance();
		if (chat)
			chat.GC_ShowNewPlayerNotice(playerName);
	}
}
