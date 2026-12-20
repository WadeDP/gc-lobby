class GC_VoteCandidate
{
	string m_sRow;
	string m_sMode;
	int m_iMinimum;
	int m_iCapacity;
	int m_iDistance;
	int m_iAppearances;
}

//! The server owns each POSTGAME round. Catalogue credentials never leave authority.
class GC_MissionVote
{
	static const int MAX_MISSIONS = 6;
	protected static const int REROLL_SECONDS = 60;
	protected static const int FAST_FINISH_SECONDS = 10;

	protected GC_LobbyManager m_Manager;
	protected RestContext m_Context;
	protected ref GC_WebsiteRoutes m_Routes = new GC_WebsiteRoutes();
	protected ref RestCallback m_Callback;
	protected ref RestCallback m_LaunchCallback;
	protected ref array<ref GC_VoteCandidate> m_aCandidates = {};
	protected ref set<string> m_CandidateIds = new set<string>();
	protected ref array<ref GC_VoteCandidate> m_aChoices = {};
	// After the mission counts, reserve Re-roll (-1 if unavailable) and Abstain.
	protected ref array<int> m_aCounts = {};
	protected ref map<string, int> m_mBallots = new map<string, int>();
	protected string m_sRound;
	protected string m_sWinnerId;
	protected string m_sStatus = "#GC-Vote_NotConfigured";
	protected int m_iOffset;
	protected int m_iWinner = -1;
	protected int m_iLaunchAttempts;
	protected int m_iStatusChecks;
	protected bool m_bFetchingCatalog;
	protected WorldTimestamp m_Deadline;
	protected bool m_bPublished;
	protected bool m_bCountsQueued;
	protected int m_iRevision;
	protected bool m_bStarted;
	protected bool m_bClosed;
	protected bool m_bStopped;

	//------------------------------------------------------------------------------------------------
	void GC_MissionVote(GC_LobbyManager manager)
	{
		m_Manager = manager;
	}

	//------------------------------------------------------------------------------------------------
	protected bool IsCurrent()
	{
		return !m_bStopped && m_Manager && Replication.IsServer() && GC_LobbyManager.GetManager() == m_Manager;
	}

	//------------------------------------------------------------------------------------------------
	protected void Prepare()
	{
		m_Context = GC_MissionServerConnection.Open(m_sStatus, m_Routes);
		if (!m_Context)
		{
			GC_AdminActionLogger.Log(0, "vote-catalog", "", m_sStatus);
			return;
		}
		m_Callback = new RestCallback();
		m_Callback.SetOnSuccess(OnCatalog);
		m_Callback.SetOnError(OnError);
		m_sStatus = "#GC-Vote_Loading";
	}

	//------------------------------------------------------------------------------------------------
	protected void FetchPage()
	{
		m_bFetchingCatalog = true;
		m_Context.GET(m_Callback, m_Routes.m_sVoting + "?offset=" + m_iOffset);
	}

	//------------------------------------------------------------------------------------------------
	protected void OnError(RestCallback callback)
	{
		if (IsCurrent() && !m_bClosed)
		{
			m_bFetchingCatalog = false;
			m_sStatus = GC_MissionServerConnection.GetFailureStatus(callback);
			Publish();
			GC_AdminActionLogger.Log(0, "vote-catalog", "", GC_MissionServerConnection.DescribeFailure(callback, m_sStatus));
		}
	}

	//------------------------------------------------------------------------------------------------
	protected void OnCatalog(RestCallback callback)
	{
		if (!IsCurrent() || m_bClosed)
			return;
		m_bFetchingCatalog = false;
		JsonLoadContext json = new JsonLoadContext(false);
		array<string> rows = {};
		int version, next;
		if (callback.GetData().Length() > 262144 || !json.LoadFromString(callback.GetData()) || !json.ReadValue("version", version) || version != 1
			|| !json.ReadValue("rows", rows) || rows.Count() > 25 || !json.ReadValue("nextOffset", next))
		{
			m_sStatus = "#GC-Vote_InvalidResponse";
			Publish();
			GC_AdminActionLogger.Log(0, "vote-catalog", "offset=" + m_iOffset, m_sStatus);
			return;
		}
		AddCandidates(rows);
		if (next >= 0)
		{
			if (next != m_iOffset + 25)
			{
				m_sStatus = "#GC-Vote_InvalidResponse";
				Publish();
				GC_AdminActionLogger.Log(0, "vote-catalog", "offset=" + m_iOffset, m_sStatus);
				return;
			}
			if (next <= 1000)
			{
				m_iOffset = next;
				FetchPage();
				return;
			}
		}
		if (m_bStarted)
			SelectCandidates();
	}

	//------------------------------------------------------------------------------------------------
	void Start()
	{
		if (!IsCurrent() || m_bStarted || m_Manager.GetLobbyPhase() != SCR_EGameModeState.POSTGAME)
			return;
		m_bStarted = true;
		m_Manager.m_OnPlayerDisconnected.Insert(CheckFastFinish);
		float duration = Math.Max(0, 120 - Math.Max(0, m_Manager.GetPhaseElapsedTime()));
		// The original two-minute vote has an early decision at one minute.
		StartRound(duration, REROLL_SECONDS);
		BeginBallot();
	}

	//------------------------------------------------------------------------------------------------
	protected void StartRound(float duration, int secondsBeforeClose)
	{
		m_mBallots.Clear();
		m_iRevision = 0;
		m_bPublished = false;
		m_sRound = PersistenceIdUtils.Generate();
		m_sRound.ToLower();
		SetDeadline(duration, secondsBeforeClose);
	}

	//------------------------------------------------------------------------------------------------
	protected void SetDeadline(float duration, int secondsBeforeClose)
	{
		GetGame().GetCallqueue().Remove(PublishCounts);
		m_bCountsQueued = false;
		GetGame().GetCallqueue().Remove(CheckBallot);
		ChimeraWorld world = GetGame().GetWorld();
		m_Deadline = world.GetServerTimestamp().PlusSeconds(duration);
		GetGame().GetCallqueue().CallLater(CheckBallot, Math.Max(1, Math.Ceil((duration - secondsBeforeClose) * 1000)), false, secondsBeforeClose);
	}

	//------------------------------------------------------------------------------------------------
	protected void BeginBallot()
	{
		if (!IsCurrent() || m_bClosed || m_Manager.GetLobbyPhase() != SCR_EGameModeState.POSTGAME)
			return;
		GetGame().GetCallqueue().Remove(BeginBallot);
		GC_MissionCatalog catalog = m_Manager.GC_GetMissionCatalog();
		if (catalog)
			catalog.m_OnSettled.Remove(BeginBallot);
		array<string> rows = {};
		if (catalog && catalog.CopyBallots(rows))
		{
			m_bFetchingCatalog = false;
			AddCandidates(rows);
			SelectCandidates();
			return;
		}
		// Very short missions can finish during warmup. Keep time for the legacy ballot.
		if (catalog && catalog.IsLoading() && Remaining() > 105)
		{
			m_bFetchingCatalog = true;
			catalog.m_OnSettled.Insert(BeginBallot);
			GetGame().GetCallqueue().CallLater(BeginBallot, (Remaining() - 105) * 1000);
			return;
		}
		m_bFetchingCatalog = false;
		Prepare();
		if (m_Context)
			FetchPage();
		else
			Publish();
	}

	//------------------------------------------------------------------------------------------------
	protected void AddCandidates(array<string> rows)
	{
		foreach (string row : rows)
		{
			JsonLoadContext json = new JsonLoadContext(false);
			string id;
			if (row.Length() > 3800 || !json.LoadFromString(row) || !json.ReadValue("id", id))
				continue;
			id.ToLower();
			if (m_CandidateIds.Contains(id))
				continue;
			string mode = GetMissionType(json);
			if (IsExcludedFromVoting(mode))
				continue;

			string clean = GC_MissionClientPayload.Mission(json, "vote");
			if (clean.IsEmpty() || clean.Length() > 3800)
				continue;

			GC_VoteCandidate candidate = new GC_VoteCandidate();
			candidate.m_sRow = clean;
			candidate.m_sMode = mode;
			json.ReadValue("minPlayers", candidate.m_iMinimum);
			json.ReadValue("maxPlayers", candidate.m_iCapacity);
			m_CandidateIds.Insert(id);
			m_aCandidates.Insert(candidate);
		}
	}

	//------------------------------------------------------------------------------------------------
	protected void SelectCandidates()
	{
		if (m_bClosed)
			return;
		array<int> players = {};
		GetGame().GetPlayerManager().GetPlayers(players);
		SelectForPopulation(players.Count());
		Publish();
		GC_AdminActionLogger.Log(0, "vote-catalog", string.Format("eligible=%1 players=%2 choices=%3", m_aCandidates.Count(), players.Count(), m_aChoices.Count()), m_sStatus);
	}

	//------------------------------------------------------------------------------------------------
	protected void SelectForPopulation(int players)
	{
		m_sStatus = "#GC-Vote_Empty";
		// Prefer a broad range for small groups, then let the 20% margin take over.
		int lower = players - players / 5;
		int upper = Math.Max(players + players / 5, Math.Min(25, players + 15));

		array<ref GC_VoteCandidate> available = {};
		// Never repeat a mission from the immediately preceding ballot.
		foreach (GC_VoteCandidate candidate : m_aCandidates)
		{
			if (m_aChoices.Contains(candidate))
				continue;

			int maximum = candidate.m_iCapacity;
			// A missing capacity is a last resort. Authored limits never disqualify a mission.
			if (maximum <= 0)
				candidate.m_iDistance = int.MAX;
			else
				candidate.m_iDistance = Math.Max(Math.Max(0, candidate.m_iMinimum - players), Math.Max(lower - maximum, maximum - upper));
			available.Insert(candidate);
		}

		// Reserve one of each mode per row before opening any unfilled slots.
		array<string> requests = {"TVT", "COOP", "TVT", "COOP"};
		array<ref GC_VoteCandidate> selected = {};
		foreach (string mode : requests)
			PickCandidate(available, selected, mode);
		while (selected.Count() < MAX_MISSIONS && !available.IsEmpty())
			PickCandidate(available, selected, "");

		m_aChoices = selected;
		m_aCounts.Clear();
		m_aCounts.Resize(selected.Count());
		if (!selected.IsEmpty())
		{
			if (m_aCandidates.Count() > selected.Count())
				m_aCounts.Insert(0);
			else
				m_aCounts.Insert(-1);
			m_aCounts.Insert(0);
			m_sStatus = "#GC-Vote_Choose";
		}
	}

	//------------------------------------------------------------------------------------------------
	protected void PickCandidate(array<ref GC_VoteCandidate> available, array<ref GC_VoteCandidate> selected, string mode)
	{
		// All in-range capacities tie. At equal distance, rotate through the least shown missions.
		array<int> choices = {};
		int fewestAppearances = int.MAX;
		int bestDistance = int.MAX;
		foreach (int position, GC_VoteCandidate candidate : available)
		{
			if (!mode.IsEmpty() && (candidate.m_sMode != mode || candidate.m_iDistance > 0))
				continue;
			if (candidate.m_iDistance > bestDistance)
				continue;

			if (candidate.m_iDistance == bestDistance && candidate.m_iAppearances > fewestAppearances)
				continue;
			if (candidate.m_iDistance < bestDistance || candidate.m_iAppearances < fewestAppearances)
			{
				bestDistance = candidate.m_iDistance;
				fewestAppearances = candidate.m_iAppearances;
				choices.Clear();
			}
			choices.Insert(position);
		}
		if (choices.IsEmpty())
			return;

		int pick = choices[Math.RandomInt(0, choices.Count())];
		available[pick].m_iAppearances++;
		int insert = 0;
		while (insert < selected.Count() && selected[insert].m_iCapacity >= available[pick].m_iCapacity)
			insert++;
		selected.InsertAt(available[pick], insert);
		available.Remove(pick);
	}

	//------------------------------------------------------------------------------------------------
	static string NormalizeMissionType(string mode)
	{
		mode.TrimInPlace();
		mode.ToUpper();
		if (mode == "CO-OP")
			return "COOP";
		if (mode == "CO-TVT")
			return "COTVT";
		return mode;
	}

	//------------------------------------------------------------------------------------------------
	protected static bool IsExcludedFromVoting(string mode)
	{
		return mode == "BROKEN" || mode == "LOL" || mode == "LOL - NON-SERIOUS MISSION"
			|| mode == "LULL" || mode == "TRNG" || mode == "TRAINING";
	}

	//------------------------------------------------------------------------------------------------
	static string GetMissionType(JsonLoadContext json)
	{
		string mode, name, tags;
		json.ReadValue("missionType", mode);
		mode = NormalizeMissionType(mode);
		if (!mode.IsEmpty())
			return mode;

		// Older catalogues carry the mode in the title or as a separate search tag.
		json.ReadValue("name", name);
		json.ReadValue("tags", tags);
		array<string> labels = {};
		tags.Split(" · ", labels, true);
		int space = name.IndexOf(" ");
		if (space > 0)
			labels.Insert(name.Substring(0, space));
		else if (space == -1)
			labels.Insert(name);

		string fallback;
		foreach (string label : labels)
		{
			mode = NormalizeMissionType(label);
			if (IsExcludedFromVoting(mode))
				return mode;
			if (fallback.IsEmpty() && (mode == "TVT" || mode == "COOP" || mode == "COTVT"))
				fallback = mode;
		}
		return fallback;
	}

	//------------------------------------------------------------------------------------------------
	protected bool HasCandidate(int index)
	{
		return index >= 0 && index < m_aChoices.Count();
	}

	//------------------------------------------------------------------------------------------------
	int Remaining()
	{
		if (!m_Deadline)
			return 0;
		ChimeraWorld world = GetGame().GetWorld();
		return Math.Max(0, Math.Ceil(m_Deadline.DiffSeconds(world.GetServerTimestamp())));
	}

	//------------------------------------------------------------------------------------------------
	void CastVote(GC_LobbyPlayerController controller, string round, int choice)
	{
		if (!IsCurrent() || !m_bStarted || m_bClosed || Remaining() <= 0 || round != m_sRound
			|| m_Manager.GetLobbyPhase() != SCR_EGameModeState.POSTGAME
			|| choice < 0 || choice >= m_aCounts.Count() || m_aCounts[choice] < 0)
			return;
		int playerId = controller.GetPlayerId();
		if (!GetGame().GetPlayerManager().IsPlayerConnected(playerId)
			|| GetGame().GetPlayerManager().GetPlayerController(playerId) != controller)
			return;
		string identity = SCR_PlayerIdentityUtils.GetPlayerIdentityId(playerId);
		if (identity.IsEmpty())
			return;
		int previous;
		if (m_mBallots.Find(identity, previous))
		{
			if (previous == choice)
				return;
			m_aCounts[previous] = m_aCounts[previous] - 1;
		}
		m_mBallots.Set(identity, choice);
		m_aCounts[choice] = m_aCounts[choice] + 1;
		m_iRevision++;
		if (!m_bCountsQueued)
		{
			m_bCountsQueued = true;
			GetGame().GetCallqueue().CallLater(PublishCounts, 100);
		}
		CheckFastFinish(0);
	}

	//------------------------------------------------------------------------------------------------
	//! Include Re-roll and exclude Abstain. A tie for first gives a lead of zero.
	protected int VoteLead()
	{
		int first, second;
		for (int i; i < m_aCounts.Count() - 1; i++)
		{
			int count = m_aCounts[i];
			if (count > first)
			{
				second = first;
				first = count;
			}
			else if (count > second)
				second = count;
		}
		return first - second;
	}

	//------------------------------------------------------------------------------------------------
	protected bool ShouldFastFinish(int connected, int uncast)
	{
		return connected > 0 && (uncast * 10 <= connected || VoteLead() > uncast);
	}

	//------------------------------------------------------------------------------------------------
	protected void CheckFastFinish(int departingPlayerId)
	{
		if (!IsCurrent() || m_bClosed || m_Manager.GetLobbyPhase() != SCR_EGameModeState.POSTGAME
			|| Remaining() <= FAST_FINISH_SECONDS || m_mBallots.IsEmpty())
			return;

		PlayerManager manager = GetGame().GetPlayerManager();
		// Skip identity lookups when even counting disconnected voters cannot trigger either rule.
		int population = manager.GetPlayerCount();
		if (departingPlayerId == 0 && !ShouldFastFinish(population, population - m_mBallots.Count()))
			return;

		// Retain cast votes, but measure 90% participation among connected players only.
		array<int> players = {};
		manager.GetPlayers(players);
		int connected, uncast;
		foreach (int playerId : players)
		{
			if (playerId == departingPlayerId)
				continue;
			connected++;
			if (!m_mBallots.Contains(SCR_PlayerIdentityUtils.GetPlayerIdentityId(playerId)))
				uncast++;
		}
		if (!ShouldFastFinish(connected, uncast))
			return;

		// Replace the early re-roll check too. The final tally decides, even if the lead changes.
		SetDeadline(FAST_FINISH_SECONDS, 0);
		Publish();
	}

	//------------------------------------------------------------------------------------------------
	protected void PublishCounts()
	{
		m_bCountsQueued = false;
		if (IsCurrent() && !m_bClosed && m_Manager.GetLobbyPhase() == SCR_EGameModeState.POSTGAME)
			m_Manager.GC_PublishVoteCounts(m_sRound, m_iRevision, m_aCounts);
	}

	//------------------------------------------------------------------------------------------------
	//! The first publication includes cards. Selections are always private to the owner.
	protected void Publish()
	{
		if (!IsCurrent() || !m_bStarted || m_Manager.GetLobbyPhase() != SCR_EGameModeState.POSTGAME)
			return;
		string known;
		if (m_bPublished)
			known = m_sRound;
		m_bPublished = true;
		PlayerManager players = GetGame().GetPlayerManager();
		array<int> ids = {};
		players.GetPlayers(ids);
		foreach (int id : ids)
		{
			GC_LobbyPlayerController owner = GC_LobbyPlayerController.Cast(players.GetPlayerController(id));
			if (owner)
				Deliver(owner, known);
		}
	}

	//------------------------------------------------------------------------------------------------
	protected void SetStatus(string status)
	{
		if (m_sStatus == status)
			return;
		m_sStatus = status;
		Publish();
	}

	//------------------------------------------------------------------------------------------------
	void Deliver(GC_LobbyPlayerController controller, string knownRound)
	{
		if (!IsCurrent() || !m_bStarted || (m_bFetchingCatalog && !m_bClosed) || m_Manager.GetLobbyPhase() != SCR_EGameModeState.POSTGAME)
			return;
		int selected = -1;
		string identity = SCR_PlayerIdentityUtils.GetPlayerIdentityId(controller.GetPlayerId());
		if (!identity.IsEmpty() && !m_mBallots.Find(identity, selected))
			selected = -1;
		controller.GC_SendVoteState(m_sRound, m_sStatus, m_Deadline, m_aCounts, selected, m_iWinner, m_bClosed, m_iRevision);
		if (knownRound != m_sRound)
		{
			foreach (int index, GC_VoteCandidate choice : m_aChoices)
				controller.GC_SendVoteCard(m_sRound, index, choice.m_sRow);
		}
	}

	//------------------------------------------------------------------------------------------------
	protected bool RerollLeads()
	{
		if (m_aChoices.IsEmpty())
			return false;
		int votes = m_aCounts[m_aChoices.Count()];
		for (int i; i < m_aChoices.Count(); i++)
		{
			if (m_aCounts[i] >= votes)
				return false;
		}
		return true;
	}

	//------------------------------------------------------------------------------------------------
	protected void CheckBallot(int secondsBeforeClose)
	{
		if (!IsCurrent() || m_Manager.GetLobbyPhase() != SCR_EGameModeState.POSTGAME)
		{
			Stop();
			return;
		}
		if (m_bClosed)
			return;
		ChimeraWorld world = GetGame().GetWorld();
		float remaining = m_Deadline.DiffSeconds(world.GetServerTimestamp());
		if (remaining > secondsBeforeClose)
		{
			GetGame().GetCallqueue().CallLater(CheckBallot, Math.Ceil((remaining - secondsBeforeClose) * 1000), false, secondsBeforeClose);
			return;
		}
		if (RerollLeads())
		{
			StartRound(REROLL_SECONDS, 0);
			SelectCandidates();
			return;
		}
		if (remaining > 0)
		{
			GetGame().GetCallqueue().CallLater(CheckBallot, Math.Ceil(remaining * 1000), false, 0);
			return;
		}
		m_bClosed = true;
		m_Manager.m_OnPlayerDisconnected.Remove(CheckFastFinish);
		GetGame().GetCallqueue().Remove(PublishCounts);
		m_iWinner = PickWinner();
		if (m_iWinner < 0)
		{
			SetStatus("#GC-Vote_EndedEmpty");
			return;
		}
		SetStatus("#GC-Vote_LoadingWinner");
		GetGame().GetCallqueue().CallLater(LoadWinner, 3000);
	}

	//------------------------------------------------------------------------------------------------
	protected int PickWinner()
	{
		int highest = 0;
		array<int> tied = {};
		foreach (int index, int count : m_aCounts)
		{
			if (count <= 0 || !HasCandidate(index))
				continue;
			if (count > highest)
			{
				highest = count;
				tied.Clear();
			}
			if (count == highest)
				tied.Insert(index);
		}
		if (tied.IsEmpty())
			return -1;
		return tied[Math.RandomInt(0, tied.Count())];
	}

	//------------------------------------------------------------------------------------------------
	protected void LoadWinner()
	{
		if (!IsCurrent() || m_Manager.GetLobbyPhase() != SCR_EGameModeState.POSTGAME || !m_bClosed || !HasCandidate(m_iWinner))
			return;
		JsonLoadContext json = new JsonLoadContext(false);
		if (!json.LoadFromString(m_aChoices[m_iWinner].m_sRow) || !json.ReadValue("id", m_sWinnerId)
			|| !GC_MissionServerConnection.IsRequestId(m_sWinnerId))
		{
			SetStatus("#GC-Vote_LoadFailed");
			return;
		}

		// A cached ballot needs no website connection until the winner is submitted.
		if (!m_Context)
		{
			string connectionStatus;
			m_Context = GC_MissionServerConnection.Open(connectionStatus, m_Routes);
			if (!m_Context)
			{
				SetStatus(connectionStatus);
				GC_AdminActionLogger.Log(0, "vote-launch", m_sWinnerId, m_sStatus);
				return;
			}
		}
		m_iLaunchAttempts++;
		m_LaunchCallback = new RestCallback();
		m_LaunchCallback.SetOnSuccess(OnLaunchResponse);
		m_LaunchCallback.SetOnError(OnLaunchError);
		JsonSaveContext body = new JsonSaveContext();
		body.WriteValue("requestId", m_sRound);
		body.WriteValue("missionId", m_sWinnerId);
		GC_AdminActionLogger.Log(0, "vote-launch", m_sWinnerId, "submitted round=" + m_sRound);
		m_Context.POST(m_LaunchCallback, m_Routes.m_sVoteLaunch, body.SaveToString());
	}

	//------------------------------------------------------------------------------------------------
	protected void OnLaunchResponse(RestCallback callback)
	{
		if (!IsCurrent() || m_Manager.GetLobbyPhase() != SCR_EGameModeState.POSTGAME)
			return;
		JsonLoadContext json = new JsonLoadContext(false);
		string requestId, status;
		int version;
		if (callback.GetData().Length() > 1024 || !json.LoadFromString(callback.GetData())
			|| !json.ReadValue("version", version) || version != 1 || !json.ReadValue("requestId", requestId)
			|| requestId != m_sRound || !json.ReadValue("status", status))
		{
			SetStatus("#GC-Vote_LaunchUnknown");
			GC_AdminActionLogger.Log(0, "vote-launch", m_sWinnerId, "invalid-response round=" + m_sRound);
			return;
		}
		if (status == "queued")
			SetStatus("#GC-Vote_LaunchQueued");
		else if (status == "running" || status == "completed")
			SetStatus("#GC-Vote_LaunchRunning");
		else
			SetStatus("#GC-Vote_LoadFailed");
		if (m_iStatusChecks == 0 || (status != "queued" && status != "running"))
			GC_AdminActionLogger.Log(0, "vote-launch", m_sWinnerId, m_sStatus + " round=" + m_sRound);
		if (status == "queued" || status == "running")
			ScheduleStatusCheck();
	}

	//------------------------------------------------------------------------------------------------
	protected void ScheduleStatusCheck()
	{
		if (!IsCurrent() || m_Manager.GetLobbyPhase() != SCR_EGameModeState.POSTGAME)
			return;
		if (m_iStatusChecks >= 60)
		{
			SetStatus("#GC-Vote_LaunchUnknown");
			return;
		}
		GetGame().GetCallqueue().CallLater(CheckLaunchStatus, 5000);
	}

	//------------------------------------------------------------------------------------------------
	protected void CheckLaunchStatus()
	{
		if (!IsCurrent() || m_Manager.GetLobbyPhase() != SCR_EGameModeState.POSTGAME)
			return;
		m_iStatusChecks++;
		m_LaunchCallback = new RestCallback();
		m_LaunchCallback.SetOnSuccess(OnLaunchResponse);
		m_LaunchCallback.SetOnError(OnLaunchStatusError);
		m_Context.GET(m_LaunchCallback, m_Routes.WithId(m_Routes.m_sVoteStatus, m_sRound));
	}

	//------------------------------------------------------------------------------------------------
	protected void OnLaunchStatusError(RestCallback callback)
	{
		ScheduleStatusCheck();
	}

	//------------------------------------------------------------------------------------------------
	protected void OnLaunchError(RestCallback callback)
	{
		if (!IsCurrent() || m_Manager.GetLobbyPhase() != SCR_EGameModeState.POSTGAME)
			return;
		int code = callback.GetHttpCode();
		string failure = GC_MissionServerConnection.GetFailureStatus(callback);
		if (failure != "#GC-Vote_Unavailable")
		{
			SetStatus(failure);
			GC_AdminActionLogger.Log(0, "vote-launch", m_sWinnerId, GC_MissionServerConnection.DescribeFailure(callback, failure));
			return;
		}
		bool uncertain = code < 400 || code >= 500;
		if (uncertain && m_iLaunchAttempts < 2)
		{
			GetGame().GetCallqueue().CallLater(LoadWinner, 2000);
			return;
		}
		if (uncertain)
			SetStatus("#GC-Vote_LaunchUnknown");
		else
			SetStatus("#GC-Vote_LoadFailed");
		GC_AdminActionLogger.Log(0, "vote-launch", m_sWinnerId, string.Format("http=%1 round=%2", code, m_sRound));
	}

	//------------------------------------------------------------------------------------------------
	void Stop()
	{
		m_bStopped = true;
		if (m_Manager)
			m_Manager.m_OnPlayerDisconnected.Remove(CheckFastFinish);
		if (GetGame())
		{
			GetGame().GetCallqueue().Remove(CheckBallot);
			GetGame().GetCallqueue().Remove(PublishCounts);
			if (m_Manager && m_Manager.GC_GetMissionCatalog())
				m_Manager.GC_GetMissionCatalog().m_OnSettled.Remove(BeginBallot);
			GetGame().GetCallqueue().Remove(BeginBallot);
			GetGame().GetCallqueue().Remove(LoadWinner);
			GetGame().GetCallqueue().Remove(CheckLaunchStatus);
		}
	}
}
