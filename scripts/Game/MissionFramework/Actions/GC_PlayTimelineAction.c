[BaseContainerProps(), BaseContainerCustomStringTitleField("Play Timeline Action")]
class GC_PlayTimelineAction : GC_ActionBase
{
	[Attribute("", UIWidgets.EditBox, "Exact name of an anchor with RplComponent and a mission timeline component. Starts or restarts during Match.")]
	string m_sTimeline;

	//------------------------------------------------------------------------------------------------
	override GC_RuleAction BuildAction()
	{
		GC_PlayTimelineScript script = new GC_PlayTimelineScript();
		script.m_sTimeline = m_sTimeline;
		GC_RuleAction action = new GC_RuleAction();
		action.m_eDo = GC_ERuleAction.CUSTOM_SCRIPT;
		action.m_Script = script;
		return action;
	}
}

class GC_PlayTimelineScript : GC_MissionScript
{
	string m_sTimeline;

	//------------------------------------------------------------------------------------------------
	override bool IsValid()
	{
		return !m_sTimeline.IsEmpty();
	}

	//------------------------------------------------------------------------------------------------
	override bool Run(GC_LobbyManager manager)
	{
		if (!IsValid() || !manager || !manager.AreMissionInteractionsActive())
			return false;

		IEntity anchor = GetGame().GetWorld().FindEntityByName(m_sTimeline);
		if (!anchor || anchor.GetName() != m_sTimeline)
			return false;

		GC_MissionTimelineComponent timeline = GC_MissionTimelineComponent.Cast(anchor.FindComponent(GC_MissionTimelineComponent));
		return timeline && timeline.StartTimeline(manager);
	}
}
