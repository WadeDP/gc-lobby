class GC_DiscordChatMessage : SCR_ChatMessage
{
	void GC_DiscordChatMessage(string message) {}
}

//! Server-originated rows use native history without resubmitting text to a channel.
modded class SCR_ChatPanelManager
{
	//------------------------------------------------------------------------------------------------
	void GC_ShowDiscordChat(string message)
	{
		if (GC_LobbyManager.GetManager() && !message.IsEmpty())
			OnNewMessage(new GC_DiscordChatMessage(message));
	}
}

modded class GC_LobbyPlayerController
{
	//------------------------------------------------------------------------------------------------
	bool GC_CanReceiveGlobal()
	{
		return GC_LobbyChatMembership.CanUseGlobalChat(SCR_ChatComponent.Cast(FindComponent(SCR_ChatComponent)));
	}

	//------------------------------------------------------------------------------------------------
	void GC_SendDiscordChat(string message)
	{
		if (Replication.IsServer() && GC_CanReceiveGlobal())
			Rpc(GC_RpcDoDiscordChat, message);
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Owner)]
	protected void GC_RpcDoDiscordChat(string message)
	{
		if (GetGame().GetPlayerController() != this || !GC_CanReceiveGlobal())
			return;

		SCR_ChatPanelManager panel = SCR_ChatPanelManager.GetInstance();
		if (panel)
			panel.GC_ShowDiscordChat(message);
	}
}

class GC_ChatRelayLine
{
	string name;
	string text;
	string steamId;
	int queued;

	//------------------------------------------------------------------------------------------------
	bool SerializationSave(SaveContext context)
	{
		if (!steamId.IsEmpty() && !context.WriteValue("steamId", steamId))
			return false;

		return context.WriteValue("name", name) && context.WriteValue("text", text);
	}

	//------------------------------------------------------------------------------------------------
	bool SerializationLoad(LoadContext context)
	{
		return context.ReadValue("name", name) && context.ReadValue("text", text);
	}
}

modded class GC_LobbyManager
{
	protected ref array<ref GC_ChatRelayLine> m_aGC_GlobalChat = {};
	protected ref RestCallback m_GC_ChatCallback;
	protected RestContext m_GC_ChatContext;
	protected string m_sGC_ChatBatch;
	protected string m_sGC_ChatPayload;
	protected int m_iGC_ChatStarted;
	protected int m_iGC_ChatNext;
	protected string m_sGC_ChatStatus;
	protected bool m_bGC_GlobalQueued;
	protected bool m_bGC_GlobalConfirmed;
	protected bool m_bGC_BatchHasChat;

	//------------------------------------------------------------------------------------------------
	protected void GC_ReportChat(string status)
	{
		if (m_sGC_ChatStatus == status)
			return;

		m_sGC_ChatStatus = status;
		Print("GC | Discord chat | " + status);
	}

	//------------------------------------------------------------------------------------------------
	override void OnWorldPostProcess(World world)
	{
		super.OnWorldPostProcess(world);
		if (!Replication.IsServer() || RplSession.Mode() != RplMode.Dedicated || GetManager() != this)
			return;

		string status;
		m_GC_ChatContext = GC_MissionServerConnection.Open(status, new GC_WebsiteRoutes());
		if (m_GC_ChatContext)
			GetGame().GetCallqueue().CallLater(GC_ExchangeChat, 1500, true);
		else
			GC_ReportChat("disabled " + status);
	}

	//------------------------------------------------------------------------------------------------
	override void OnGameEnd()
	{
		GetGame().GetCallqueue().Remove(GC_ExchangeChat);
		m_GC_ChatCallback = null;
		m_GC_ChatContext = null;
		m_aGC_GlobalChat.Clear();
		super.OnGameEnd();
	}

	//------------------------------------------------------------------------------------------------
	void GC_QueueGlobalChat(BaseChatComponent component, string message)
	{
		if (!m_GC_ChatContext || !Replication.IsServer() || GetManager() != this)
			return;

		GC_LobbyPlayerController sender = GC_LobbyChatMembership.GetPlayer(component);
		if (!sender)
			return;

		message.TrimInPlace();
		if (message.IsEmpty() || message.Length() > 1500 || message.StartsWith("/") || message.StartsWith("#"))
			return;

		GC_ChatRelayLine line = new GC_ChatRelayLine();
		line.name = GetGame().GetPlayerManager().GetPlayerName(sender.GetPlayerId());
		if (line.name.IsEmpty())
			return;

		// Capture the server identity now, before a disconnect or player ID reuse.
		line.steamId = GC_PlayerPlatformIdentity.SteamId(sender.GetPlayerId());
		line.text = message;
		line.queued = System.GetUnixTime();
		if (m_aGC_GlobalChat.Count() >= 24)
			m_aGC_GlobalChat.RemoveOrdered(0);
		m_aGC_GlobalChat.Insert(line);
		if (!m_bGC_GlobalQueued)
		{
			m_bGC_GlobalQueued = true;
			Print("GC | Discord chat | first Global message queued");
		}
	}

	//------------------------------------------------------------------------------------------------
	protected void GC_ExchangeChat()
	{
		int now = System.GetUnixTime();
		if (!Replication.IsServer() || GetManager() != this || !m_GC_ChatContext || m_GC_ChatCallback || now < m_iGC_ChatNext)
			return;

		GC_SessionLogComponent logs = GC_SessionLogComponent.GetInstance();
		if (!logs || logs.GetSessionId().IsEmpty())
		{
			GC_ReportChat("waiting for session");
			return;
		}

		if (m_sGC_ChatPayload.IsEmpty() || now - m_iGC_ChatStarted > 10)
		{
			array<ref GC_ChatRelayLine> lines = {};
			while (!m_aGC_GlobalChat.IsEmpty() && lines.Count() < 2)
			{
				GC_ChatRelayLine line = m_aGC_GlobalChat[0];
				m_aGC_GlobalChat.RemoveOrdered(0);
				if (now - line.queued <= 10)
					lines.Insert(line);
			}

			m_bGC_BatchHasChat = !lines.IsEmpty();
			m_iGC_ChatStarted = now;
			m_sGC_ChatBatch = PersistenceIdUtils.Generate();
			JsonSaveContext body = new JsonSaveContext();
			body.WriteValue("session", logs.GetSessionId());
			body.WriteValue("batch", m_sGC_ChatBatch);
			body.WriteValue("messages", lines);
			m_sGC_ChatPayload = body.SaveToString();
		}

		m_GC_ChatCallback = new RestCallback();
		m_GC_ChatCallback.SetOnSuccess(GC_ReceiveChat);
		m_GC_ChatCallback.SetOnError(GC_ChatError);
		m_GC_ChatContext.POST(m_GC_ChatCallback, "api/game/chat", m_sGC_ChatPayload);
	}

	//------------------------------------------------------------------------------------------------
	protected void GC_ChatError(RestCallback callback)
	{
		if (callback != m_GC_ChatCallback || GetManager() != this)
			return;

		m_GC_ChatCallback = null;
		GC_ReportChat(GC_MissionServerConnection.DescribeFailure(callback, "request failed"));
		m_iGC_ChatNext = System.GetUnixTime() + 5;
	}

	//------------------------------------------------------------------------------------------------
	protected void GC_ReceiveChat(RestCallback callback)
	{
		if (!Replication.IsServer() || GetManager() != this || callback != m_GC_ChatCallback)
			return;

		if (callback.GetHttpCode() != 200)
		{
			GC_ChatError(callback);
			return;
		}

		m_GC_ChatCallback = null;
		m_sGC_ChatPayload = "";
		if (System.GetUnixTime() - m_iGC_ChatStarted > 10)
			return;

		JsonLoadContext json = new JsonLoadContext(false);
		string batch;
		array<ref GC_ChatRelayLine> messages = {};
		if (!json.LoadFromString(callback.GetData()) || !json.ReadValue("batch", batch) || batch != m_sGC_ChatBatch
			|| !json.ReadValue("messages", messages) || !messages || messages.Count() > 4)
		{
			GC_ReportChat("invalid reply");
			return;
		}

		GC_ReportChat("connected");
		if (m_bGC_BatchHasChat && !m_bGC_GlobalConfirmed)
		{
			m_bGC_GlobalConfirmed = true;
			Print("GC | Discord chat | first Global batch acknowledged");
		}
		if (messages.IsEmpty())
			return;

		PlayerManager players = GetGame().GetPlayerManager();
		array<int> ids = {};
		players.GetPlayers(ids);
		foreach (GC_ChatRelayLine line : messages)
		{
			if (!line || line.name.IsEmpty() || line.text.IsEmpty() || line.name.Length() > 220 || line.text.Length() > 1250)
				continue;

			foreach (int id : ids)
			{
				GC_LobbyPlayerController player = GC_LobbyPlayerController.Cast(players.GetPlayerController(id));
				if (player)
					player.GC_SendDiscordChat(line.name + ": " + line.text);
			}
		}
	}
}
