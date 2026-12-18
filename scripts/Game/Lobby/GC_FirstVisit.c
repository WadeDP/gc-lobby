//! A single audited connection. Only the website decides whether this is a first visit.
class GC_FirstVisit
{
	protected GC_LobbyManager m_Manager;
	protected GC_LobbyPlayerController m_Owner;
	protected int m_iPlayerId;
	protected string m_sIdentity;
	protected string m_sVisit;
	protected int m_iChecks;
	protected int m_iAttempts;
	protected ref RestCallback m_Request;

	//------------------------------------------------------------------------------------------------
	void GC_FirstVisit(GC_LobbyManager manager, int playerId)
	{
		m_Manager = manager;
		m_iPlayerId = playerId;
		m_sVisit = PersistenceIdUtils.Generate();
		GetGame().GetCallqueue().CallLater(Check, 0);
	}

	//------------------------------------------------------------------------------------------------
	protected bool Current()
	{
		if (!Replication.IsServer() || !m_Manager || GC_LobbyManager.GetManager() != m_Manager || !m_Owner)
			return false;
		PlayerManager players = GetGame().GetPlayerManager();
		return players.IsPlayerConnected(m_iPlayerId) && players.GetPlayerController(m_iPlayerId) == m_Owner
			&& SCR_PlayerIdentityUtils.GetPlayerIdentityId(m_iPlayerId) == m_sIdentity;
	}

	//------------------------------------------------------------------------------------------------
	protected void Check()
	{
		if (!Replication.IsServer() || !m_Manager || GC_LobbyManager.GetManager() != m_Manager)
			return;
		if (m_iAttempts > 0 && !Current())
			return;
		if (!m_Owner)
			m_Owner = GC_LobbyPlayerController.Cast(GetGame().GetPlayerManager().GetPlayerController(m_iPlayerId));
		if (m_sIdentity.IsEmpty())
			m_sIdentity = SCR_PlayerIdentityUtils.GetPlayerIdentityId(m_iPlayerId);
		if (!m_Owner || m_sIdentity.IsEmpty())
		{
			if (++m_iChecks < 20)
				GetGame().GetCallqueue().CallLater(Check, 250);
			return;
		}
		if (!Current() || !GC_MissionServerConnection.IsRequestId(m_sIdentity))
			return;

		GC_WebsiteRoutes routes = new GC_WebsiteRoutes();
		string status;
		RestContext context = GC_MissionServerConnection.Open(status, routes);
		if (!context)
			return;

		JsonSaveContext body = new JsonSaveContext();
		body.WriteValue("visitId", m_sVisit);
		GC_SessionLogComponent logs = GC_SessionLogComponent.GetInstance();
		if (logs && !logs.GetSessionId().IsEmpty())
			body.WriteValue("missionId", logs.GetSessionId());

		m_iAttempts++;
		m_Request = new RestCallback();
		m_Request.SetOnSuccess(Receive);
		m_Request.SetOnError(Failed);
		GetGame().GetCallqueue().CallLater(Timeout, (routes.m_iTimeoutSeconds + 1) * 1000);
		context.POST(m_Request, routes.WithId(routes.m_sFirstVisit, m_sIdentity), body.SaveToString());
	}

	//------------------------------------------------------------------------------------------------
	protected void Receive(RestCallback callback)
	{
		if (!m_Request || callback != m_Request || !Current())
			return;
		if (callback.GetHttpCode() != 200)
		{
			Failed(callback);
			return;
		}
		GetGame().GetCallqueue().Remove(Timeout);
		m_Request = null;
		string data = callback.GetData();
		JsonLoadContext json = new JsonLoadContext(false);
		string visit;
		bool firstVisit;
		if (data.Length() > 512 || !json.LoadFromString(data)
			|| !json.ReadValue("visitId", visit) || !json.ReadValue("firstVisit", firstVisit) || !firstVisit)
			return;
		visit.ToLower();
		string expected = m_sVisit;
		expected.ToLower();
		if (visit != expected)
			return;

		m_Owner.GC_OfferFirstVisit();
		NotifyAdmins();
	}

	//------------------------------------------------------------------------------------------------
	protected void NotifyAdmins()
	{
		PlayerManager players = GetGame().GetPlayerManager();
		string playerName = players.GetPlayerName(m_iPlayerId);
		if (playerName.IsEmpty())
			return;

		array<int> ids = {};
		players.GetPlayers(ids);
		foreach (int id : ids)
		{
			GC_LobbyPlayerController recipient = GC_LobbyPlayerController.Cast(players.GetPlayerController(id));
			if (recipient)
				recipient.GC_SendNewPlayerNotice(playerName);
		}
	}

	//------------------------------------------------------------------------------------------------
	protected void Failed(RestCallback callback)
	{
		if (!m_Request || callback != m_Request || !Current())
			return;
		int code = callback.GetHttpCode();
		PrintFormat("GC | Website | operation=first-visit http=%1 attempt=%2", code, m_iAttempts, level: LogLevel.WARNING);
		if (code >= 400 && code < 500)
		{
			GetGame().GetCallqueue().Remove(Timeout);
			m_Request = null;
			return;
		}
		Timeout();
	}

	//------------------------------------------------------------------------------------------------
	protected void Timeout()
	{
		GetGame().GetCallqueue().Remove(Timeout);
		m_Request = null;
		// Allow the host monitor and website to recover without synchronizing joining players.
		int delays[] = {2000, 4000, 8000, 16000, 20000, 20000, 20000};
		if (m_iAttempts > 7 || !Current())
			return;
		int delay = delays[m_iAttempts - 1];
		GetGame().GetCallqueue().CallLater(Check, delay + Math.RandomInt(0, 501));
	}

	//------------------------------------------------------------------------------------------------
	void Stop()
	{
		GetGame().GetCallqueue().Remove(Check);
		GetGame().GetCallqueue().Remove(Timeout);
		m_Request = null;
		m_Manager = null;
	}
}

modded class GC_LobbyManager
{
	protected ref map<int, ref GC_FirstVisit> m_mGC_Visits = new map<int, ref GC_FirstVisit>();

	//------------------------------------------------------------------------------------------------
	void GC_CheckFirstVisit(int playerId)
	{
		if (!m_bShutdown && Replication.IsServer() && GetManager() == this && playerId > 0 && !m_mGC_Visits.Contains(playerId))
			m_mGC_Visits.Set(playerId, new GC_FirstVisit(this, playerId));
	}

	//------------------------------------------------------------------------------------------------
	void GC_EndVisit(int playerId)
	{
		GC_FirstVisit visit = m_mGC_Visits.Get(playerId);
		if (visit)
			visit.Stop();
		m_mGC_Visits.Remove(playerId);
	}

	//------------------------------------------------------------------------------------------------
	void GC_EndVisits()
	{
		foreach (int playerId, GC_FirstVisit visit : m_mGC_Visits)
			visit.Stop();
		m_mGC_Visits.Clear();
	}
}
