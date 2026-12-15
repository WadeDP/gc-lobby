//! Game modes supply their own prefabs. World post-process is the common point
//! before player events where the active mode and its native invokers exist.
modded class SCR_BaseGameMode
{
	protected ref GC_AdminSession m_GC_AdminSession;

	//------------------------------------------------------------------------------------------------
	override event void OnWorldPostProcess(World world)
	{
		if (!m_GC_AdminSession && GetGame().GetGameMode() == this && !SCR_Global.IsEditMode())
		{
			m_GC_AdminSession = new GC_AdminSession();
			m_GC_AdminSession.Start(this);
		}
		super.OnWorldPostProcess(world);
	}

	//------------------------------------------------------------------------------------------------
	GC_AdminSession GC_GetAdminSession()
	{
		return m_GC_AdminSession;
	}
}

//! One administration lifetime per running world. Permissions always come from PlayerManager.
class GC_AdminSession
{
	protected SCR_BaseGameMode m_Mode;
	protected bool m_bShutdown;
	protected ref GC_AdminLog m_Log;
	protected ref GC_AdminPauseAccess m_Pause;
	ref ScriptInvoker<int> m_OnPlayerRoleChanged = new ScriptInvoker<int>();
	ref ScriptInvoker<int> m_OnPlayerConnected = new ScriptInvoker<int>();
	ref ScriptInvoker<int> m_OnPlayerDisconnected = new ScriptInvoker<int>();

	//------------------------------------------------------------------------------------------------
	static GC_AdminSession GetManager()
	{
		SCR_BaseGameMode mode = SCR_BaseGameMode.Cast(GetGame().GetGameMode());
		if (!mode)
			return null;
		GC_AdminSession session = mode.GC_GetAdminSession();
		if (!session || session.m_bShutdown)
			return null;
		return session;
	}

	//------------------------------------------------------------------------------------------------
	static bool HasAccess(PlayerController controller)
	{
		if (!controller || !GetManager() || controller.GetPlayerId() <= 0)
			return false;

		int id = controller.GetPlayerId();
		PlayerManager players = GetGame().GetPlayerManager();
		if (Replication.IsServer())
			return players.IsPlayerConnected(id) && players.GetPlayerController(id) == controller && SCR_Global.IsAdmin(id);

		return GetGame().GetPlayerController() == controller && SCR_Global.IsAdmin(id);
	}

	//------------------------------------------------------------------------------------------------
	bool AuthorizeAdminAction(int requesterId, string action, string target)
	{
		if (Replication.IsServer() && GetManager() == this && requesterId > 0
			&& HasAccess(GetGame().GetPlayerManager().GetPlayerController(requesterId)))
			return true;
		GC_AdminActionLogger.Log(requesterId, action, target, "rejected-not-logged-in");
		return false;
	}

	//------------------------------------------------------------------------------------------------
	static UUID PlayerIdentity(int playerId)
	{
		GC_LobbyManager lobby = GC_LobbyManager.GetManager();
		if (lobby)
			return lobby.GetPlayerVoiceIdentity(playerId);
		if (Replication.IsServer() && GetGame().GetPlayerManager().IsPlayerConnected(playerId))
			return SCR_PlayerIdentityUtils.GetPlayerIdentityId(playerId);
		return UUID.NULL_UUID;
	}

	//------------------------------------------------------------------------------------------------
	GC_AdminLog GetLog()
	{
		return m_Log;
	}

	//------------------------------------------------------------------------------------------------
	void Start(SCR_BaseGameMode mode)
	{
		m_Mode = mode;
		mode.GetOnGameEnd().Insert(Shutdown);
		mode.GetOnPlayerAuditSuccess().Insert(OnAudit);
		mode.GetOnPlayerRegistered().Insert(OnRegistered);
		mode.GetOnPlayerDisconnected().Insert(OnDisconnected);
		mode.GetOnPlayerRoleChange().Insert(OnRoleChanged);
		if (RplSession.Mode() != RplMode.Dedicated)
		{
			m_Pause = new GC_AdminPauseAccess();
			m_Pause.Start(this);
		}
		if (!Replication.IsServer())
			return;

		// Wait for static replication registration to finish on both sides.
		// The fallback must replicate as a dynamic spawn for joining clients.
		if (!GetGame().GetChat())
			GetGame().GetCallqueue().CallLater(EnsureCommandChannel, 0);

		m_Log = new GC_AdminLog();
		if (!GC_SessionLogComponent.GetInstance())
		{
			mode.GetOnPlayerKilled().Insert(OnKilled);
			GC_SessionEvent entry = GC_AdminLog.CreateEvent("session", 0, 0);
			entry.m_sDetail = "Session opened";
			m_Log.Record(entry);
		}
		GC_AdminSession.Cast(this).StartModeration();
		GC_AdminSession.Cast(this).GC_StartGameMasterAudit();
	}

	//------------------------------------------------------------------------------------------------
	protected void EnsureCommandChannel()
	{
		if (Replication.IsServer() && GetManager() == this && !GetGame().GetChat())
			GetGame().SpawnEntityPrefab(Resource.Load("{6A63100000000001}Prefabs/MP/GC_AdminCommands.et"), m_Mode.GetWorld());
	}

	//------------------------------------------------------------------------------------------------
	protected void OnAudit(int playerId)
	{
		if (GetManager() != this || !Replication.IsServer() || playerId <= 0)
			return;
		GC_AutoAdmin.OnPlayerAuditSuccess(this, playerId);
		GC_AdminSession.Cast(this).GC_ObserveAdminLogin(playerId);
		GC_AdminSession.Cast(this).GC_CheckLinkedAdmin(playerId);
		GC_AdminSession.Cast(this).RecordAdminSessionEvent(playerId, true, 0);
	}

	//------------------------------------------------------------------------------------------------
	protected void OnRegistered(int playerId)
	{
		if (GetManager() != this)
			return;
#ifdef GC_WORKBENCH_PEER_LOGIN
		GC_AdminSession.Cast(this).LoginWorkbenchPeer(playerId);
#endif
		m_OnPlayerConnected.Invoke(playerId);
	}

	//------------------------------------------------------------------------------------------------
	protected void OnRoleChanged(int playerId, EPlayerRole flags)
	{
		if (GetManager() != this)
			return;
		if (Replication.IsServer())
		{
			// Native role changes may fire inside GivePlayerRole/ClearPlayerRole.
			// Let the grant owner finish before observing its decision.
			GetGame().GetCallqueue().CallLater(ObserveRole, 0, false, playerId);
			if (!SCR_Global.IsAdmin(playerId))
				GC_AdminSession.Cast(this).GC_ForgetAdminLogin(playerId);
			GC_AdminSession.Cast(this).GC_ReleaseAdminFreeze(playerId);
		}
		m_OnPlayerRoleChanged.Invoke(playerId);
	}

	//------------------------------------------------------------------------------------------------
	protected void ObserveRole(int playerId)
	{
		if (GetManager() != this || !Replication.IsServer() || !GetGame().GetPlayerManager().IsPlayerConnected(playerId))
			return;
		GC_AdminSession.Cast(this).GC_ObserveLinkedRole(playerId);
		GC_AdminSession.Cast(this).GC_ObserveAdminLogin(playerId);
	}

	//------------------------------------------------------------------------------------------------
	protected void OnDisconnected(int playerId, KickCauseCode cause, int timeout)
	{
		if (GetManager() != this)
			return;
		if (Replication.IsServer())
		{
			StopController(GetGame().GetPlayerManager().GetPlayerController(playerId));
			GC_AdminSession.Cast(this).GC_ForgetAdminLogin(playerId);
			GC_AdminSession.Cast(this).GC_StopLinkedAdmin(playerId);
			GC_AdminSession.Cast(this).GC_ForgetFrozenPlayer(playerId);
			if (KickCauseCodeAPI.GetGroup(cause) != RplKickCauseGroup.REPLICATION || KickCauseCodeAPI.GetReason(cause) != RplError.SHUTDOWN)
				GC_AdminSession.Cast(this).RecordAdminSessionEvent(playerId, false, KickCauseCodeAPI.GetReason(cause));
		}
		m_OnPlayerDisconnected.Invoke(playerId);
	}

	//------------------------------------------------------------------------------------------------
	protected void OnKilled(notnull SCR_InstigatorContextData data)
	{
		if (GetManager() != this || !Replication.IsServer() || !m_Log || GC_SessionLogComponent.GetInstance())
			return;
		int killer = data.GetKillerPlayerID();
		int victim = data.GetVictimPlayerID();
		string type = "death";
		if (killer > 0 && killer != victim)
			type = "kill";
		m_Log.Record(GC_AdminLog.CreateEvent(type, killer, victim));
	}

	//------------------------------------------------------------------------------------------------
	protected void StopController(PlayerController player)
	{
		SCR_PlayerController controller = SCR_PlayerController.Cast(player);
		if (!controller)
			return;
		controller.GC_StopPlayerTools();
		controller.GC_StopControlFreeze();
	}

	//------------------------------------------------------------------------------------------------
	protected void Shutdown()
	{
		if (m_bShutdown)
			return;
		GetGame().GetCallqueue().Remove(EnsureCommandChannel);
		GetGame().GetCallqueue().Remove(ObserveRole);
		m_Mode.GetOnPlayerAuditSuccess().Remove(OnAudit);
		m_Mode.GetOnPlayerRegistered().Remove(OnRegistered);
		m_Mode.GetOnPlayerDisconnected().Remove(OnDisconnected);
		m_Mode.GetOnPlayerRoleChange().Remove(OnRoleChanged);
		m_Mode.GetOnPlayerKilled().Remove(OnKilled);
		m_Mode.GetOnGameEnd().Remove(Shutdown);
		if (m_Pause)
		{
			m_Pause.Stop();
			StopController(GetGame().GetPlayerController());
			GC_AdminMessagePopupComponent.CloseAll();
		}
		if (Replication.IsServer())
		{
			array<int> ids = {};
			GetGame().GetPlayerManager().GetPlayers(ids);
			foreach (int id : ids)
				StopController(GetGame().GetPlayerManager().GetPlayerController(id));
			GC_AdminSession.Cast(this).GC_StopGameMasterAudits();
			GC_AdminSession.Cast(this).GC_StopLinkedAdmins();
			GC_AdminSession.Cast(this).StopModeration();
			GC_AdminSession.Cast(this).GC_StopAdminFreezes();
		}
		m_bShutdown = true;
		m_Log = null;
	}
}
