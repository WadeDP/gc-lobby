//! Presentation derived from the existing server sample. No population data crosses the network.
class GC_CaptureProgress
{
	static const int MAX_ROWS = 3;
	string m_sForce;
	int m_iSide = 1;
	protected GC_AreaCaptureOptions m_Options;
	protected string m_sTitle;
	protected string m_sFaction;
	protected bool m_bReverse;
	protected float m_fPosition;
	protected float m_fUntil = -1;
	protected string m_sStatus;
	protected int m_iDirection;

	//------------------------------------------------------------------------------------------------
	void GC_CaptureProgress(GC_RuleCondition check)
	{
		m_Options = check.m_Capture;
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
		if (!m_sForce.IsEmpty())
			m_sTitle += "   /   " + m_sForce;
	}

	//------------------------------------------------------------------------------------------------
	void Hide()
	{
		m_fUntil = -1;
		m_sStatus = "";
	}

	//------------------------------------------------------------------------------------------------
	void Update(GC_AreaCaptureState capture, float previous, int status, bool tied, float now)
	{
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
			m_fUntil = now + 3;
			m_iDirection = 0;
			m_sStatus = "NEUTRAL";
			if (controlled)
				m_sStatus = "CAPTURED";
			return;
		}
		if (tied || status == 2 || status == 5)
		{
			if (progress == 0)
			{
				if (m_iDirection != 0)
					Hide();
				return;
			}
			m_iDirection = 0;
			m_sStatus = "PAUSED";
		}
		if (progress != previous || status == 1 || status == 4)
		{
			m_iDirection = 1;
			m_sStatus = "CAPTURING";
			if (controlled)
			{
				m_iDirection = -1;
				m_sStatus = "LOSING";
			}
			if (progress < previous)
			{
				m_iDirection = -m_iDirection;
				m_sStatus = "RETURNING";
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
	protected bool CanSee(Faction faction)
	{
		GC_CaptureMessages messages = m_Options.m_Messages;
		return !messages || !messages.m_aFactions || messages.m_aFactions.IsEmpty()
			|| (faction && messages.m_aFactions.Contains(faction.GetFactionKey()));
	}

	//------------------------------------------------------------------------------------------------
	static void Publish(GC_LobbyManager manager, map<GC_RuleCondition, ref GC_CaptureProgress> rows, float now)
	{
		if (!Replication.IsServer() || manager != GC_LobbyManager.GetManager() || manager.GetLobbyPhase() != SCR_EGameModeState.GAME)
			return;
		array<GC_CaptureProgress> active = {};
		foreach (GC_RuleCondition check, GC_CaptureProgress row : rows)
		{
			if (row.m_fUntil > now && !row.m_sStatus.IsEmpty())
				active.Insert(row);
		}
		if (active.IsEmpty())
			return;

		PlayerManager players = GetGame().GetPlayerManager();
		SCR_FactionManager factions = SCR_FactionManager.Cast(GetGame().GetFactionManager());
		array<int> ids = {};
		array<GC_CaptureProgress> visible = {};
		array<string> titles = {};
		array<string> keys = {};
		array<string> states = {};
		array<float> positions = {};
		array<int> directions = {};
		players.GetPlayers(ids);
		foreach (int id : ids)
		{
			GC_LobbyPlayerController owner = GC_LobbyPlayerController.Cast(players.GetPlayerController(id));
			if (!owner)
				continue;
			Faction faction;
			if (factions)
				faction = factions.GetPlayerFaction(id);
			visible.Clear();
			foreach (GC_CaptureProgress candidate : active)
			{
				if (candidate.CanSee(faction))
					visible.Insert(candidate);
			}
			if (visible.IsEmpty())
				continue;
			// Cycle additional objectives without expanding the stack across the screen.
			int start = 0;
			if (visible.Count() > MAX_ROWS)
			{
				int page = Math.Floor(now / 5);
				start = (page * MAX_ROWS) % visible.Count();
			}
			titles.Clear();
			keys.Clear();
			states.Clear();
			positions.Clear();
			directions.Clear();
			for (int i; i < MAX_ROWS && i < visible.Count(); i++)
			{
				GC_CaptureProgress item = visible[(start + i) % visible.Count()];
				titles.Insert(item.m_sTitle);
				keys.Insert(item.m_sFaction);
				states.Insert(item.m_sStatus);
				positions.Insert(item.m_iSide * item.m_fPosition);
				directions.Insert(item.m_iSide * item.m_iDirection);
			}
			owner.GC_SendCaptureHud(titles, keys, states, positions, directions);
		}
	}
}
