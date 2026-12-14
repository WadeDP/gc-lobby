modded class GC_LobbyPlayerController
{
	ref ScriptInvoker m_OnGC_ServerStatus = new ScriptInvoker();
	protected int m_iGC_StatusSampleTime = -5000;
	protected int m_iGC_StatusDenialTime = -5000;
	protected bool m_bGC_StatusAudited;
	protected ref array<int> m_aGC_StatusValues = {};

	//------------------------------------------------------------------------------------------------
	void GC_RequestServerStatus(int requestId, int knownRevision)
	{
		if (GC_LobbyManager.GetManager() && GetGame().GetPlayerController() == this)
			Rpc(GC_RpcAsk_ServerStatus, requestId, knownRevision);
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void GC_RpcAsk_ServerStatus(int requestId, int knownRevision)
	{
		GC_LobbyManager manager = GC_LobbyManager.GetManager();
		if (!Replication.IsServer() || !manager)
			return;
		int now = System.GetTickCount();
		if (!SCR_Global.IsAdmin(GetPlayerId()))
		{
			if (now - m_iGC_StatusDenialTime >= 5000)
			{
				m_iGC_StatusDenialTime = now;
				GC_AdminActionLogger.Log(GetPlayerId(), "server-status", "read", "rejected: not authenticated");
			}
			m_bGC_StatusAudited = false;
			return;
		}
		// Rate limit each requesting owner before collecting even the inexpensive counters.
		if (now - m_iGC_StatusSampleTime < 250)
		{
			GC_SendServerStatus(requestId, knownRevision, manager);
			return;
		}
		m_iGC_StatusSampleTime = now;
		if (!m_bGC_StatusAudited)
		{
			GC_AdminActionLogger.Log(GetPlayerId(), "server-status", "read", "view opened");
			m_bGC_StatusAudited = true;
		}
		array<int> players = {};
		GetGame().GetPlayerManager().GetPlayers(players);
		int admins;
		foreach (int playerId : players)
		{
			if (SCR_Global.IsAdmin(playerId))
				admins++;
		}
		int activeAI = -1;
		if (GetGame().GetAIWorld())
			activeAI = GetGame().GetAIWorld().GetCurrentNumOfActiveAIs();
		// RPC arguments must exactly match the receiver's types; GetFPS returns float.
		int fps = Math.Round(System.GetFPS());
		m_aGC_StatusValues = {players.Count(), admins, fps, now / 1000, activeAI};
		GC_SendServerStatus(requestId, knownRevision, manager);
	}

	//------------------------------------------------------------------------------------------------
	protected void GC_SendServerStatus(int requestId, int knownRevision, GC_LobbyManager manager)
	{
		if (m_aGC_StatusValues.Count() != 5)
			return;
		array<int> history;
		int revision = manager.GetStatusFPSHistory(knownRevision, history);
		Rpc(GC_RpcDo_ServerStatus, requestId, m_aGC_StatusValues[0], m_aGC_StatusValues[1],
			m_aGC_StatusValues[2], m_aGC_StatusValues[3], m_aGC_StatusValues[4], revision, history);
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Owner)]
	protected void GC_RpcDo_ServerStatus(int requestId, int players, int admins, int fps, int uptime, int activeAI,
		int revision, array<int> history)
	{
		if (GC_LobbyManager.GetManager() && GetGame().GetPlayerController() == this && SCR_Global.IsAdmin(GetPlayerId()))
			m_OnGC_ServerStatus.Invoke(requestId, players, admins, fps, uptime, activeAI, revision, history);
	}
}
