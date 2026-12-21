//! One authenticated connection. A website notification only requests a new decision.
class GC_LinkedAdminSession
{
	protected GC_AdminSession m_Manager;
	protected PlayerController m_Controller;
	protected int m_iPlayerId;
	protected int m_iConnectionChecks;
	protected string m_sSteamId;
	protected string m_sLastOutcome;
	protected string m_sWatch;
	protected bool m_bGranted;
	protected bool m_bAdminCheckEnded;
	protected bool m_bStopped;
	protected bool m_bHighlighted;
	protected bool m_bReceivedWatch;
	protected int m_iGrantRetries;

	//------------------------------------------------------------------------------------------------
	void GC_LinkedAdminSession(GC_AdminSession manager, int playerId)
	{
		m_Manager = manager;
		m_iPlayerId = playerId;
		m_bAdminCheckEnded = SCR_Global.IsAdmin(playerId);
		GetGame().GetCallqueue().CallLater(Resolve, 0);
	}

	//------------------------------------------------------------------------------------------------
	protected bool OwnsConnection()
	{
		PlayerManager players = GetGame().GetPlayerManager();
		return m_Controller && players.IsPlayerConnected(m_iPlayerId)
			&& players.GetPlayerController(m_iPlayerId) == m_Controller;
	}

	//------------------------------------------------------------------------------------------------
	protected bool IsCurrent()
	{
		return !m_bStopped && Replication.IsServer() && GC_AdminSession.GetManager() == m_Manager && OwnsConnection();
	}

	//------------------------------------------------------------------------------------------------
	protected void Resolve()
	{
		if (m_bStopped || !Replication.IsServer() || GC_AdminSession.GetManager() != m_Manager)
			return;
		PlayerManager players = GetGame().GetPlayerManager();
		if (!m_Controller)
			m_Controller = players.GetPlayerController(m_iPlayerId);
		if (IsCurrent())
		{
			PlatformKind platform = players.GetPlatformKind(m_iPlayerId);
			if (platform != PlatformKind.NONE && platform != PlatformKind.STEAM)
				return;
			m_sSteamId = GC_PlayerPlatformIdentity.SteamId(m_iPlayerId);
			if (!m_sSteamId.IsEmpty() && !SCR_PlayerIdentityUtils.GetPlayerIdentityId(m_iPlayerId).IsEmpty())
			{
				Refresh();
				return;
			}
		}
		m_iConnectionChecks++;
		if (m_iConnectionChecks < 10)
			GetGame().GetCallqueue().CallLater(Resolve, 1000);
		else if (m_iConnectionChecks < 20)
			GetGame().GetCallqueue().CallLater(Resolve, 10000);
		else if (IsCurrent())
			Audit("rejected-unresolved-steam");
	}

	//------------------------------------------------------------------------------------------------
	string SteamId()
	{
		if (!IsCurrent())
			return string.Empty;
		if (GC_PlayerPlatformIdentity.SteamId(m_iPlayerId) != m_sSteamId)
		{
			Audit("rejected-identity-changed");
			Stop();
			return string.Empty;
		}
		return m_sSteamId;
	}

	//------------------------------------------------------------------------------------------------
	string Watch()
	{
		return m_sWatch;
	}

	//------------------------------------------------------------------------------------------------
	void ObserveRole()
	{
		if (!IsCurrent())
			return;
		if (m_bGranted && !GetGame().GetPlayerManager().HasPlayerRole(m_iPlayerId, EPlayerRole.SESSION_ADMINISTRATOR))
		{
			m_bGranted = false;
			m_bAdminCheckEnded = true;
			GetGame().GetCallqueue().Remove(RetryRevoke);
			Audit("native-role-ended");
		}
		else if (!m_bGranted && SCR_Global.IsAdmin(m_iPlayerId))
			m_bAdminCheckEnded = true;
	}

	//------------------------------------------------------------------------------------------------
	protected void Refresh()
	{
		if (IsCurrent())
			m_Manager.GC_QueueLinkedCheck(this, m_bGranted);
	}

	//------------------------------------------------------------------------------------------------
	void Changed()
	{
		m_sWatch = string.Empty;
		Refresh();
	}

	//------------------------------------------------------------------------------------------------
	bool NeedsNotificationRecovery()
	{
		return m_bReceivedWatch && IsCurrent();
	}

	//------------------------------------------------------------------------------------------------
	void Failed(string reason)
	{
		if (!IsCurrent())
			return;
		m_sWatch = string.Empty;
		Audit(reason);
	}

	//------------------------------------------------------------------------------------------------
	bool Apply(string data)
	{
		if (SteamId().IsEmpty())
			return true;
		JsonLoadContext json = new JsonLoadContext(false);
		int version;
		bool allowed, newGuy;
		string watch;
		int rgb = -1;
		if (data.Length() > 512 || !json.LoadFromString(data) || !json.ReadValue("version", version) || version != 1
			|| !json.ReadValue("allowed", allowed) || ((m_bReceivedWatch || json.DoesKeyExist("watch"))
			&& (!json.ReadValue("watch", watch) || !GC_MissionServerConnection.IsRequestId(watch))))
			return false;

		GetGame().GetCallqueue().Remove(RetryGrant);
		m_sWatch = watch;
		m_bReceivedWatch = !watch.IsEmpty();
		GC_LobbyManager lobby = GC_LobbyManager.GetManager();
		if (lobby && json.ReadValue("newGuy", newGuy) && newGuy)
		{
			if (!json.ReadValue("newGuyColor", rgb))
				rgb = -1;
			m_bHighlighted = true;
			lobby.PublishNewPlayer(m_iPlayerId, SCR_PlayerIdentityUtils.GetPlayerIdentityId(m_iPlayerId), true, rgb);
		}
		else
			ClearHighlight();

		ObserveRole();
		if (!m_bAdminCheckEnded)
		{
			if (allowed)
				Grant();
			else if (m_bGranted)
				Revoke("revoked-by-website");
			else
				Audit("rejected-ineligible");
		}

		return true;
	}

	//------------------------------------------------------------------------------------------------
	bool HasActiveGrant()
	{
		return m_bGranted && IsCurrent() && GetGame().GetPlayerManager().HasPlayerRole(m_iPlayerId, EPlayerRole.SESSION_ADMINISTRATOR);
	}

	//------------------------------------------------------------------------------------------------
	protected void Grant()
	{
		GetGame().GetCallqueue().Remove(RetryRevoke);
		if (m_bGranted)
			return;
		m_bGranted = GetGame().GetPlayerManager().GivePlayerRole(m_iPlayerId, EPlayerRole.SESSION_ADMINISTRATOR);
		if (!m_bGranted)
		{
			Audit("rejected-native-role");
			if (m_iGrantRetries++ < 2)
				GetGame().GetCallqueue().CallLater(RetryGrant, 30000);
			return;
		}
		m_iGrantRetries = 0;
		Audit("native-role-granted");
		m_Manager.GC_ObserveAdminLogin(m_iPlayerId, "linked-account");
	}

	//------------------------------------------------------------------------------------------------
	protected void RetryGrant()
	{
		if (!m_bAdminCheckEnded && !m_bGranted)
			Refresh();
	}

	//------------------------------------------------------------------------------------------------
	protected void RetryRevoke()
	{
		if (IsCurrent())
			Revoke("revoked-by-website");
	}

	//------------------------------------------------------------------------------------------------
	protected void Revoke(string reason)
	{
		if (!m_bGranted || !OwnsConnection())
			return;
		PlayerManager players = GetGame().GetPlayerManager();
		if (players.HasPlayerRole(m_iPlayerId, EPlayerRole.SESSION_ADMINISTRATOR)
			&& !players.ClearPlayerRole(m_iPlayerId, EPlayerRole.SESSION_ADMINISTRATOR))
		{
			Audit("revoke-failed");
			if (!m_bStopped)
				GetGame().GetCallqueue().CallLater(RetryRevoke, 1000);
			return;
		}
		m_bGranted = false;
		GetGame().GetCallqueue().Remove(RetryRevoke);
		Audit(reason);
	}

	//------------------------------------------------------------------------------------------------
	protected void ClearHighlight()
	{
		GC_LobbyManager lobby = GC_LobbyManager.GetManager();
		if (m_bHighlighted && lobby && IsCurrent())
			lobby.PublishNewPlayer(m_iPlayerId, string.Empty, false);
		m_bHighlighted = false;
	}

	//------------------------------------------------------------------------------------------------
	protected void Audit(string outcome)
	{
		if (outcome == m_sLastOutcome)
			return;
		m_sLastOutcome = outcome;
		GC_AdminActionLogger.Log(m_iPlayerId, "linked-auto-admin", "website Arma GM", outcome);
	}

	//------------------------------------------------------------------------------------------------
	void Stop()
	{
		ClearHighlight();
		m_bStopped = true;
		m_sWatch = string.Empty;
		GetGame().GetCallqueue().Remove(Resolve);
		GetGame().GetCallqueue().Remove(RetryGrant);
		GetGame().GetCallqueue().Remove(RetryRevoke);
		Revoke("session-ended");
	}
}
