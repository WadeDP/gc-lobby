class GC_DiscordChatMessage : SCR_ChatMessage
{
	void GC_DiscordChatMessage(string message) {}

	//------------------------------------------------------------------------------------------------
	//! An unsupported emoji changes the font of the entire native chat row.
	//! Replace pictographs once on receipt, keeping ordinary UTF-8 text and native wrapping.
	static string DisplayText(string text)
	{
		int length = text.Length();
		int start;
		string result;
		for (int i = 0; i + 2 < length; i++)
		{
			int lead = text.ToAscii(i) & 0xff;
			if (lead != 0xf0 && lead != 0xe2 && lead != 0xef)
				continue;

			// Decode only the UTF-8 prefixes used by the symbol ranges below.
			int size = 3;
			int code = ((lead & 0x0f) << 12) | ((text.ToAscii(i + 1) & 63) << 6) | (text.ToAscii(i + 2) & 63);
			if (lead == 0xf0 && i + 3 < length)
			{
				code = (code << 6) | (text.ToAscii(i + 3) & 63);
				size = 4;
			}

			bool emoji = (code >= 0x1f300 && code <= 0x1faff) || (code >= 0x1f1e6 && code <= 0x1f1ff);
			// A variation selector marks symbols such as sun and airplane for emoji presentation.
			if (lead == 0xe2 && i + 5 < length
				&& (text.ToAscii(i + 3) & 0xff) == 0xef
				&& (text.ToAscii(i + 4) & 0xff) == 0xb8
				&& (text.ToAscii(i + 5) & 0xff) == 0x8f)
				emoji = true;
			bool heart = code == 0x2764 || code == 0x2665;
			bool modifier = code == 0xfe0f || (code == 0x200d && i == start && i > 0);
			if (!emoji && !heart && !modifier)
				continue;

			if (i > start)
				result += text.Substring(start, i - start);
			if (heart)
				result += "<3";
			else if (emoji && (i > start || i == 0))
				result += "[emoji]";

			i += size - 1;
			start = i + 1;
		}

		if (!start)
			return text;
		if (start < length)
			result += text.Substring(start, length - start);
		return result;
	}
}

//! Keep authorized relay authors distinct from anonymous system rows.
class GC_DiscordAdminChatMessage : SCR_ChatMessageGeneral
{
	void GC_DiscordAdminChatMessage(string message, BaseChatChannel channel, int senderId, string senderName) {}
}

//! Server-originated rows use native history without resubmitting text to a channel.
[BaseContainerProps(configRoot: true)]
modded class SCR_ChatPanelManager
{
	//------------------------------------------------------------------------------------------------
	void GC_ShowDiscordChat(string message, bool admin, string author)
	{
		if (!GC_LobbyManager.GetManager() || message.IsEmpty())
			return;

		if (!admin)
		{
			OnNewMessage(new GC_DiscordChatMessage(GC_DiscordChatMessage.DisplayText(message)));
			return;
		}

		// Use the same channel and row style as player Admin chat, without impersonating a game player.
		BaseChatChannel channel = GC_AdminChannel();
		if (channel && !author.IsEmpty())
			OnNewMessage(new GC_DiscordAdminChatMessage(message, channel, -1, author));
	}
}

modded class GC_LobbyPlayerController
{
	protected string m_sGC_ChatPlayer;

	//------------------------------------------------------------------------------------------------
	//! Replies expire with this controller, even when a name or player ID is reused.
	string GC_ChatPlayer(bool create = false)
	{
		if (create && m_sGC_ChatPlayer.IsEmpty() && Replication.IsServer())
			m_sGC_ChatPlayer = PersistenceIdUtils.Generate();

		return m_sGC_ChatPlayer;
	}

	//------------------------------------------------------------------------------------------------
	bool GC_CanReceiveGlobal()
	{
		return GC_LobbyChatMembership.CanUseGlobalChat(SCR_ChatComponent.Cast(FindComponent(SCR_ChatComponent)));
	}

	//------------------------------------------------------------------------------------------------
	void GC_SendDiscordChat(string message, bool admin = false, string author = "")
	{
		if (!Replication.IsServer() || !GC_LobbyManager.GetManager())
			return;

		if ((admin && CanReceiveAdminChat()) || (!admin && GC_CanReceiveGlobal()))
			Rpc(GC_RpcDoDiscordChat, message, admin, author);
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Owner)]
	protected void GC_RpcDoDiscordChat(string message, bool admin, string author)
	{
		if (GetGame().GetPlayerController() != this || !GC_LobbyManager.GetManager() || (!admin && !GC_CanReceiveGlobal()))
			return;

		SCR_ChatPanelManager panel = SCR_ChatPanelManager.GetInstance();
		if (panel)
			panel.GC_ShowDiscordChat(message, admin, author);
	}
}

class GC_ChatRelayLine
{
	string player;
	string name;
	string text;
	string steamId;
	int queued;

	//------------------------------------------------------------------------------------------------
	bool SerializationSave(SaveContext context)
	{
		if (!player.IsEmpty() && !context.WriteValue("player", player))
			return false;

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

class GC_DiscordAdminLine
{
	string id;
	string name;
	string text;
	string author;
	string target;

	//------------------------------------------------------------------------------------------------
	bool IsValid()
	{
		return !author.IsEmpty() && !name.IsEmpty() && name.Length() <= 220 && !text.IsEmpty()
			&& text.Length() <= 1250 && !text.Contains("<") && !text.Contains(">");
	}

	//------------------------------------------------------------------------------------------------
	bool SerializationLoad(LoadContext context)
	{
		context.ReadValue("id", id);
		return context.ReadValue("target", target) && context.ReadValue("author", author)
			&& context.ReadValue("name", name) && context.ReadValue("text", text);
	}
}

class GC_DiscordAdminReceipt
{
	string id;
	string status;

	//------------------------------------------------------------------------------------------------
	bool SerializationSave(SaveContext context)
	{
		return context.WriteValue("id", id) && context.WriteValue("status", status);
	}
}

modded class GC_LobbyManager
{
	protected ref array<ref GC_DiscordAdminReceipt> m_aGC_AdminReceipts = {};
	protected ref array<ref GC_DiscordAdminReceipt> m_aGC_RecentDirect = {};
	protected ref array<ref GC_ChatRelayLine> m_aGC_GlobalChat = {};
	protected ref array<ref GC_ChatRelayLine> m_aGC_AdminChat = {};
	protected ref RestCallback m_GC_ChatCallback;
	protected RestContext m_GC_ChatContext;
	protected string m_sGC_ChatBatch;
	protected string m_sGC_ChatPayload;
	protected int m_iGC_ChatStarted;
	protected int m_iGC_ChatNext;
	protected int m_iGC_IdleBackoff;
	protected bool m_bGC_EmptyPoll;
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
		m_aGC_AdminChat.Clear();
		m_aGC_AdminReceipts.Clear();
		m_aGC_RecentDirect.Clear();
		super.OnGameEnd();
	}

	//------------------------------------------------------------------------------------------------
	void GC_QueueChat(BaseChatComponent component, string message, bool admin)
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
		if (admin)
			line.player = sender.GC_ChatPlayer(true);

		line.text = message;
		line.queued = System.GetUnixTime();
		array<ref GC_ChatRelayLine> queue = m_aGC_GlobalChat;
		if (admin)
			queue = m_aGC_AdminChat;

		if (queue.Count() >= 24)
			queue.RemoveOrdered(0);
		queue.Insert(line);
		if (!admin && !m_bGC_GlobalQueued)
		{
			m_bGC_GlobalQueued = true;
			Print("GC | Discord chat | first Global message queued");
		}
	}

	//------------------------------------------------------------------------------------------------
	protected array<ref GC_ChatRelayLine> GC_TakeChat(array<ref GC_ChatRelayLine> queue, int now)
	{
		array<ref GC_ChatRelayLine> lines = {};
		while (!queue.IsEmpty() && lines.Count() < 2)
		{
			GC_ChatRelayLine line = queue[0];
			queue.RemoveOrdered(0);
			if (now - line.queued <= 10)
				lines.Insert(line);
		}

		return lines;
	}

	//------------------------------------------------------------------------------------------------
	protected void GC_ExchangeChat()
	{
		int now = System.GetUnixTime();
		if (!Replication.IsServer() || GetManager() != this || !m_GC_ChatContext || m_GC_ChatCallback)
			return;

		// Wake early for new traffic, preserving any failed batch for replay.
		if (m_iGC_IdleBackoff > 5 && (!m_aGC_GlobalChat.IsEmpty() || !m_aGC_AdminChat.IsEmpty() || !m_aGC_AdminReceipts.IsEmpty()))
		{
			m_iGC_ChatNext -= m_iGC_IdleBackoff - 5;
			m_iGC_IdleBackoff = 5;
		}
		if (now < m_iGC_ChatNext)
			return;

		GC_SessionLogComponent logs = GC_SessionLogComponent.GetInstance();
		if (!logs || logs.GetSessionId().IsEmpty())
		{
			GC_ReportChat("waiting for session");
			return;
		}

		if (m_sGC_ChatPayload.IsEmpty() || now - m_iGC_ChatStarted > 10)
		{
			array<ref GC_ChatRelayLine> lines = GC_TakeChat(m_aGC_GlobalChat, now);
			array<ref GC_ChatRelayLine> adminLines = GC_TakeChat(m_aGC_AdminChat, now);
			m_bGC_BatchHasChat = !lines.IsEmpty();
			m_bGC_EmptyPoll = lines.IsEmpty() && adminLines.IsEmpty() && m_aGC_AdminReceipts.IsEmpty();
			m_iGC_ChatStarted = now;
			m_sGC_ChatBatch = PersistenceIdUtils.Generate();
			JsonSaveContext body = new JsonSaveContext();
			body.WriteValue("session", logs.GetSessionId());
			body.WriteValue("batch", m_sGC_ChatBatch);
			body.WriteValue("messages", lines);
			body.WriteValue("adminMessages", adminLines);
			body.WriteValue("adminDirect", true);
			body.WriteValue("adminReceipts", m_aGC_AdminReceipts);
			m_aGC_AdminReceipts.Clear();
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
		if (m_bGC_EmptyPoll && callback.GetHttpCode() == 503)
		{
			m_iGC_IdleBackoff = Math.Clamp(m_iGC_IdleBackoff * 2, 5, 20);
			m_iGC_ChatNext = System.GetUnixTime() + m_iGC_IdleBackoff;
		}
		else
		{
			m_iGC_IdleBackoff = 0;
			m_iGC_ChatNext = System.GetUnixTime() + 5;
		}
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

		m_iGC_IdleBackoff = 0;
		bool relayAvailable;
		if (json.ReadValue("relayAvailable", relayAvailable) && !relayAvailable)
		{
			GC_ReportChat("waiting for Discord");
			m_iGC_ChatNext = System.GetUnixTime() + 5;
			return;
		}

		GC_ReportChat("connected");
		if (m_bGC_BatchHasChat && !m_bGC_GlobalConfirmed)
		{
			m_bGC_GlobalConfirmed = true;
			Print("GC | Discord chat | first Global batch acknowledged");
		}
		array<ref GC_DiscordAdminLine> adminMessages = {};
		if (!json.ReadValue("adminMessages", adminMessages) || !adminMessages || adminMessages.Count() > 4)
			adminMessages = {};

		if (messages.IsEmpty() && adminMessages.IsEmpty())
			return;

		PlayerManager players = GetGame().GetPlayerManager();
		array<int> ids = {};
		players.GetPlayers(ids);
		foreach (GC_DiscordAdminLine adminLine : adminMessages)
		{
			if (adminLine)
				GC_DispatchDiscordAdmin(adminLine, players, ids);
		}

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

	//------------------------------------------------------------------------------------------------
	protected void GC_DispatchDiscordAdmin(GC_DiscordAdminLine line, PlayerManager players, array<int> ids)
	{
		if (!Replication.IsServer() || GetManager() != this)
			return;

		string context = "discord=" + line.author;
		if (!line.id.IsEmpty())
		{
			foreach (GC_DiscordAdminReceipt prior : m_aGC_RecentDirect)
			{
				if (prior.id != line.id)
					continue;

				if (!m_aGC_AdminReceipts.Contains(prior))
					m_aGC_AdminReceipts.Insert(prior);
				GC_AdminActionLogger.Log(0, "discord-admin-message", context, "duplicate");
				return;
			}

			GC_DiscordAdminReceipt receipt = new GC_DiscordAdminReceipt();
			receipt.id = line.id;
			int recipient;
			receipt.status = GC_DeliverDiscordDirect(line, players, ids, recipient);
			GC_AdminActionLogger.Log(0, "discord-admin-message", context, receipt.status, recipient);
			m_aGC_AdminReceipts.Insert(receipt);
			// Retain more than the relay's entire retry window, without keeping message content.
			if (m_aGC_RecentDirect.Count() >= 32)
				m_aGC_RecentDirect.RemoveOrdered(0);
			m_aGC_RecentDirect.Insert(receipt);
			return;
		}

		if (!line.IsValid())
		{
			GC_AdminActionLogger.Log(0, "discord-admin-chat", context, "rejected-message");
			return;
		}

		if (!line.target.IsEmpty())
		{
			GC_DeliverDiscordReply(line, players, ids);
			return;
		}

		int sent;
		foreach (int id : ids)
		{
			GC_LobbyPlayerController player = GC_LobbyPlayerController.Cast(players.GetPlayerController(id));
			if (!player || !players.IsPlayerConnected(id) || !player.CanReceiveAdminChat())
				continue;

			player.GC_SendDiscordChat(line.text, true, line.name);
			sent++;
		}
		GC_AdminActionLogger.Log(0, "discord-admin-chat", context, string.Format("recipients=%1", sent));
	}

	//------------------------------------------------------------------------------------------------
	//! The relay maps the referenced webhook post to the original connection, even without Steam.
	protected void GC_DeliverDiscordReply(GC_DiscordAdminLine line, PlayerManager players, array<int> ids)
	{
		string context = "discord=" + line.author;
		GC_LobbyPlayerController recipient;
		foreach (int id : ids)
		{
			GC_LobbyPlayerController player = GC_LobbyPlayerController.Cast(players.GetPlayerController(id));
			if (player && players.IsPlayerConnected(id) && player.GC_ChatPlayer() == line.target)
			{
				recipient = player;
				break;
			}
		}

		if (!recipient)
		{
			GC_AdminActionLogger.Log(0, "discord-admin-message", context, "rejected-stale-recipient");
			return;
		}

		int recipientId = recipient.GetPlayerId();
		GC_SendDiscordPopup(recipient, line.name, line.text);
		// The popup already plays the notification. Keep the PM in chat without a second sound.
		recipient.GC_DeliverPrivateMessage(-1, line.name + " (PM)", line.text, false);

		string author = line.name + " to " + players.GetPlayerName(recipientId);
		int copies = GC_CopyDiscordReply(players, ids, recipientId, author, line.text);
		context += string.Format(" player=%1 adminCopies=%2", recipientId, copies);
		GC_AdminActionLogger.Log(0, "discord-admin-message", context, "dispatched", recipientId);
	}

	//------------------------------------------------------------------------------------------------
	//! Temporary Admin chat access must never grant access to another player's replies.
	protected int GC_CopyDiscordReply(PlayerManager players, array<int> ids, int recipientId, string author, string message)
	{
		int copies;
		foreach (int id : ids)
		{
			GC_LobbyPlayerController admin = GC_LobbyPlayerController.Cast(players.GetPlayerController(id));
			if (id == recipientId || !GC_AdminSession.HasAccess(admin))
				continue;

			admin.GC_SendDiscordChat(message, true, author);
			copies++;
		}
		return copies;
	}

	//------------------------------------------------------------------------------------------------
	protected void GC_SendDiscordPopup(GC_LobbyPlayerController player, string author, string message)
	{
		GC_AdminSession admin = GC_AdminSession.GetManager();
		if (!admin)
			return;
		int messageId = admin.NextMessageId();
		player.DeliverAdminMessage(messageId, 0, author, GC_EAdminMessageAudience.SELECTED_PLAYERS, message);
	}

	//------------------------------------------------------------------------------------------------
	//! Only an authenticated relay response can enter here. Never reinterpret a failed mention as chat.
	protected string GC_DeliverDiscordDirect(GC_DiscordAdminLine line, PlayerManager players, array<int> ids, out int recipient)
	{
		if (!line.IsValid())
			return "invalid";

		bool byName = line.target.StartsWith("name:");
		if (byName)
		{
			if (line.target != "name:" + line.text)
				return "invalid";
		}
		else if (!line.target.StartsWith("steam:") || line.target.Length() != 23)
			return "invalid";

		GC_LobbyPlayerController match;
		string body = line.text;
		foreach (int id : ids)
		{
			if (!players.IsPlayerConnected(id))
				continue;

			string candidate = line.text;
			if (byName)
			{
				if (!GC_MatchDiscordName(players.GetPlayerName(id), candidate))
					continue;
			}
			else if ("steam:" + GC_PlayerPlatformIdentity.SteamId(id) != line.target)
				continue;

			// Two complete names can both prefix the same line. Never guess which was intended.
			if (match)
				return "ambiguous";

			match = GC_LobbyPlayerController.Cast(players.GetPlayerController(id));
			if (!match)
				return "not_found";

			body = candidate;
		}

		if (!match)
			return "not_found";
		if (body.IsEmpty())
			return "invalid";

		recipient = match.GetPlayerId();
		GC_SendDiscordPopup(match, line.name, body);
		return "dispatched";
	}

	//------------------------------------------------------------------------------------------------
	protected bool GC_MatchDiscordName(string name, inout string text)
	{
		name.TrimInPlace();
		if (name.IsEmpty())
			return false;

		if (text.StartsWith("\""))
			name = "\"" + name + "\"";

		int length = name.Length();
		if (text.Length() < length || (text.Length() > length && text.Get(length) != " "))
			return false;

		string prefix = text.Substring(0, length);
		prefix.ToLower();
		name.ToLower();
		if (prefix != name)
			return false;

		if (length == text.Length())
		{
			text = "";
			return true;
		}

		text = text.Substring(length, text.Length() - length);
		text.TrimInPlace();
		return true;
	}
}
