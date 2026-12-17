//! Coordinate the existing per-faction timers. Only their sampled results own control.
class GC_ControlObjective
{
	protected ref array<GC_RuleCondition> m_aChecks = {};
	protected bool m_bShared;
	protected bool m_bValid = true;
	protected string m_sMajority;
	protected string m_sFront;
	protected bool m_bMultiple;
	protected string m_sLeftEnd;

	//------------------------------------------------------------------------------------------------
	void Add(GC_RuleCondition check)
	{
		m_aChecks.Insert(check);
		Configure();
	}

	//------------------------------------------------------------------------------------------------
	bool Remove(GC_RuleCondition check)
	{
		m_aChecks.RemoveItemOrdered(check);
		if (m_aChecks.IsEmpty())
			return true;
		Configure();
		return false;
	}

	//------------------------------------------------------------------------------------------------
	protected void Configure()
	{
		GC_RuleCondition first = m_aChecks[0];
		bool enabled;
		bool opponents;
		bool compatible = true;
		map<string, float> durations = new map<string, float>();
		foreach (GC_RuleCondition check : m_aChecks)
		{
			string key = check.m_aAreaFactions[0];
			enabled = enabled || check.m_bTugOfWar;
			opponents = opponents || key != first.m_aAreaFactions[0];
			if (check.m_iAreaWho != first.m_iAreaWho || !GC_MissionAreaObservation.SameKeys(first.m_aIgnoredFactions, check.m_aIgnoredFactions)
				|| (durations.Contains(key) && durations.Get(key) != check.m_Capture.m_fSeconds))
				compatible = false;
			durations.Set(key, check.m_Capture.m_fSeconds);
		}
		m_bMultiple = durations.Count() > 2;
		m_bShared = enabled && opponents;
		m_bValid = !m_bShared || compatible;
		if (!m_bValid)
			PrintFormat("GC | Tug of War | %1 requires matching population filters and one duration per faction.", first.m_sAreaName, level: LogLevel.ERROR);
	}

	//------------------------------------------------------------------------------------------------
	bool IsValid()
	{
		return m_bValid;
	}

	//------------------------------------------------------------------------------------------------
	bool IsShared()
	{
		return m_bShared;
	}

	//------------------------------------------------------------------------------------------------
	void Prepare(map<GC_RuleCondition, ref GC_MissionAreaObservation> observations, map<GC_RuleCondition, ref GC_AreaCaptureState> captures)
	{
		if ((!m_bShared && !m_bMultiple) || !m_bValid)
			return;
		float strongest;
		m_sFront = "";
		m_sMajority = "";
		foreach (GC_RuleCondition check : m_aChecks)
		{
			GC_AreaCaptureState state = captures.Get(check);
			if (observations.Get(check).PassesCondition(check))
				m_sMajority = check.m_aAreaFactions[0];
			// Instant control also clears instantly, allowing takeover in the same sample.
			if (check.m_Capture.m_fSeconds <= 0)
				continue;
			float amount = state.GetProgress() / check.m_Capture.m_fSeconds;
			if (state.IsCaptured())
				amount = 1 - amount;
			if (amount > strongest)
			{
				strongest = amount;
				m_sFront = check.m_aAreaFactions[0];
			}
		}
		// For rotating challengers, retain the incumbent's end of the HUD until neutral.
		if (m_bMultiple && !m_sMajority.IsEmpty() && !m_sFront.IsEmpty()
			&& m_sMajority != m_sFront && m_sLeftEnd != m_sFront)
			m_sLeftEnd = m_sMajority;
	}

	//------------------------------------------------------------------------------------------------
	bool UsesLeftEnd(GC_RuleCondition check)
	{
		return m_sLeftEnd == check.m_aAreaFactions[0];
	}

	//------------------------------------------------------------------------------------------------
	bool IsContested()
	{
		return m_sMajority.IsEmpty();
	}

	//------------------------------------------------------------------------------------------------
	bool MustWait(GC_RuleCondition check)
	{
		return !m_sFront.IsEmpty() && check.m_aAreaFactions[0] != m_sFront;
	}
}
