[BaseContainerProps(), BaseContainerCustomStringTitleField("JIP Action")]
class GC_JipAction : GC_ActionBase
{
	[Attribute("0", UIWidgets.ComboBox, "Change JIP teleport policy for current and future offers. Preserves used slots, deadlines, faction restrictions and the mission cutoff.", enums: {ParamEnum("Manual", "0"), ParamEnum("Automatic", "1"), ParamEnum("Off", "2")})]
	GC_EJipMode m_eJipMode;

	//------------------------------------------------------------------------------------------------
	override GC_RuleAction BuildAction()
	{
		GC_RuleAction action = new GC_RuleAction();
		action.m_eDo = GC_ERuleAction.JIP;
		action.m_iOperation = m_eJipMode;
		return action;
	}
}
