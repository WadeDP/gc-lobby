modded class GC_AdminSession
{
	protected ref map<int, ref GC_LinkedAdminSession> m_GC_LinkedAdmins = new map<int, ref GC_LinkedAdminSession>();
	protected ref array<GC_LinkedAdminSession> m_aGC_LinkedQueue = {};
	protected GC_LinkedAdminSession m_GC_LinkedActive;
	protected RestContext m_GC_LinkedAdminContext;
	protected RestContext m_GC_WatchContext;
	protected ref RestCallback m_GC_LinkedCallback;
	protected ref RestCallback m_GC_WatchCallback;
	protected ref GC_WebsiteRoutes m_GC_AdminRoutes = new GC_WebsiteRoutes();
	protected ref map<string, GC_LinkedAdminSession> m_mGC_Watching = new map<string, GC_LinkedAdminSession>();
	protected bool m_bGC_LinkedAdminConfigured;
	protected bool m_bGC_LinkedScheduled;
	protected bool m_bGC_WatchScheduled;
	protected int m_iGC_LinkedBackoff;
	protected int m_iGC_WatchBackoff;

	//------------------------------------------------------------------------------------------------
	protected bool GC_LinkedRunning()
	{
		return !m_bShutdown && Replication.IsServer() && GetManager() == this;
	}

	//------------------------------------------------------------------------------------------------
	void GC_CheckLinkedAdmin(int playerId)
	{
		if (!GC_LinkedRunning() || playerId <= 0 || m_GC_LinkedAdmins.Contains(playerId))
			return;
		if (!m_bGC_LinkedAdminConfigured)
		{
			m_bGC_LinkedAdminConfigured = true;
			string status;
			m_GC_LinkedAdminContext = GC_MissionServerConnection.Open(status, m_GC_AdminRoutes);
		}
		if (m_GC_LinkedAdminContext)
			m_GC_LinkedAdmins.Insert(playerId, new GC_LinkedAdminSession(this, playerId));
	}

	//------------------------------------------------------------------------------------------------
	//! A vote and a linked grant share the native session role. Only the grant owner can distinguish them.
	bool CanManageBans(int playerId)
	{
		if (!Replication.IsServer() || GetManager() != this || playerId <= 0)
			return false;
		if (GetGame().GetPlayerManager().HasPlayerRole(playerId, EPlayerRole.ADMINISTRATOR))
			return true;
		GC_LinkedAdminSession session;
		return m_GC_LinkedAdmins.Find(playerId, session) && session && session.HasActiveGrant();
	}

	//------------------------------------------------------------------------------------------------
	void GC_ObserveLinkedRole(int playerId)
	{
		GC_LinkedAdminSession session;
		if (m_GC_LinkedAdmins.Find(playerId, session))
			session.ObserveRole();
	}

	//------------------------------------------------------------------------------------------------
	void GC_QueueLinkedCheck(GC_LinkedAdminSession session, bool priority)
	{
		if (!GC_LinkedRunning() || m_aGC_LinkedQueue.Contains(session))
			return;
		if (priority)
			m_aGC_LinkedQueue.InsertAt(session, 0);
		else
			m_aGC_LinkedQueue.Insert(session);
		GC_ScheduleLinkedCheck(0);
	}

	//------------------------------------------------------------------------------------------------
	protected void GC_ScheduleLinkedCheck(int delay)
	{
		if (m_bGC_LinkedScheduled || m_GC_LinkedCallback || !GC_LinkedRunning())
			return;
		m_bGC_LinkedScheduled = true;
		GetGame().GetCallqueue().CallLater(GC_SendLinkedCheck, delay);
	}

	//------------------------------------------------------------------------------------------------
	protected void GC_SendLinkedCheck()
	{
		m_bGC_LinkedScheduled = false;
		if (!GC_LinkedRunning() || m_GC_LinkedCallback)
			return;
		while (!m_aGC_LinkedQueue.IsEmpty())
		{
			m_GC_LinkedActive = m_aGC_LinkedQueue[0];
			m_aGC_LinkedQueue.RemoveOrdered(0);
			if (!m_GC_LinkedActive)
				continue;
			string id = m_GC_LinkedActive.SteamId();
			if (id.IsEmpty())
				continue;

			m_GC_LinkedCallback = new RestCallback();
			m_GC_LinkedCallback.SetOnSuccess(GC_LinkedResponse);
			m_GC_LinkedCallback.SetOnError(GC_LinkedError);
			GetGame().GetCallqueue().CallLater(GC_LinkedTimeout, (m_GC_AdminRoutes.m_iTimeoutSeconds + 2) * 1000);
			string path = m_GC_AdminRoutes.WithId(m_GC_AdminRoutes.m_sAdmin, id);
			m_GC_LinkedAdminContext.GET(m_GC_LinkedCallback, path + "?watch=1");
			return;
		}
	}

	//------------------------------------------------------------------------------------------------
	protected void GC_LinkedResponse(RestCallback callback)
	{
		if (!GC_LinkedRunning() || callback != m_GC_LinkedCallback)
			return;
		if (m_GC_LinkedActive && !m_GC_LinkedActive.Apply(callback.GetData()))
		{
			GC_FailLinkedCheck("rejected-invalid-response", 0);
			return;
		}
		GetGame().GetCallqueue().Remove(GC_LinkedTimeout);
		m_GC_LinkedActive = null;
		m_GC_LinkedCallback = null;
		m_iGC_LinkedBackoff = 0;
		if (!m_aGC_LinkedQueue.IsEmpty())
			GC_ScheduleLinkedCheck(200);
		GC_ScheduleWatch(1500);
	}

	//------------------------------------------------------------------------------------------------
	protected void GC_LinkedError(RestCallback callback)
	{
		if (GC_LinkedRunning() && callback == m_GC_LinkedCallback)
			GC_FailLinkedCheck("website-unavailable", callback.GetHttpCode());
	}

	//------------------------------------------------------------------------------------------------
	protected void GC_LinkedTimeout()
	{
		if (GC_LinkedRunning() && m_GC_LinkedCallback)
			GC_FailLinkedCheck("website-timeout", 0);
	}

	//------------------------------------------------------------------------------------------------
	protected void GC_FailLinkedCheck(string reason, int code)
	{
		GetGame().GetCallqueue().Remove(GC_LinkedTimeout);
		bool permanent = code == 400 || code == 404 || code == 422;
		if (m_GC_LinkedActive)
		{
			// A proxy error or partial rollout must not lose a pending revocation.
			if (m_GC_LinkedActive.NeedsNotificationRecovery())
				permanent = false;
			m_GC_LinkedActive.Failed(reason);
			if (!permanent && !m_aGC_LinkedQueue.Contains(m_GC_LinkedActive))
				m_aGC_LinkedQueue.Insert(m_GC_LinkedActive);
		}
		m_GC_LinkedActive = null;
		m_GC_LinkedCallback = null;
		if (permanent)
		{
			GC_ScheduleLinkedCheck(500);
			return;
		}
		// A single server-wide cooldown prevents a join wave from bypassing a failure.
		int minimum = 10000;
		if (code == 429)
			minimum = 60000;
		if (code == 401 || code == 403)
			minimum = 300000;
		m_iGC_LinkedBackoff = Math.Clamp(m_iGC_LinkedBackoff * 2, minimum, 300000);
		GC_ScheduleLinkedCheck(m_iGC_LinkedBackoff + Math.RandomInt(0, 2000));
	}

	//------------------------------------------------------------------------------------------------
	protected void GC_ScheduleWatch(int delay)
	{
		if (m_bGC_WatchScheduled || m_GC_WatchCallback || !GC_LinkedRunning())
			return;
		m_bGC_WatchScheduled = true;
		GetGame().GetCallqueue().CallLater(GC_OpenWatch, delay);
	}

	//------------------------------------------------------------------------------------------------
	protected void GC_OpenWatch()
	{
		m_bGC_WatchScheduled = false;
		if (!GC_LinkedRunning() || m_GC_WatchCallback)
			return;
		m_mGC_Watching.Clear();
		array<string> watches = {};
		foreach (GC_LinkedAdminSession session : m_GC_LinkedAdmins)
		{
			if (!session.Watch().IsEmpty())
			{
				m_mGC_Watching.Set(session.Watch(), session);
				watches.Insert(session.Watch());
			}
		}
		if (watches.IsEmpty())
			return;
		if (!m_GC_WatchContext)
		{
			string status;
			m_GC_WatchContext = GC_MissionServerConnection.Open(status, new GC_WebsiteRoutes(), true);
			if (!m_GC_WatchContext)
			{
				GC_WatchFailed();
				return;
			}
		}
		JsonSaveContext json = new JsonSaveContext();
		json.WriteValue("watches", watches);
		m_GC_WatchCallback = new RestCallback();
		m_GC_WatchCallback.SetOnSuccess(GC_WatchResponse);
		m_GC_WatchCallback.SetOnError(GC_WatchError);
		GetGame().GetCallqueue().CallLater(GC_WatchTimeout, 52000);
		m_GC_WatchContext.POST(m_GC_WatchCallback, string.Empty, json.SaveToString());
	}

	//------------------------------------------------------------------------------------------------
	protected void GC_WatchResponse(RestCallback callback)
	{
		if (!GC_LinkedRunning() || callback != m_GC_WatchCallback)
			return;
		string data = callback.GetData();
		int version;
		array<string> changed = {};
		JsonLoadContext json = new JsonLoadContext(false);
		if (data.Length() > 16384 || !json.LoadFromString(data) || !json.ReadValue("version", version)
			|| version != 1 || !json.ReadValue("changed", changed) || changed.Count() > m_mGC_Watching.Count())
		{
			GC_WatchFailed();
			return;
		}
		GetGame().GetCallqueue().Remove(GC_WatchTimeout);
		m_GC_WatchCallback = null;
		m_iGC_WatchBackoff = 0;
		foreach (string id : changed)
		{
			GC_LinkedAdminSession affected = m_mGC_Watching.Get(id);
			if (affected && affected.Watch() == id)
				affected.Changed();
		}
		GC_ScheduleWatch(1000);
	}

	//------------------------------------------------------------------------------------------------
	protected void GC_WatchError(RestCallback callback)
	{
		if (GC_LinkedRunning() && callback == m_GC_WatchCallback)
			GC_WatchFailed();
	}

	//------------------------------------------------------------------------------------------------
	protected void GC_WatchTimeout()
	{
		if (GC_LinkedRunning() && m_GC_WatchCallback)
			GC_WatchFailed();
	}

	//------------------------------------------------------------------------------------------------
	protected void GC_WatchFailed()
	{
		GetGame().GetCallqueue().Remove(GC_WatchTimeout);
		int minimum = 15000;
		if (m_GC_WatchCallback && m_GC_WatchCallback.GetHttpCode() == 429)
			minimum = 60000;
		m_GC_WatchCallback = null;
		m_iGC_WatchBackoff = Math.Clamp(m_iGC_WatchBackoff * 2, minimum, 120000);
		GC_ScheduleWatch(m_iGC_WatchBackoff);
	}

	//------------------------------------------------------------------------------------------------
	void GC_StopLinkedAdmin(int playerId)
	{
		GC_LinkedAdminSession session;
		if (m_GC_LinkedAdmins.Find(playerId, session))
		{
			m_aGC_LinkedQueue.RemoveItemOrdered(session);
			if (session == m_GC_LinkedActive)
				m_GC_LinkedActive = null;
			session.Stop();
			m_GC_LinkedAdmins.Remove(playerId);
		}
	}

	//------------------------------------------------------------------------------------------------
	void GC_StopLinkedAdmins()
	{
		GetGame().GetCallqueue().Remove(GC_SendLinkedCheck);
		GetGame().GetCallqueue().Remove(GC_LinkedTimeout);
		GetGame().GetCallqueue().Remove(GC_OpenWatch);
		GetGame().GetCallqueue().Remove(GC_WatchTimeout);
		m_GC_LinkedCallback = null;
		m_GC_WatchCallback = null;
		m_GC_LinkedActive = null;
		m_mGC_Watching.Clear();
		m_aGC_LinkedQueue.Clear();
		foreach (GC_LinkedAdminSession session : m_GC_LinkedAdmins)
			session.Stop();
		m_GC_LinkedAdmins.Clear();
	}
}
