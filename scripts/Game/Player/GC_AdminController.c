//! Only the owning controller can send these requests. A separate component
//! cannot be assumed on a third-party controller prefab. No Lobby RPCs are added.
modded class SCR_PlayerController
{
	protected ref array<ref GC_AdminMessage> m_aAdminMessages = {};
	ref ScriptInvoker m_OnAdminMessagesChanged = new ScriptInvoker();
	ref ScriptInvoker m_OnAdminMessageResult = new ScriptInvoker();
	protected int m_iAdminMessageRequestId;
	//! Matches feedback to the latest action; never used as authorization.
	protected int m_iAdminActionRequestId;
	protected int m_iGC_AdminReadRequestId;
	ref ScriptInvoker m_OnAdminBanPage = new ScriptInvoker();
	ref ScriptInvoker m_OnAdminBansChanged = new ScriptInvoker();
	ref ScriptInvoker m_OnAdminActionResult = new ScriptInvoker();
	ref ScriptInvoker m_OnAdminModerationResult = new ScriptInvoker();
	ref ScriptInvoker m_OnModerationRows = new ScriptInvoker();
	ref ScriptInvoker m_OnModerationChanged = new ScriptInvoker();
	ref ScriptInvoker m_OnPlayerDetailsCopied = new ScriptInvoker();
	ref ScriptInvoker m_OnAdminPlayerToolResult = new ScriptInvoker();
	protected int m_iAdminPlayerToolRequest;

	//------------------------------------------------------------------------------------------------
	int ReserveAdminPlayerToolRequest()
	{
		m_iAdminPlayerToolRequest++;
		return m_iAdminPlayerToolRequest;
	}

	//------------------------------------------------------------------------------------------------
	void RequestAdminHeal(GC_EAdminHealScope scope, array<int> players, array<string> identities, int requestId, int radiusMeters = GC_AdminSession.GC_DEFAULT_HEAL_RADIUS, string factionKey = "")
	{
		if (GC_AdminSession.GetManager() && GetGame().GetPlayerController() == this)
			Rpc(RpcAsk_AdminHeal, scope, players, identities, requestId, radiusMeters, factionKey);
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_AdminHeal(GC_EAdminHealScope scope, array<int> players, array<string> identities, int requestId, int radiusMeters, string factionKey)
	{
		GC_AdminSession manager = GC_GetRequestSession();
		string outcome = "Admin tools are unavailable in this game mode.";
		if (manager)
			outcome = manager.GC_ExecuteAdminHeal(GetPlayerId(), scope, players, identities, requestId, radiusMeters, factionKey);
		else
			GC_AdminActionLogger.Log(GetPlayerId(), "heal", "", "rejected-inactive-mode");
		Rpc(RpcDo_AdminPlayerToolResult, requestId, outcome);
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Owner)]
	protected void RpcDo_AdminPlayerToolResult(int requestId, string outcome)
	{
		if (GetGame().GetPlayerController() == this && GC_AdminSession.HasAccess(this))
			m_OnAdminPlayerToolResult.Invoke(requestId, outcome);
	}

	//------------------------------------------------------------------------------------------------
	void SendAdminHealFeedback(string outcome)
	{
		if (!Replication.IsServer() || !GC_AdminSession.GetManager() || !GC_AdminSession.HasAccess(this))
			return;
		if (GetGame().GetPlayerController() == this)
			RpcDo_AdminHealFeedback(outcome);
		else
			Rpc(RpcDo_AdminHealFeedback, outcome);
	}

	[RplRpc(RplChannel.Reliable, RplRcver.Owner)]
	protected void RpcDo_AdminHealFeedback(string outcome)
	{
		if (GetGame().GetPlayerController() == this && GC_AdminSession.HasAccess(this))
			ShowLocalFrameworkMessage("Heal", outcome, false, GC_EAdminMessageAudience.ADMINS);
	}

	//------------------------------------------------------------------------------------------------
	int NextAdminMessageRequestId()
	{
		m_iAdminMessageRequestId++;
		return m_iAdminMessageRequestId;
	}

	//------------------------------------------------------------------------------------------------
	void RequestAdminMessage(GC_EAdminMessageAudience audience, string message, array<string> selectedIdentities, int requestId = 0, string factionKey = "")
	{
		if (GC_AdminSession.GetManager() && GetGame().GetPlayerController() == this)
			Rpc(RpcAsk_AdminMessage, audience, message, selectedIdentities, requestId, factionKey);
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_AdminMessage(GC_EAdminMessageAudience audience, string message, array<string> selectedIdentities, int requestId, string factionKey)
	{
		GC_AdminSession manager = GC_GetRequestSession();
		if (manager)
			Rpc(RpcDo_AdminMessageResult, requestId, manager.SendAdminMessage(GetPlayerId(), audience, message, selectedIdentities, factionKey));
		else
			GC_AdminActionLogger.Log(GetPlayerId(), "message-send", "", "rejected-inactive-mode");
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Owner)]
	protected void RpcDo_AdminMessageResult(int requestId, string outcome)
	{
		if (GC_AdminSession.HasAccess(this) && GetGame().GetPlayerController() == this)
			m_OnAdminMessageResult.Invoke(requestId, outcome);
	}

	//------------------------------------------------------------------------------------------------
	void DeliverAdminMessage(int messageId, int senderId, string senderName, GC_EAdminMessageAudience audience, string message, bool preserveLineBreaks = false, bool warning = false, bool missionMessage = false, string title = "")
	{
		if (Replication.IsServer() && GC_AdminSession.GetManager())
		{
			// Keep title and body in one delivery within the engine's eight-argument RPC limit.
			array<string> content = {message, title};
			Rpc(RpcDo_AdminMessage, messageId, senderId, senderName, audience, content, preserveLineBreaks, warning, missionMessage);
		}
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Owner)]
	protected void RpcDo_AdminMessage(int messageId, int senderId, string senderName, GC_EAdminMessageAudience audience, array<string> content, bool preserveLineBreaks, bool warning, bool missionMessage)
	{
		if (!GC_AdminSession.GetManager() || GetGame().GetPlayerController() != this)
			return;
		if (!content || content.Count() != 2)
			return;
		GC_AdminMessage entry = new GC_AdminMessage();
		entry.m_iMessageId = messageId;
		entry.m_iSenderId = senderId;
		entry.m_sSenderName = senderName;
		entry.m_sText = content[0];
		entry.m_sTitle = content[1];
		entry.m_bPreserveLineBreaks = preserveLineBreaks;
		entry.m_bWarning = warning;
		entry.m_bMission = missionMessage;
		entry.m_eAudience = audience;
		ReceiveFrameworkMessage(entry);
	}

	//------------------------------------------------------------------------------------------------
	//! Present feedback on this client without sending an admin request or broadcasting an RPC.
	static void ShowLocalFrameworkMessage(string title, string message, bool warning = false, GC_EAdminMessageAudience audience = GC_EAdminMessageAudience.SELECTED_PLAYERS)
	{
		SCR_PlayerController local = SCR_PlayerController.Cast(GetGame().GetPlayerController());
		if (!local || !GC_AdminSession.GetManager())
			return;

		GC_AdminMessage entry = new GC_AdminMessage();
		entry.m_sTitle = WidgetManager.Translate(title);
		entry.m_sText = WidgetManager.Translate(message);
		entry.m_sSenderName = "Framework";
		entry.m_bPreserveLineBreaks = true;
		entry.m_bWarning = warning;
		entry.m_bMission = true;
		entry.m_eAudience = audience;
		local.ReceiveFrameworkMessage(entry);
	}

	//------------------------------------------------------------------------------------------------
	protected void ReceiveFrameworkMessage(GC_AdminMessage entry)
	{
		if (entry.m_eAudience == GC_EAdminMessageAudience.ADMINS && !GC_AdminSession.HasAccess(this))
			return;
		if (m_aAdminMessages.Count() >= 100)
			m_aAdminMessages.RemoveOrdered(0);
		m_aAdminMessages.Insert(entry);
		m_OnAdminMessagesChanged.Invoke();
		if (entry.m_eAudience != GC_EAdminMessageAudience.ADMINS || entry.m_bMission)
			GC_AdminMessagePopupComponent.Show(entry);
	}

	//------------------------------------------------------------------------------------------------
	array<ref GC_AdminMessage> GetAdminMessages()
	{
		if (!GC_AdminSession.HasAccess(this))
		{
			for (int i = m_aAdminMessages.Count() - 1; i >= 0; i--)
			{
				if (m_aAdminMessages[i].m_eAudience == GC_EAdminMessageAudience.ADMINS)
					m_aAdminMessages.RemoveOrdered(i);
			}
		}
		return m_aAdminMessages;
	}

	//------------------------------------------------------------------------------------------------
	//! Background roster, status and log reads must not supersede a pending moderation result.
	int GC_ReserveAdminReadRequest()
	{
		return ++m_iGC_AdminReadRequestId;
	}

	//------------------------------------------------------------------------------------------------
	int ReserveAdminActionRequest()
	{
		return ++m_iAdminActionRequestId;
	}

	//------------------------------------------------------------------------------------------------
	void RequestModerationSession(int requestId)
	{
		if (GC_AdminSession.GetManager() && GetGame().GetPlayerController() == this)
			Rpc(RpcAsk_ModerationSession, requestId);
	}

	//------------------------------------------------------------------------------------------------
	void RequestCopyPlayerDetails(UUID identity)
	{
		if (GC_AdminSession.GetManager() && GetGame().GetPlayerController() == this)
			Rpc(RpcAsk_CopyPlayerDetails, identity);
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_CopyPlayerDetails(UUID identity)
	{
		GC_AdminSession manager = GC_GetRequestSession();
		if (manager)
			manager.CopyAdminPlayerDetails(GetPlayerId(), identity);
		else
			GC_AdminActionLogger.Log(GetPlayerId(), "copy-player-details", identity, "rejected-stale-requester");
	}

	//------------------------------------------------------------------------------------------------
	void SendPlayerDetailsToClipboard(string details)
	{
		if (Replication.IsServer() && GC_AdminSession.HasAccess(this))
			Rpc(RpcDo_CopyPlayerDetails, details);
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Owner)]
	protected void RpcDo_CopyPlayerDetails(string details)
	{
		GetGame().GetCallqueue().CallLater(CopyPlayerDetailsToClipboard, 0, false, details);
	}

	//------------------------------------------------------------------------------------------------
	protected void CopyPlayerDetailsToClipboard(string details)
	{
		if (!GC_AdminSession.GetManager() || GetGame().GetPlayerController() != this || !GC_AdminSession.HasAccess(this))
			return;
		System.ExportToClipboard(details);
		string clipboard = System.ImportFromClipboard();
		clipboard.Replace("\r", "");
		m_OnPlayerDetailsCopied.Invoke(clipboard == details);
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_ModerationSession(int requestId)
	{
		GC_AdminSession manager = GC_GetRequestSession();
		if (manager)
			manager.SendModerationSession(GetPlayerId(), requestId);
		else
			GC_AdminActionLogger.Log(GetPlayerId(), "moderation-session", "", "rejected-stale-requester");
	}

	//------------------------------------------------------------------------------------------------
	void SendModerationRows(array<string> rows, int requestId, bool canManageBans)
	{
		if (Replication.IsServer() && GC_AdminSession.HasAccess(this))
			Rpc(RpcDo_ModerationRows, rows, requestId, canManageBans);
	}

	//------------------------------------------------------------------------------------------------
	void SendModerationChanged(bool bansChanged)
	{
		if (Replication.IsServer() && GC_AdminSession.HasAccess(this))
			Rpc(RpcDo_ModerationChanged, bansChanged);
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Owner)]
	protected void RpcDo_ModerationChanged(bool bansChanged)
	{
		if (GetGame().GetPlayerController() == this && GC_AdminSession.HasAccess(this))
		{
			m_OnModerationChanged.Invoke();
			if (bansChanged)
				m_OnAdminBansChanged.Invoke();
		}
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Owner)]
	protected void RpcDo_ModerationRows(array<string> rows, int requestId, bool canManageBans)
	{
		if (GetGame().GetPlayerController() == this && GC_AdminSession.HasAccess(this))
			m_OnModerationRows.Invoke(rows, requestId, canManageBans);
	}

	//------------------------------------------------------------------------------------------------
	void RequestAdminPlayerAction(string action, int targetId, UUID identity, string reason, int duration = 0, int page = 0, int requestId = -1, int expiresAt = 0)
	{
		if (GC_AdminSession.GetManager() && GetGame().GetPlayerController() == this)
		{
			if (requestId < 0)
				requestId = ReserveAdminActionRequest();
			Rpc(RpcAsk_AdminPlayerAction, action, targetId, identity, reason, duration, page, requestId, expiresAt);
		}
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_AdminPlayerAction(string action, int targetId, string identity, string reason, int duration, int page, int requestId, int expiresAt)
	{
		GC_AdminSession manager = GC_GetRequestSession();
		if (manager)
		{
			string outcome = manager.ExecuteAdminPlayerAction(GetPlayerId(), action, targetId, identity, reason, duration, page, requestId, expiresAt);
			if (action != "ban-list")
				SendAdminActionResult(outcome, requestId);
			else if (!outcome.StartsWith("pending-"))
				SendAdminBanPage({}, page, 0, requestId, outcome);
		}
		else
			GC_AdminActionLogger.Log(GetPlayerId(), action, identity, "rejected-inactive-mode");
	}

	//------------------------------------------------------------------------------------------------
	void SendAdminActionResult(string outcome, int requestId)
	{
		if (Replication.IsServer() && GC_AdminSession.HasAccess(this))
			Rpc(RpcDo_AdminActionResult, outcome, requestId);
	}

	//------------------------------------------------------------------------------------------------
	void SendAdminBanPage(array<string> rows, int page, int total, int requestId, string outcome)
	{
		if (Replication.IsServer() && GC_AdminSession.HasAccess(this))
			Rpc(RpcDo_AdminBanPage, rows, page, total, requestId, outcome);
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Owner)]
	protected void RpcDo_AdminBanPage(array<string> rows, int page, int total, int requestId, string outcome)
	{
		if (!GC_AdminSession.GetManager() || GetGame().GetPlayerController() != this || !GC_AdminSession.HasAccess(this))
			return;
		m_OnAdminBanPage.Invoke(rows, page, total, requestId, outcome);
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Owner)]
	protected void RpcDo_AdminActionResult(string outcome, int requestId)
	{
		if (!GC_AdminSession.HasAccess(this) || GetGame().GetPlayerController() != this || requestId != m_iAdminActionRequestId)
			return;
		m_OnAdminModerationResult.Invoke(requestId, outcome);
		m_OnAdminActionResult.Invoke(outcome);
	}

	//------------------------------------------------------------------------------------------------
	GC_AdminSession GC_GetRequestSession()
	{
		if (!Replication.IsServer() || GetPlayerId() <= 0 || GetGame().GetPlayerManager().GetPlayerController(GetPlayerId()) != this)
			return null;
		return GC_AdminSession.GetManager();
	}
}
