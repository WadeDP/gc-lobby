//! Render owner-only PMs with the native Admin row. Never publish them to the shared
//! channel, open a receive window, or submit them to the chat relay.
modded class SCR_ChatPanelManager
{
	BaseChatChannel GC_AdminChannel()
	{
		if (!m_ChatEntity)
			return null;

		for (int i = 0; i < m_ChatEntity.GetChannelsCount(); i++)
		{
			BaseChatChannel channel = m_ChatEntity.GetChannel(i);
			if (GC_LobbyAdminChatChannel.Cast(channel))
				return channel;
		}

		return null;
	}

	//------------------------------------------------------------------------------------------------
	void GC_ShowPrivateMessage(int senderId, string author, string body, bool incoming)
	{
		if (!GC_LobbyManager.GetManager())
			return;

		BaseChatChannel channel = GC_AdminChannel();
		if (!channel)
			return;

		OnNewMessage(new SCR_ChatMessageGeneral(body, channel, senderId, author));
		if (incoming)
			GC_AdminMessagePopupComponent.PlayNotificationSound();
	}
}

modded class GC_LobbyPlayerController
{
	void GC_RequestPrivateMessage(string args, string identity)
	{
		GC_LobbyManager manager = GC_LobbyManager.GetManager();
		if (!manager || GetGame().GetPlayerController() != this)
			return;

		string name;
		if (identity.IsEmpty() && GC_ChatArguments.Read(args, name) > 0)
		{
			int id = GC_ChatArguments.FindPlayer(name);
			if (id > 0)
				identity = manager.GetPlayerVoiceIdentity(id);
		}

		Rpc(GC_RpcAskPrivateMessage, args, identity);
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void GC_RpcAskPrivateMessage(string args, string expectedIdentity)
	{
		GC_LobbyManager manager = GC_LobbyManager.GetManager();
		if (!manager)
		{
			GC_AdminActionLogger.Log(GetPlayerId(), "chat-pm", "", "rejected-inactive-mode");
			return;
		}

		string error = manager.GC_SendPrivateMessage(GetPlayerId(), args, expectedIdentity);
		if (!error.IsEmpty())
			GC_DeliverPrivateMessage(-1, "PM", error, false);
	}

	//------------------------------------------------------------------------------------------------
	void GC_DeliverPrivateMessage(int senderId, string author, string message, bool incoming)
	{
		if (Replication.IsServer() && GC_LobbyManager.GetManager())
			Rpc(GC_RpcDoPrivateMessage, senderId, author, message, incoming);
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Owner)]
	protected void GC_RpcDoPrivateMessage(int senderId, string author, string message, bool incoming)
	{
		if (GetGame().GetPlayerController() != this || !GC_LobbyManager.GetManager())
			return;

		SCR_ChatPanelManager chat = SCR_ChatPanelManager.GetInstance();
		if (chat)
			chat.GC_ShowPrivateMessage(senderId, author, message, incoming);
	}
}

modded class GC_LobbyManager
{
	//! Server resolves the exact name again and checks the selected account before delivery.
	string GC_SendPrivateMessage(int requesterId, string args, string expectedIdentity)
	{
		string context = string.Format("length=%1", args.Length());
		if (!AuthorizeAdminAction(requesterId, "chat-pm", context))
			return "Admin login required.";

		if (args.Length() > 196 || args.Contains("\n") || args.Contains("\r"))
		{
			GC_AdminActionLogger.Log(requesterId, "chat-pm", context, "rejected-message");
			return "Invalid message.";
		}

		string name;
		int end = GC_ChatArguments.Read(args, name);
		string body;
		if (end > 0)
		{
			body = args.Substring(end + 1, args.Length() - end - 1);
			body.TrimInPlace();
		}

		if (name.IsEmpty() || body.IsEmpty())
		{
			GC_AdminActionLogger.Log(requesterId, "chat-pm", context, "rejected-syntax");
			return "/pm \"Player name\" message";
		}

		int id = GC_ChatArguments.FindPlayer(name);
		context += string.Format(" player=%1", id);
		if (id < 0)
		{
			GC_AdminActionLogger.Log(requesterId, "chat-pm", context, "rejected-ambiguous");
			return "Multiple players have that name.";
		}

		PlayerManager players = GetGame().GetPlayerManager();
		if (id <= 0 || expectedIdentity.IsEmpty() || !players.IsPlayerConnected(id)
			|| SCR_PlayerIdentityUtils.GetPlayerIdentityId(id) != expectedIdentity)
		{
			GC_AdminActionLogger.Log(requesterId, "chat-pm", context, "rejected-recipient");
			return "Player not found or no longer connected.";
		}

		GC_LobbyPlayerController recipient = GC_LobbyPlayerController.Cast(players.GetPlayerController(id));
		GC_LobbyPlayerController sender = GC_LobbyPlayerController.Cast(players.GetPlayerController(requesterId));
		if (!recipient || !sender)
		{
			GC_AdminActionLogger.Log(requesterId, "chat-pm", context, "rejected-controller");
			return "Player unavailable.";
		}

		float now = GetGame().GetWorld().GetWorldTime();
		float previous;
		if (m_mAdminMessageTimes.Find(requesterId, previous) && now - previous < 500)
		{
			GC_AdminActionLogger.Log(requesterId, "chat-pm", context, "rejected-rate-limit");
			return "Please wait before sending another message.";
		}

		m_mAdminMessageTimes.Set(requesterId, now);
		string author = players.GetPlayerName(requesterId);
		recipient.GC_DeliverPrivateMessage(requesterId, author, body, true);
		if (sender != recipient)
			sender.GC_DeliverPrivateMessage(requesterId, author, body, false);

		GC_AdminActionLogger.Log(requesterId, "chat-pm", context, "dispatched", id, expectedIdentity);
		return string.Empty;
	}
}
