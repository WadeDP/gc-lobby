modded class GC_AdminSession
{
	protected ref map<int, float> m_mAdminMessageTimes = new map<int, float>();
	protected int m_iAdminMessageSequence;
	protected ref GC_AdminBanService m_AdminBanService;
	protected ref array<ref GC_AdminSessionPlayer> m_aModerationHistory = {};
	static const int STATUS_FPS_CAPACITY = 60;
	protected ref array<int> m_aStatusFPS = {};
	protected int m_iStatusFPSRevision;

	//------------------------------------------------------------------------------------------------
	bool CanSendMessage(int requesterId)
	{
		float previous;
		return !m_mAdminMessageTimes.Find(requesterId, previous) || GetGame().GetWorld().GetWorldTime() - previous >= 500;
	}

	//------------------------------------------------------------------------------------------------
	void MarkMessageSent(int requesterId)
	{
		m_mAdminMessageTimes.Set(requesterId, GetGame().GetWorld().GetWorldTime());
	}

	//------------------------------------------------------------------------------------------------
	int NextMessageId()
	{
		return ++m_iAdminMessageSequence;
	}

	//------------------------------------------------------------------------------------------------
	protected int FindRecipient(string identity)
	{
		if (identity.IsEmpty() || identity == UUID.NULL_UUID)
			return -1;

		array<int> players = {};
		GetGame().GetPlayerManager().GetPlayers(players);
		foreach (int id : players)
		{
			if (PlayerIdentity(id) == identity)
				return id;
		}
		return -1;
	}

	//------------------------------------------------------------------------------------------------
	void StartModeration()
	{
		RecordStatusFPS();
		GetGame().GetCallqueue().CallLater(RecordStatusFPS, 5000, true);
	}

	//------------------------------------------------------------------------------------------------
	void StopModeration()
	{
		GetGame().GetCallqueue().Remove(RecordStatusFPS);
		if (m_AdminBanService)
			m_AdminBanService.Shutdown();
	}

	//------------------------------------------------------------------------------------------------
	protected void RecordStatusFPS()
	{
		if (!Replication.IsServer() || GetManager() != this)
			return;

		if (m_aStatusFPS.Count() >= STATUS_FPS_CAPACITY)
			m_aStatusFPS.RemoveOrdered(0);
		m_aStatusFPS.Insert(Math.Round(System.GetFPS()));
		m_iStatusFPSRevision++;
	}

	//------------------------------------------------------------------------------------------------
	int GetStatusFPSHistory(int knownRevision, out array<int> samples)
	{
		samples = {};
		if (knownRevision != m_iStatusFPSRevision)
			samples.Copy(m_aStatusFPS);

		return m_iStatusFPSRevision;
	}

	//------------------------------------------------------------------------------------------------
	//! Resolve the current audience on authority, independently of streamed characters or lobby slots.
	bool GC_GetFactionPlayers(string factionKey, out array<int> players, out array<string> identities)
	{
		players = {};
		identities = {};
		if (!Replication.IsServer() || GetManager() != this || factionKey.IsEmpty())
			return false;
		SCR_FactionManager factions = SCR_FactionManager.Cast(GetGame().GetFactionManager());
		if (!factions)
			return false;
		Faction faction = factions.GetFactionByKey(factionKey);
		if (!faction)
			return false;
		array<int> connected = {};
		GetGame().GetPlayerManager().GetPlayers(connected);
		foreach (int playerId : connected)
		{
			if (factions.GetPlayerFaction(playerId) != faction)
				continue;
			players.Insert(playerId);
			identities.Insert(PlayerIdentity(playerId));
		}
		return true;
	}

	//------------------------------------------------------------------------------------------------
	//! Resolve announcement recipients on authority. Admin chat uses native channels.
	string SendAdminMessage(int requesterId, GC_EAdminMessageAudience audience, string message, array<string> selectedIdentities, string factionKey = "", out int sentCount = 0, bool warning = false)
	{
		sentCount = 0;
		message.TrimInPlace();
		string target = string.Format("audience=%1 faction=%2 length=%3", audience, factionKey, message.Length());
		if (!AuthorizeAdminAction(requesterId, "message-send", target))
			return "rejected-not-logged-in";
		string outcome = "rejected-message";
		if (message.IsEmpty() || message.Length() > 512 || message.Contains("<") || message.Contains(">"))
		{
			GC_AdminActionLogger.Log(requesterId, "message-send", target, outcome);
			return outcome;
		}
		if (!CanSendMessage(requesterId))
		{
			GC_AdminActionLogger.Log(requesterId, "message-send", target, "rejected-rate-limit");
			return "rejected-rate-limit";
		}

		array<int> recipients = {};
		if (audience == GC_EAdminMessageAudience.SELECTED_PLAYERS)
		{
			if (!selectedIdentities || selectedIdentities.IsEmpty() || selectedIdentities.Count() > 64)
			{
				GC_AdminActionLogger.Log(requesterId, "message-send", target, "rejected-recipients");
				return "rejected-recipients";
			}
			foreach (string identity : selectedIdentities)
			{
				int playerId = FindRecipient(identity);
				if (playerId <= 0)
				{
					GC_AdminActionLogger.Log(requesterId, "message-send", target, "rejected-stale-recipient");
					return "rejected-stale-recipient";
				}
				if (!recipients.Contains(playerId))
					recipients.Insert(playerId);
			}
		}
		else if (audience == GC_EAdminMessageAudience.ALL_PLAYERS)
		{
			GetGame().GetPlayerManager().GetPlayers(recipients);
		}
		else if (audience == GC_EAdminMessageAudience.FACTION)
		{
			array<string> identities;
			if (!GC_GetFactionPlayers(factionKey, recipients, identities))
			{
				GC_AdminActionLogger.Log(requesterId, "message-send", target, "rejected-faction");
				return "rejected-faction";
			}
		}
		else
		{
			GC_AdminActionLogger.Log(requesterId, "message-send", target, "rejected-audience");
			return "rejected-audience";
		}

		if (recipients.IsEmpty())
		{
			GC_AdminActionLogger.Log(requesterId, "message-send", target, "rejected-empty-audience");
			return "rejected-empty-audience";
		}
		target += " players=";
		foreach (int targetId : recipients)
			target += string.Format("%1,", targetId);
		MarkMessageSent(requesterId);
		int messageId = NextMessageId();
		int sent;
		string senderName = GetGame().GetPlayerManager().GetPlayerName(requesterId);
		foreach (int recipientId : recipients)
		{
			SCR_PlayerController controller = SCR_PlayerController.Cast(GetGame().GetPlayerManager().GetPlayerController(recipientId));
			if (!controller)
				continue;
			controller.DeliverAdminMessage(messageId, requesterId, senderName, audience, message, false, warning);
			sent++;
		}
		outcome = string.Format("dispatched message=%1 recipients=%2 skipped=%3", messageId, sent, recipients.Count() - sent);
		sentCount = sent;
		GC_AdminActionLogger.Log(requesterId, "message-send", target, outcome);
		return outcome;
	}

	//------------------------------------------------------------------------------------------------
	//! Session history is presentation evidence, never player or permission authority.
	void RecordAdminSessionEvent(int playerId, bool connected, int cause)
	{
		if (connected)
			GC_RefreshModerationPlayer(playerId);
		else
			m_mAdminMessageTimes.Remove(playerId);
		GC_AdminLog logs = GetLog();
		if (logs)
		{
			string type = "left";
			if (connected)
				type = "joined";
			GC_SessionEvent entry = GC_AdminLog.CreateEvent(type, playerId, 0);
			foreach (GC_AdminSessionPlayer record : m_aModerationHistory)
			{
				if (record.m_iPlayerId == playerId)
				{
					entry.m_sActor = record.m_sIdentity;
					entry.m_sActorName = record.m_sName;
				}
			}
			if (!connected)
				entry.m_sDetail = "Disconnect cause " + cause.ToString();
			logs.Record(entry);
		}
		NotifyModerationChanged();
	}

	//------------------------------------------------------------------------------------------------
	//! Session display history is refreshed from live players; a missed join event cannot hide a target.
	protected void GC_RefreshModerationPlayer(int playerId)
	{
		PlayerManager players = GetGame().GetPlayerManager();
		if (!Replication.IsServer() || !players.IsPlayerConnected(playerId))
			return;
		string identity = SCR_PlayerIdentityUtils.GetPlayerIdentityId(playerId);
		GC_AdminSessionPlayer record;
		foreach (GC_AdminSessionPlayer prior : m_aModerationHistory)
		{
			if ((!identity.IsEmpty() && prior.m_sIdentity == identity)
				|| (prior.m_sIdentity.IsEmpty() && prior.m_iPlayerId == playerId))
			{
				record = prior;
				break;
			}
		}
		if (!record)
		{
			record = new GC_AdminSessionPlayer();
			m_aModerationHistory.Insert(record);
		}
		record.m_iPlayerId = playerId;
		record.m_sName = players.GetPlayerName(playerId);
		record.m_sIdentity = identity;
		record.m_sSteamId = string.Empty;
		// Installed native API; obsolete but no replacement platform-ID accessor is exposed.
		if (GetGame().GetBackendApi() && players.GetPlatformKind(playerId) == PlatformKind.STEAM)
		{
			// Read into a fresh destination rather than reusing the stored native result.
			string steamId = GetGame().GetBackendApi().GetPlayerPlatformId(playerId);
			// Reject malformed display values; never salvage an ID from concatenated text.
			bool valid = !steamId.IsEmpty() && steamId.Length() <= 20;
			for (int i; valid && i < steamId.Length(); i++)
				valid = "0123456789".Contains(steamId.Substring(i, 1));
			if (valid)
				record.m_sSteamId = steamId;
		}
	}

	//------------------------------------------------------------------------------------------------
	string ExecuteAdminPlayerAction(int requesterId, string action, int targetId, UUID expectedIdentity, string reason, int duration, int page, int requestId = 0, int expiresAt = 0)
	{
		string target = string.Format("player=%1 identity=%2 duration=%3 page=%4 reason=%5", targetId, expectedIdentity, duration, page, reason);
		target += string.Format(" name=%1 expiresAt=%2 requestId=%3", GetGame().GetPlayerManager().GetPlayerName(targetId), expiresAt, requestId);
		if (!AuthorizeAdminAction(requesterId, action, target))
			return "rejected-not-logged-in";
		if ((action == "player-ban" || action == "player-unban") && !GC_AdminSession.Cast(this).CanManageBans(requesterId))
		{
			GC_AdminActionLogger.Log(requesterId, action, target, "rejected-ban-permission", targetId, expectedIdentity);
			return "rejected-ban-permission";
		}
		if (expiresAt != 0)
		{
			int now = System.GetUnixTime();
			if (action != "player-ban" || duration != 0 || expiresAt <= now || expiresAt - now > 315360000)
			{
				GC_AdminActionLogger.Log(requesterId, action, target, "rejected-ban-expiry");
				return "rejected-ban-expiry";
			}
			duration = expiresAt - now;
		}
		string outcome = ValidateAdminPlayerAction(action, targetId, expectedIdentity, reason, duration, page);
		if (outcome.IsEmpty())
		{
			if (action == "player-kick")
			{
				GetGame().GetPlayerManager().KickPlayer(targetId, PlayerManagerKickReason.KICK);
				RecordModerationAction(expectedIdentity, "Kick requested", reason, 0);
				outcome = "dispatched-player-kick";
			}
			else
			{
				if (!m_AdminBanService)
					m_AdminBanService = new GC_AdminBanService(this);
				outcome = m_AdminBanService.Request(requesterId, action, targetId, expectedIdentity, reason, duration, page, requestId);
			}
		}
		GC_AdminActionLogger.Log(requesterId, action, target, outcome, targetId, expectedIdentity);
		return outcome;
	}

	//------------------------------------------------------------------------------------------------
	protected string ValidateAdminPlayerAction(string action, int targetId, UUID expectedIdentity, string reason, int duration, int page)
	{
		if (action != "player-kick" && action != "player-ban" && action != "player-unban" && action != "ban-list")
			return "rejected-unknown-action";
		if (action == "ban-list")
		{
			if (page < 0 || page > 100000)
				return "rejected-ban-page";
			return "";
		}
		if (!IsAdminAccountIdentity(expectedIdentity) || expectedIdentity == UUID.NULL_UUID)
			return "rejected-account-identity";
		if (action == "player-unban")
			return "";
		if ((targetId > 0 || action == "player-kick") && (!GetGame().GetPlayerManager().IsPlayerConnected(targetId)
			|| SCR_PlayerIdentityUtils.GetPlayerIdentityId(targetId) != expectedIdentity))
			return "rejected-stale-player";
		reason.TrimInPlace();
		if (reason.IsEmpty() || reason.Length() > 256 || reason.Contains("\n") || reason.Contains("\r"))
			return "rejected-admin-reason";
		SCR_PlayerController localController = SCR_PlayerController.Cast(GetGame().GetPlayerController());
		if (action == "player-kick" && localController && localController.GetPlayerId() == targetId)
			return "unsupported-local-host-kick";
		if (action == "player-ban" && (duration < 0 || duration > 315360000))
			return "rejected-ban-duration";
		return "";
	}

	//------------------------------------------------------------------------------------------------
	protected bool IsAdminAccountIdentity(string identity)
	{
		if (identity.Length() != 36)
			return false;
		string lower = identity;
		lower.ToLower();
		for (int index; index < 36; index++)
		{
			string character = lower.Substring(index, 1);
			if (index == 8 || index == 13 || index == 18 || index == 23)
			{
				if (character != "-")
					return false;
			}
			else if (!"0123456789abcdef".Contains(character))
				return false;
		}
		return true;
	}

	//------------------------------------------------------------------------------------------------
	void RecordModerationAction(string identity, string action, string reason, int expiresAt)
	{
		foreach (GC_AdminSessionPlayer record : m_aModerationHistory)
		{
			if (record.m_sIdentity != identity)
				continue;
			record.m_sAction = action;
			record.m_sReason = reason;
			record.m_iExpiresAt = expiresAt;
		}
		NotifyModerationChanged(action == "Banned" || action == "Unbanned");
	}

	//------------------------------------------------------------------------------------------------
	//! Export only a server-observed session identity; never accept client-supplied names or platform IDs.
	string CopyAdminPlayerDetails(int requesterId, UUID identity)
	{
		if (!AuthorizeAdminAction(requesterId, "copy-player-details", identity))
			return "rejected-not-logged-in";
		SCR_PlayerController controller = SCR_PlayerController.Cast(GetGame().GetPlayerManager().GetPlayerController(requesterId));
		string name;
		string steamId;
		bool known;
		foreach (GC_AdminSessionPlayer record : m_aModerationHistory)
		{
			if (record.m_sIdentity != identity)
				continue;
			known = true;
			name = record.m_sName;
			steamId = record.m_sSteamId;
			PlayerManager players = GetGame().GetPlayerManager();
			if (players.IsPlayerConnected(record.m_iPlayerId)
				&& SCR_PlayerIdentityUtils.GetPlayerIdentityId(record.m_iPlayerId) == identity)
				name = players.GetPlayerName(record.m_iPlayerId);
			break;
		}
		if (!known && m_AdminBanService)
			known = m_AdminBanService.FindObservedName(identity, name);
		if (controller && known)
		{
			if (name.IsEmpty())
				name = "Unknown player";
			// Keep the three labels unambiguous even if a displayed name contains line breaks.
			name.Replace("\r", " ");
			name.Replace("\n", " ");
			if (steamId.IsEmpty())
				steamId = "Unavailable";
			controller.SendPlayerDetailsToClipboard("Name: " + name + "\nSteam ID: " + steamId + "\nArma UID: " + identity);
			GC_AdminActionLogger.Log(requesterId, "copy-player-details", identity, "dispatched-owner-clipboard");
			return "dispatched-owner-clipboard";
		}
		GC_AdminActionLogger.Log(requesterId, "copy-player-details", identity, "rejected-unknown-identity");
		return "rejected-unknown-identity";
	}

	//------------------------------------------------------------------------------------------------
	protected void NotifyModerationChanged(bool bansChanged = false)
	{
		if (!Replication.IsServer() || GetManager() != this)
			return;
		array<int> players = {};
		GetGame().GetPlayerManager().GetPlayers(players);
		foreach (int playerId : players)
		{
			SCR_PlayerController controller = SCR_PlayerController.Cast(GetGame().GetPlayerManager().GetPlayerController(playerId));
			if (controller)
				controller.SendModerationChanged(bansChanged);
		}
	}

	//------------------------------------------------------------------------------------------------
	//! Session history aliases for authenticated log searches; never changes player identity.
	void GetAdminLogSearchIdentities(string query, out array<string> identities)
	{
		identities = {};
		if (query.IsEmpty())
			return;
		foreach (GC_AdminSessionPlayer record : m_aModerationHistory)
		{
			string terms = record.m_sName + " " + record.m_sIdentity + " " + record.m_sSteamId;
			terms.ToLower();
			if (terms.Contains(query))
				identities.Insert(record.m_sIdentity);
		}
	}

	//------------------------------------------------------------------------------------------------
	//! Admin-only presentation snapshot. Live membership is always re-queried.
	void SendModerationSession(int requesterId, int requestId)
	{
		if (!AuthorizeAdminAction(requesterId, "moderation-session", ""))
			return;
		SCR_PlayerController controller = SCR_PlayerController.Cast(GetGame().GetPlayerManager().GetPlayerController(requesterId));
		if (!controller)
			return;
		array<string> rows = {};
		PlayerManager players = GetGame().GetPlayerManager();
		array<int> connectedPlayers = {};
		players.GetPlayers(connectedPlayers);
		foreach (int connectedPlayerId : connectedPlayers)
			GC_RefreshModerationPlayer(connectedPlayerId);
		foreach (GC_AdminSessionPlayer record : m_aModerationHistory)
		{
			bool connected = players.IsPlayerConnected(record.m_iPlayerId)
				&& SCR_PlayerIdentityUtils.GetPlayerIdentityId(record.m_iPlayerId) == record.m_sIdentity;
			string status = "Disconnected";
			int playerId;
			if (connected)
			{
				playerId = record.m_iPlayerId;
				record.m_sName = players.GetPlayerName(playerId);
				status = "Connected";
			}
			if (record.m_sAction == "Banned" && (record.m_iExpiresAt == 0 || record.m_iExpiresAt > System.GetUnixTime()))
				status = "Banned (session record)";
			rows.Insert(playerId.ToString());
			rows.Insert(record.m_sName);
			rows.Insert(record.m_sIdentity);
			rows.Insert(record.m_sSteamId);
			rows.Insert(status);
			rows.Insert(record.m_sReason);
			string expiry;
			if (record.m_sAction == "Banned")
				expiry = record.m_iExpiresAt.ToString();
			rows.Insert(expiry);
		}
		controller.SendModerationRows(rows, requestId, GC_AdminSession.Cast(this).CanManageBans(requesterId));
		GC_AdminActionLogger.Log(requesterId, "moderation-session", "", "returned");
	}

	//------------------------------------------------------------------------------------------------
	//! Shared native healing for player tools and slot-targeted recovery.
	static bool GC_HealAdminCharacter(ChimeraCharacter character)
	{
		if (!Replication.IsServer() || !character || character.FindComponent(GC_LobbySpectatorBodyComponent))
			return false;
		SCR_CharacterDamageManagerComponent damage = SCR_CharacterDamageManagerComponent.Cast(character.FindComponent(SCR_CharacterDamageManagerComponent));
		if (!damage || damage.GetState() == EDamageState.DESTROYED)
			return false;
		damage.FullHeal();
		array<HitZone> zones = {};
		damage.GetAllHitZonesInHierarchy(zones);
		if (zones.IsEmpty())
			return false;
		foreach (HitZone zone : zones)
		{
			if (zone && zone.GetDamageState() != EDamageState.UNDAMAGED)
				return false;
		}
		return true;
	}
}
