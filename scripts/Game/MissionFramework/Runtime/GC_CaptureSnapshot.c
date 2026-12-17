//! Choose the two relevant ends of a visible objective without merging its gameplay conditions.
class GC_CaptureCard
{
	GC_CaptureProgress m_Primary;
	GC_CaptureProgress m_Other;
	protected int m_iPrimaryRank;
	protected int m_iOtherRank;
	protected bool m_bMultiple;

	//------------------------------------------------------------------------------------------------
	//! Prefer motion over lingering results. With three or more teams, show the current push
	//! and the side being displaced, including a challenger waiting at neutral.
	void Include(GC_CaptureProgress row, float now)
	{
		if (m_Other && row.m_sFaction != m_Primary.m_sFaction && row.m_sFaction != m_Other.m_sFaction)
			m_bMultiple = true;
		int rank;
		if (row.IsActive(now))
		{
			rank = 2;
			if (row.m_sStatus == "CAPTURED")
				rank = 3;
			else if (row.m_sStatus == "PAUSED" && row.m_fPosition > 0)
				rank = 4;
			else if (row.m_iDirection < 0)
				rank = 5;
			else if (row.m_iDirection > 0)
				rank = 6;
		}
		else if (row.m_bPresent)
			rank = 1;
		if (!row.m_bPresent && row.m_fPosition == 0 && row.m_sStatus == "PAUSED")
			rank = 0;

		if (!m_Primary || rank > m_iPrimaryRank)
		{
			if (m_Primary && m_Primary.m_sFaction != row.m_sFaction)
			{
				m_Other = m_Primary;
				m_iOtherRank = m_iPrimaryRank;
			}
			m_Primary = row;
			m_iPrimaryRank = rank;
		}
		else if (m_Primary.m_sFaction != row.m_sFaction && (!m_Other || rank > m_iOtherRank))
		{
			m_Other = row;
			m_iOtherRank = rank;
		}
	}

	//------------------------------------------------------------------------------------------------
	void Append(GC_CaptureSnapshot snapshot, float now, string viewer)
	{
		string title = m_Primary.m_sTitle;
		string leftKey;
		string rightKey = m_Primary.m_sFaction;
		float left;
		float right = m_Primary.m_fPosition;
		int direction = m_Primary.m_iDirection;
		bool dual = m_Other && m_Primary.m_bPresent && m_Other.m_bPresent && !rightKey.IsEmpty() && !m_Other.m_sFaction.IsEmpty();
		if (dual)
		{
			leftKey = m_Other.m_sFaction;
			if (m_Other.IsActive(now))
				left = m_Other.m_fPosition;
			// Stable endpoints even when the primary changes or the sampler iterates in reverse.
			if ((m_bMultiple && m_Primary.m_bLeftEnd) || (!m_bMultiple && rightKey.Compare(leftKey) < 0))
			{
				rightKey = leftKey;
				leftKey = m_Primary.m_sFaction;
				right = left;
				left = m_Primary.m_fPosition;
				direction = -direction;
			}
		}
		else if (rightKey.IsEmpty() && !m_Primary.m_sForce.IsEmpty())
			title += "   /   " + m_Primary.m_sForce;

		snapshot.m_aDual.Insert(dual);
		snapshot.m_aTitles.Insert(title);
		snapshot.m_aLeftKeys.Insert(leftKey);
		snapshot.m_aRightKeys.Insert(rightKey);
		snapshot.m_aStates.Insert(m_Primary.StatusFor(viewer));
		snapshot.m_aBars.Insert(Vector(left, right, direction));
	}
}

//! Filter before grouping so an ineligible recipient cannot see hidden endpoints.
class GC_CaptureSnapshot
{
	ref array<bool> m_aDual = {};
	ref array<string> m_aTitles = {};
	ref array<string> m_aLeftKeys = {};
	ref array<string> m_aRightKeys = {};
	ref array<string> m_aStates = {};
	ref array<vector> m_aBars = {};

	//------------------------------------------------------------------------------------------------
	void GC_CaptureSnapshot(map<GC_RuleCondition, ref GC_CaptureProgress> rows, set<string> activeAreas, IEntity character, float now)
	{
		string viewer;
		SCR_ChimeraCharacter player = SCR_ChimeraCharacter.Cast(character);
		if (player)
			viewer = player.GetFactionKey();
		map<string, ref GC_CaptureCard> cards = new map<string, ref GC_CaptureCard>();
		foreach (GC_RuleCondition check, GC_CaptureProgress row : rows)
		{
			if (!activeAreas.Contains(check.m_sAreaName) || !row.CanSee(character, viewer))
				continue;
			GC_CaptureCard card;
			if (!cards.Find(check.m_sAreaName, card))
			{
				card = new GC_CaptureCard();
				cards.Set(check.m_sAreaName, card);
			}
			card.Include(row, now);
		}

		array<GC_CaptureCard> active = {};
		foreach (string area, GC_CaptureCard item : cards)
		{
			if (item.m_Primary.IsActive(now))
				active.Insert(item);
		}
		int start;
		if (active.Count() > GC_CaptureProgress.MAX_ROWS)
		{
			int page = Math.Floor(now / 5);
			start = (page * GC_CaptureProgress.MAX_ROWS) % active.Count();
		}
		for (int i; i < GC_CaptureProgress.MAX_ROWS && i < active.Count(); i++)
			active[(start + i) % active.Count()].Append(this, now, viewer);
	}

	//------------------------------------------------------------------------------------------------
	void Send(GC_LobbyPlayerController owner)
	{
		owner.GC_SendCaptureHud(m_aTitles, m_aLeftKeys, m_aRightKeys, m_aStates, m_aBars, m_aDual);
	}
}
