enum GC_EAreaControlMode
{
	STANDARD,
	TUG_OF_WAR
}

//! One immutable selection shared by the competing checks built from a single condition.
class GC_ControlTeams
{
	ref array<string> m_aParticipants = {};
	ref array<string> m_aDefenders;
	ref array<string> m_aViewers = {};

	//------------------------------------------------------------------------------------------------
	bool Matches(GC_ControlTeams other)
	{
		return other && GC_MissionAreaObservation.SameKeys(m_aParticipants, other.m_aParticipants)
			&& GC_MissionAreaObservation.SameKeys(m_aDefenders, other.m_aDefenders);
	}
}

[BaseContainerProps(), BaseContainerCustomStringTitleField("Area Control Condition")]
class GC_AreaControlCondition : GC_ConditionBase
{
	[Attribute("", UIWidgets.Auto, "Radius Area or closed polygon to control.")]
	GC_AreaName m_sArea;

	[Attribute("", UIWidgets.Auto, "Leave empty to let every faction except those in Contest Only Factions capture. Each faction must outnumber all other participants combined. The condition passes when any eligible faction controls the area.")]
	ref array<FactionKey> m_aCaptureFactions;

	[Attribute("", UIWidgets.Auto, "Leave empty for no defenders. Listed factions count together and can stall or reverse capture but cannot capture. Do not also list them in Capture Factions.")]
	ref array<FactionKey> m_aContestOnlyFactions;

	[Attribute("0", UIWidgets.ComboBox, "Standard allows a takeover while the previous side loses progress. Tug of War requires clearing that progress first. Ties and empty areas freeze progress.", enums: {ParamEnum("Standard", "0"), ParamEnum("Tug of War", "1")})]
	GC_EAreaControlMode m_eCaptureMode;

	[Attribute("30", UIWidgets.EditBox, "Seconds to capture. Neutralization removes progress five times as fast. Zero means instant capture.", "0 86400")]
	float m_fCaptureSeconds;

	[Attribute("0", UIWidgets.CheckBox, "Keep control with the first faction to complete capture.")]
	bool m_bLockAfterCapture;

	[Attribute("0", UIWidgets.CheckBox, "Count living AI alongside living players. Spectators and vacant playable slots never count.", category: "Advanced")]
	bool m_bIncludeAI;

	[Attribute("1", UIWidgets.ComboBox, "Participating factions can see progress anywhere, including defenders. Messages use their own recipients.", enums: {ParamEnum("No one", "0"), ParamEnum("Inside capture area", "1"), ParamEnum("Participating factions", "3"), ParamEnum("Selected factions", "4"), ParamEnum("Everyone", "2")}, category: "Advanced")]
	GC_ECaptureAudience m_bShowProgress;

	[Attribute("", UIWidgets.Auto, "Only used for Selected factions. Include every faction that should see the bar, including any observers.", category: "Advanced")]
	ref array<FactionKey> m_aProgressFactions;

	[Attribute("", UIWidgets.Object, "Optional capture and loss messages. Leave empty for no text notifications.", category: "Advanced")]
	ref GC_CaptureMessages m_Messages;

	// Existing saved conditions and scripted per-side missions use an open opponent list.
	[Attribute("", UIWidgets.Hidden)]
	FactionKey m_sFaction;
	[Attribute("0", UIWidgets.Hidden)]
	bool m_bTugOfWar;
	[Attribute("0", UIWidgets.Hidden)]
	int m_iWho;
	[Attribute("", UIWidgets.Hidden)]
	ref array<FactionKey> m_aIgnoredFactions;

	//------------------------------------------------------------------------------------------------
	//! Workbench fills the area and its settings before calling this constructor.
	//! Only a new, unconfigured scripted condition needs the editor defaults.
	void GC_AreaControlCondition()
	{
		if (!m_sArea.IsEmpty())
			return;
		m_bShowProgress = GC_ECaptureAudience.PARTICIPANTS;
		m_fCaptureSeconds = 30;
	}

	//------------------------------------------------------------------------------------------------
	override GC_RuleCondition BuildCheck(int depth = 0)
	{
		array<string> capturers = GC_FactionKeys.ToStrings(m_aCaptureFactions);
		if (capturers.IsEmpty() && !m_sFaction.IsEmpty())
			return BuildSide(m_sFaction, null, depth);

		if (m_eCaptureMode < GC_EAreaControlMode.STANDARD || m_eCaptureMode > GC_EAreaControlMode.TUG_OF_WAR
			|| m_bShowProgress < GC_ECaptureAudience.NONE || m_bShowProgress > GC_ECaptureAudience.SELECTED)
			return null;

		GC_ControlTeams teams = new GC_ControlTeams();
		teams.m_aDefenders = GC_FactionKeys.ToStrings(m_aContestOnlyFactions);
		if (capturers.IsEmpty())
		{
			FactionManager manager = GetGame().GetFactionManager();
			if (!manager)
				return null;

			array<Faction> registered = {};
			manager.GetFactionsList(registered);
			foreach (Faction faction : registered)
			{
				if (!faction)
					continue;

				string factionKey = faction.GetFactionKey();
				if (!factionKey.IsEmpty() && !teams.m_aDefenders.Contains(factionKey))
					capturers.Insert(factionKey);
			}
		}

		if (capturers.IsEmpty() || !AppendKeys(teams.m_aParticipants, capturers)
			|| !AppendKeys(teams.m_aParticipants, teams.m_aDefenders))
			return null;
		if (m_bShowProgress == GC_ECaptureAudience.SELECTED
			&& (!AppendKeys(teams.m_aViewers, GC_FactionKeys.ToStrings(m_aProgressFactions)) || teams.m_aViewers.IsEmpty()))
			return null;

		int who;
		if (m_bIncludeAI)
			who = 2;
		if (capturers.Count() == 1)
			return BuildSide(capturers[0], teams, depth, who);

		GC_RuleCondition group = new GC_RuleCondition();
		group.m_eGroupNeeds = GC_ERuleCheck.ANY;
		group.m_aChecks = {};
		foreach (string key : capturers)
		{
			GC_RuleCondition side = BuildSide(key, teams, depth + 1, who);
			if (!side)
				return null;
			group.m_aChecks.Insert(side);
		}
		return group;
	}

	//------------------------------------------------------------------------------------------------
	protected bool AppendKeys(array<string> result, array<string> keys)
	{
		if (result.Count() + keys.Count() > 256)
			return false;
		foreach (string key : keys)
		{
			if (key.IsEmpty() || result.Contains(key))
				return false;
			result.Insert(key);
		}
		return true;
	}

	//------------------------------------------------------------------------------------------------
	protected GC_RuleCondition BuildSide(string key, GC_ControlTeams teams, int depth, int who = 0)
	{
		GC_RuleCondition check = new GC_RuleCondition();
		check.m_iCheck = 10;
		check.m_sAreaName = m_sArea;
		check.m_ControlTeams = teams;
		check.m_bTugOfWar = m_eCaptureMode == GC_EAreaControlMode.TUG_OF_WAR;
		if (!teams)
		{
			who = m_iWho;
			check.m_bTugOfWar = m_bTugOfWar;
			check.m_aIgnoredFactions = GC_FactionKeys.ToStrings(m_aIgnoredFactions);
		}
		array<string> factions = {key};
		if (!GC_AreaPopulation.BuildSelection(check, who, factions))
			return null;
		check.m_bLocalFactionShare = true;
		check.m_bAreaMajority = true;
		check.m_fAreaProportion = 0.5;
		check.m_Capture = new GC_AreaCaptureOptions();
		check.m_Capture.m_bShowProgress = m_bShowProgress;
		if (!teams && m_bShowProgress == GC_ECaptureAudience.PARTICIPANTS)
			check.m_Capture.m_bShowProgress = GC_ECaptureAudience.INSIDE;
		check.m_Capture.m_fSeconds = m_fCaptureSeconds;
		check.m_Capture.m_iCheckInterval = 1;
		check.m_Capture.m_bSkipDiscovery = true;
		check.m_Capture.m_bStopAfterFirstChange = m_bLockAfterCapture;
		if (m_Messages)
			check.m_Capture.m_Messages = m_Messages.Copy();
		if (!check.IsValid(depth))
			return null;
		return check;
	}
}
