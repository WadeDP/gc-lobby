[BaseContainerProps(description: "Shared action base; choose a concrete action instead.", visible: false, insertable: false), BaseContainerCustomStringTitleField("Action Base - Do not use")]
class GC_ActionBase
{
	// Retain serialized explicit zero-second deferrals in existing missions.
	[Attribute("0", UIWidgets.Hidden)]
	bool m_bScheduleAction;
	[Attribute("0", UIWidgets.EditBox, "Delay in seconds. Positive values always schedule this action. Zero runs in order immediately. Match actions expire at Match end.", "0 86400 0.1")]
	float m_fActionDelay;

	//------------------------------------------------------------------------------------------------
	GC_RuleAction BuildAction()
	{
		return null;
	}
}
