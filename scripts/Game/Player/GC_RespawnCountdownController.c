//! One owner-only snapshot. Clients derive seconds from the synchronized world clock.
modded class GC_LobbyPlayerController
{
	[RplProp(condition: RplCondition.OwnerOnly)]
	protected int m_iGC_RespawnSlot = -1;
	[RplProp(condition: RplCondition.OwnerOnly)]
	protected WorldTimestamp m_GC_RespawnDeadline;
	[RplProp(condition: RplCondition.OwnerOnly)]
	protected int m_iGC_RespawnTickets;

	//------------------------------------------------------------------------------------------------
	void GC_SetRespawnNotice(int slotId, WorldTimestamp deadline, int tickets)
	{
		if (!Replication.IsServer() || !GC_LobbyGameMode.GetGameMode())
			return;
		if (m_iGC_RespawnSlot == slotId && m_iGC_RespawnTickets == tickets && m_GC_RespawnDeadline.Equals(deadline))
			return;
		m_iGC_RespawnSlot = slotId;
		m_GC_RespawnDeadline = deadline;
		m_iGC_RespawnTickets = tickets;
		Replication.BumpMe();
	}

	//------------------------------------------------------------------------------------------------
	void GC_ClearRespawnNotice()
	{
		if (!Replication.IsServer() || m_iGC_RespawnSlot < 0)
			return;
		m_iGC_RespawnSlot = -1;
		m_iGC_RespawnTickets = 0;
		Replication.BumpMe();
	}

	//------------------------------------------------------------------------------------------------
	int GC_RespawnSeconds(out int tickets)
	{
		tickets = -1;
		if (m_iGC_RespawnSlot < 0 || GetGame().GetPlayerController() != this || GetLobbyPlayerState() != GC_ELobbyPlayerState.SPECTATOR)
			return 0;
		GC_LobbyManager manager = GC_LobbyManager.GetManager();
		if (!manager || manager.GetLobbyPhase() != SCR_EGameModeState.GAME)
			return 0;
		GC_Slot slot = manager.GetSlot(m_iGC_RespawnSlot);
		if (!slot || !slot.IsKIA() || slot.GetPlayerId() != GetPlayerId())
			return 0;

		ChimeraWorld world = GetGame().GetWorld();
		tickets = m_iGC_RespawnTickets;
		return Math.Max(0, Math.Ceil(m_GC_RespawnDeadline.DiffSeconds(world.GetServerTimestamp())));
	}
}
