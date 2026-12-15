modded class GC_LobbyManager
{
	protected ref set<int> m_GC_ObservedAdminLogins = new set<int>();

#ifdef GC_WORKBENCH_PEER_LOGIN
	//------------------------------------------------------------------------------------------------
	//! Registration runs once per join, after the local chat controller is ready.
	override void OnPlayerRegistered(int playerId)
	{
		super.OnPlayerRegistered(playerId);
		if (Replication.IsServer() || GetManager() != this || playerId <= 0 || !System.IsCLIParam("client"))
			return;

		PlayerController local = GetGame().GetPlayerController();
		if (!local || local.GetPlayerId() != playerId || SCR_Global.IsAdmin(playerId))
			return;

		string login;
		if (!System.GetCLIParam("gcPeerPassword", login) || !UUID.IsUUID(login))
			return;

		if (GC_AdminSignInDialog.SendLogin(local, login))
			GC_AdminActionLogger.Log(playerId, "auto-admin", "workbench-peer", "login-requested");
		else
			GC_AdminActionLogger.Log(playerId, "auto-admin", "workbench-peer", "rejected-no-chat");
	}
#endif

	//------------------------------------------------------------------------------------------------
	//! The native role is authoritative. Multiple notifications for one grant share a single audit record.
	void GC_ObserveAdminLogin(int playerId, string source = "native-role")
	{
		if (!Replication.IsServer() || GetManager() != this || playerId <= 0)
			return;
		PlayerManager players = GetGame().GetPlayerManager();
		if (!players.IsPlayerConnected(playerId) || !SCR_Global.IsAdmin(playerId))
		{
			GC_ForgetAdminLogin(playerId);
			return;
		}
		if (m_GC_ObservedAdminLogins.Contains(playerId))
			return;
		m_GC_ObservedAdminLogins.Insert(playerId);
		string context = string.Format("source=%1 roles=%2", source, players.GetPlayerRoles(playerId));
		GC_AdminActionLogger.Log(playerId, "admin-login", context, "applied", playerId);
	}

	//------------------------------------------------------------------------------------------------
	void GC_ForgetAdminLogin(int playerId)
	{
		m_GC_ObservedAdminLogins.RemoveItem(playerId);
	}
}
