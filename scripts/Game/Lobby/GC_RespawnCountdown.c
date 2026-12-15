//! A deadline describes the next known wave. It never grants a ticket or starts a spawn.
class GC_RespawnWavePreview
{
	WorldTimestamp m_Deadline;
	ref array<string> m_aFactions = {};
	int m_iMaximum;
	bool m_bUseTickets;
	bool m_bRandomOrder;
	int m_iSelected;

	//------------------------------------------------------------------------------------------------
	//! Project the same shared cap and per-faction budget without debiting either.
	bool Select(FactionKey faction, int tickets, map<string, int> allocated)
	{
		if (m_iMaximum > 0 && (m_bRandomOrder || m_iSelected >= m_iMaximum))
			return false;
		if (m_bUseTickets)
		{
			int used = allocated.Get(faction);
			if (used >= tickets)
				return false;
			allocated.Set(faction, used + 1);
		}
		m_iSelected++;
		return true;
	}

	//------------------------------------------------------------------------------------------------
	static GC_RespawnWavePreview Earliest(array<ref GC_RespawnWavePreview> waves, FactionKey faction)
	{
		GC_RespawnWavePreview next;
		foreach (GC_RespawnWavePreview wave : waves)
		{
			if (!wave.m_aFactions.IsEmpty() && !wave.m_aFactions.Contains(faction))
				continue;
			if (!next || wave.m_Deadline.Less(next.m_Deadline))
				next = wave;
		}
		return next;
	}
}

modded class GC_LobbyManager
{
	protected ref map<string, ref GC_RespawnWavePreview> m_mGC_AnnouncedWaves = new map<string, ref GC_RespawnWavePreview>();
	protected ref array<GC_LobbyPlayerController> m_aGC_NotifiedCasualties = {};
	protected bool m_bGC_NoticeQueued;

	//------------------------------------------------------------------------------------------------
	//! Shared by actual wave admission, ticket retries and the countdown. Never sort the roster.
	protected array<ref GC_RespawnWaveCandidate> GC_RespawnCandidates(array<string> factions)
	{
		array<ref GC_RespawnWaveCandidate> candidates = {};
		foreach (GC_Slot slot : GetSlots())
		{
			string faction;
			if (!GC_CanJoinRespawnWave(slot, factions, faction))
				continue;
			GC_RespawnWaveCandidate candidate = new GC_RespawnWaveCandidate(slot);
			candidate.m_sFaction = faction;
			candidate.InsertByDeath(candidates);
		}
		return candidates;
	}

	//------------------------------------------------------------------------------------------------
	//! Custom mission clocks publish the time to their next call to GC_QueueRespawnWave.
	//! Zero cancels the announcement. An immediate wave alone cannot predict another wave.
	bool GC_AnnounceRespawnWave(FactionKey faction, float seconds, int maximumPlayers = 0, bool useTickets = true)
	{
		if (!Replication.IsServer() || GetManager() != this || m_bShutdown || GetLobbyPhase() != SCR_EGameModeState.GAME
			|| !GetGame().GetFactionManager().GetFactionByKey(faction) || !(seconds >= 0 && seconds <= 86400)
			|| maximumPlayers < 0 || maximumPlayers > 1000000)
			return false;

		if (seconds == 0)
			m_mGC_AnnouncedWaves.Remove(faction);
		else
		{
			ChimeraWorld world = GetGame().GetWorld();
			GC_RespawnWavePreview preview = new GC_RespawnWavePreview();
			preview.m_Deadline = world.GetServerTimestamp().PlusSeconds(seconds);
			preview.m_aFactions.Insert(faction);
			preview.m_iMaximum = maximumPlayers;
			preview.m_bUseTickets = useTickets;
			m_mGC_AnnouncedWaves.Set(faction, preview);
		}
		GC_RefreshRespawnNotices();
		return true;
	}

	//------------------------------------------------------------------------------------------------
	//! Rebind only the same death and persistent claim. Keep its existing deadline and debit.
	void GC_RejoinRespawn(GC_Slot slot)
	{
		if (!Replication.IsServer() || GetManager() != this || m_bShutdown || GetLobbyPhase() != SCR_EGameModeState.GAME)
			return;
		GC_AuthoredRespawnRequest request = m_mGC_AuthoredRespawns.Get(slot.GetID());
		if (request && request.m_Slot == slot && request.m_Claim.m_iDeathOrder == slot.GetDeathOrder()
			&& !slot.GetUUID().IsEmpty() && slot.GetUUID() == request.m_Claim.m_sIdentity)
			request.m_Claim.m_iPlayer = slot.GetPlayerId();
		GC_RefreshRespawnNotices();
	}

	//------------------------------------------------------------------------------------------------
	//! Batch roster changes after possession, ticket reservation and role changes settle.
	void GC_RefreshRespawnNotices()
	{
		if (!Replication.IsServer() || GetManager() != this || m_bShutdown || m_bGC_NoticeQueued
			|| GetLobbyPhase() != SCR_EGameModeState.GAME)
			return;
		m_bGC_NoticeQueued = true;
		GetGame().GetCallqueue().CallLater(GC_PublishRespawnNotices, 0);
	}

	//------------------------------------------------------------------------------------------------
	protected void GC_PublishRespawnNotices()
	{
		m_bGC_NoticeQueued = false;
		// The last batch refreshes all recipients once the new balances are known.
		if (m_bGC_RespawnWaveActive || !Replication.IsServer() || GetManager() != this || m_bShutdown || GetLobbyPhase() != SCR_EGameModeState.GAME)
			return;

		ChimeraWorld world = GetGame().GetWorld();
		WorldTimestamp now = world.GetServerTimestamp();
		array<ref GC_RespawnWavePreview> waves = {};
		foreach (string key, GC_RespawnWavePreview announced : m_mGC_AnnouncedWaves)
		{
			if (announced.m_Deadline.Greater(now))
			{
				announced.m_iSelected = 0;
				waves.Insert(announced);
			}
		}
		if (m_MissionRuleEngine && GC_LobbyManager.Cast(this).GC_HasFrameworkSource(m_MissionRuleEngine))
			m_MissionRuleEngine.CollectRespawnPreviews(waves, now, MissionRuleTime(m_MissionRuleEngine));

		array<GC_LobbyPlayerController> recipients = {};
		if (!waves.IsEmpty() || !m_mGC_AuthoredRespawns.IsEmpty())
		{
			map<string, int> allocated = new map<string, int>();
			foreach (GC_RespawnWaveCandidate candidate : GC_RespawnCandidates(null))
			{
				GC_LobbyPlayerController owner = GC_LobbyPlayerController.Cast(GetGame().GetPlayerManager().GetPlayerController(candidate.m_iPlayer));
				if (!owner)
					continue;
				string faction = candidate.m_sFaction;
				int tickets = GC_GetFactionRespawnTickets(faction);
				WorldTimestamp deadline;
				GC_AuthoredRespawnRequest request = m_mGC_AuthoredRespawns.Get(candidate.m_iSlot);
				if (request && request.m_bAdmitted && GC_IsAuthoredRespawnEligible(request))
					deadline = request.m_Deadline;
				else
				{
					GC_RespawnWavePreview next = GC_RespawnWavePreview.Earliest(waves, faction);
					if (!next || !next.Select(faction, tickets, allocated))
						continue;
					if (!next.m_bUseTickets)
						tickets = -1;
					deadline = next.m_Deadline;
				}
				if (!deadline.Greater(now))
					continue;
				owner.GC_SetRespawnNotice(candidate.m_iSlot, deadline, tickets);
				recipients.Insert(owner);
			}
		}
		foreach (GC_LobbyPlayerController previous : m_aGC_NotifiedCasualties)
		{
			if (previous && !recipients.Contains(previous))
				previous.GC_ClearRespawnNotice();
		}
		m_aGC_NotifiedCasualties = recipients;
	}

	//------------------------------------------------------------------------------------------------
	protected void GC_ClearRespawnNotices()
	{
		GetGame().GetCallqueue().Remove(GC_PublishRespawnNotices);
		m_bGC_NoticeQueued = false;
		foreach (GC_LobbyPlayerController owner : m_aGC_NotifiedCasualties)
		{
			if (owner)
				owner.GC_ClearRespawnNotice();
		}
		m_aGC_NotifiedCasualties.Clear();
		m_mGC_AnnouncedWaves.Clear();
	}
}
