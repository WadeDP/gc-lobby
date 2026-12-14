modded class GC_LobbyManager
{
	protected ref GC_MissionVote m_GC_MissionVote;
	protected ref GC_MissionCatalog m_GC_MissionCatalog;

	void GC_PublishVoteCounts(string round, int revision, array<int> counts)
	{
		if (!Replication.IsServer() || GetManager() != this || GetLobbyPhase() != SCR_EGameModeState.POSTGAME)
			return;
		Rpc(GC_RpcDo_VoteCounts, round, revision, counts);
		if (GetGame().GetPlayerController())
			GC_RpcDo_VoteCounts(round, revision, counts);
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Broadcast)]
	protected void GC_RpcDo_VoteCounts(string round, int revision, array<int> counts)
	{
		if (GetManager() != this)
			return;
		GC_LobbyPlayerController local = GC_LobbyPlayerController.Cast(GetGame().GetPlayerController());
		if (local)
			local.GC_ReceiveVoteCounts(round, revision, counts);
	}

	//------------------------------------------------------------------------------------------------
	GC_MissionCatalog GC_GetMissionCatalog()
	{
		return m_GC_MissionCatalog;
	}

	//------------------------------------------------------------------------------------------------
	GC_MissionVote GC_GetMissionVote()
	{
		return m_GC_MissionVote;
	}

	//------------------------------------------------------------------------------------------------
	override void OnWorldPostProcess(World world)
	{
		super.OnWorldPostProcess(world);
		if (Replication.IsServer() && GetManager() == this && !SCR_Global.IsEditMode() && !m_GC_MissionCatalog)
		{
			m_GC_MissionCatalog = new GC_MissionCatalog(this);
			m_GC_MissionVote = new GC_MissionVote(this);
		}
	}

	//------------------------------------------------------------------------------------------------
	override void OnGameStateChanged(SCR_EGameModeState state)
	{
		super.OnGameStateChanged(state);
		if (state == SCR_EGameModeState.POSTGAME && m_GC_MissionVote)
			m_GC_MissionVote.Start();
	}

	//------------------------------------------------------------------------------------------------
	override void OnGameEnd()
	{
		if (m_GC_MissionVote)
			m_GC_MissionVote.Stop();
		if (m_GC_MissionCatalog)
			m_GC_MissionCatalog.Stop();
		m_GC_MissionCatalog = null;
		m_GC_MissionVote = null;
		super.OnGameEnd();
	}
}
