//! Presentation derived from the existing server sample. No population data crosses the network.
class GC_CaptureProgress
{
	static const int MAX_ROWS = 3;
	string m_sForce;
	bool m_bPresent;
	bool m_bLeftEnd;
	protected GC_AreaCaptureOptions m_Options;
	protected GC_ControlTeams m_Teams;
	protected bool m_bContested;
	protected bool m_bDefendersLead;
	protected GC_MissionAreaGeometry m_Area;
	string m_sTitle;
	string m_sFaction;
	protected bool m_bReverse;
	float m_fPosition;
	protected float m_fUntil = -1;
	string m_sStatus;
	int m_iDirection;

	//------------------------------------------------------------------------------------------------
	void GC_CaptureProgress(GC_RuleCondition check, GC_MissionAreaGeometry area)
	{
		m_Area = area;
		m_Options = check.m_Capture;
		m_Teams = check.m_ControlTeams;
		m_bReverse = (check.m_bLocalFactionShare && check.m_bShareAtMost) || check.m_bAreaProportionAtMost;
		m_sTitle = check.m_sAreaName;
		GC_CaptureMessages messages = m_Options.m_Messages;
		if (messages && !messages.m_sLocation.IsEmpty() && messages.m_sLocation != "the objective")
			m_sTitle = messages.m_sLocation;
		m_sTitle.Replace("\n", " ");
		m_sTitle.Replace("\r", " ");
		if (check.m_aAreaFactions && !check.m_aAreaFactions.IsEmpty())
		{
			if (check.m_aAreaFactions.Count() == 1)
			{
				m_sFaction = check.m_aAreaFactions[0];
				m_sForce = m_sFaction;
			}
			else
			{
				if (check.m_aAreaFactions.Count() <= 3)
					m_sForce = string.Join(" + ", check.m_aAreaFactions, true);
				if (m_sForce.IsEmpty() || m_sForce.Length() > 12)
					m_sForce = "Coalition";
			}
		}
		// Bound the owner snapshot even for long entity names. Preserve UTF-8 boundaries.
		int limit = 26 - Math.Min(12, m_sForce.Length());
		if (m_sTitle.Length() > limit)
		{
			while (limit > 0 && (m_sTitle.ToAscii(limit) & 192) == 128)
				limit--;
			m_sTitle = m_sTitle.Substring(0, limit) + "...";
		}
	}

	//------------------------------------------------------------------------------------------------
	void Hide()
	{
		m_fUntil = -1;
		m_sStatus = "";
		m_iDirection = 0;
		m_bPresent = false;
		m_fPosition = 0;
	}

	//------------------------------------------------------------------------------------------------
	void Update(GC_AreaCaptureState capture, float previous, int status, bool tied, float now, GC_MissionAreaObservation observation, bool waiting)
	{
		bool occupied = observation.IsOccupied();
		m_bContested = tied && occupied;
		if (waiting)
		{
			Hide();
			return;
		}
		float progress = capture.GetProgress();
		bool controlled = capture.IsCaptured() != m_bReverse;
		m_fPosition = 0;
		if (m_Options.m_fSeconds > 0)
			m_fPosition = progress / m_Options.m_fSeconds;
		if (controlled)
			m_fPosition = 1 - m_fPosition;

		// A completed change or a return to the starting point lingers briefly.
		if (status == 0 || status == 3 || (progress == 0 && (previous > 0 || status == 2 || status == 5)))
		{
			m_bDefendersLead = observation.DefendersLead();
			m_fUntil = now + 3;
			m_iDirection = 0;
			m_sStatus = "NEUTRAL";
			if (controlled)
				m_sStatus = "CAPTURED";
			return;
		}
		if (tied || status == 2 || status == 5)
		{
			if (progress == 0 && !occupied)
			{
				if (m_iDirection != 0 || m_sStatus == "PAUSED")
					Hide();
				return;
			}
			m_iDirection = 0;
			m_sStatus = "PAUSED";
			m_fUntil = now + m_Options.m_iCheckInterval;
		}
		if (progress != previous || status == 1 || status == 4)
		{
			m_bDefendersLead = observation.DefendersLead();
			m_iDirection = 1;
			m_sStatus = "CAPTURING";
			if (controlled)
			{
				m_iDirection = -1;
				m_sStatus = "NEUTRALIZING";
			}
			if (progress < previous)
			{
				m_iDirection = -m_iDirection;
				m_sStatus = "NEUTRALIZING";
				if (controlled)
					m_sStatus = "CAPTURING";
				if (m_Options.m_iInterruption == 3)
				{
					m_iDirection = 0;
					m_sStatus = "PAUSED";
				}
			}
		}
		if (progress > 0 || status == 1 || status == 4)
			m_fUntil = now + m_Options.m_iCheckInterval;
	}

	//------------------------------------------------------------------------------------------------
	bool IsActive(float now)
	{
		return m_fUntil > now && !m_sStatus.IsEmpty();
	}

	//------------------------------------------------------------------------------------------------
	string StatusFor(string viewer)
	{
		if (m_sStatus == "PAUSED" && m_bContested)
			return "CONTESTED";
		if (!m_Teams || !m_Teams.m_aDefenders.Contains(viewer))
			return m_sStatus;
		if (m_sStatus == "CAPTURING")
			return "UNDER ATTACK";
		if (m_bDefendersLead && m_sStatus == "NEUTRALIZING")
			return "DEFENDING";
		if (m_bDefendersLead && m_sStatus == "NEUTRAL")
			return "SECURED";
		return m_sStatus;
	}

	//------------------------------------------------------------------------------------------------
	bool CanSee(IEntity character, string viewer)
	{
		if (m_Options.m_bShowProgress == GC_ECaptureAudience.PARTICIPANTS)
			return m_Teams && m_Teams.m_aParticipants.Contains(viewer);
		if (m_Options.m_bShowProgress == GC_ECaptureAudience.SELECTED)
			return m_Teams && m_Teams.m_aViewers.Contains(viewer);
		if (m_Options.m_bShowProgress == GC_ECaptureAudience.EVERYONE)
			return true;
		return m_Options.m_bShowProgress == GC_ECaptureAudience.INSIDE && character && m_Area
			&& m_Area.ContainsEntity(character, character.GetOrigin());
	}

	//------------------------------------------------------------------------------------------------
	static void Publish(GC_LobbyManager manager, map<GC_RuleCondition, ref GC_CaptureProgress> rows, float now)
	{
		if (!Replication.IsServer() || manager != GC_LobbyManager.GetManager() || manager.GetLobbyPhase() != SCR_EGameModeState.GAME)
			return;
		// A challenger can be inside an active objective while its own timer is waiting.
		set<string> active = new set<string>();
		foreach (GC_RuleCondition check, GC_CaptureProgress row : rows)
		{
			if (row.IsActive(now))
				active.Insert(check.m_sAreaName);
		}
		if (active.IsEmpty())
			return;

		PlayerManager players = GetGame().GetPlayerManager();
		array<int> ids = {};
		players.GetPlayers(ids);
		foreach (int id : ids)
		{
			GC_LobbyPlayerController owner = GC_LobbyPlayerController.Cast(players.GetPlayerController(id));
			if (!owner)
				continue;
			IEntity character = GC_LobbyPlayerController.ResolvePlayingCharacter(players, id);
			GC_CaptureSnapshot snapshot = new GC_CaptureSnapshot(rows, active, character, now);
			snapshot.Send(owner);
		}
	}
}
