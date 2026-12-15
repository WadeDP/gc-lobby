[BaseContainerProps(), BaseContainerCustomStringTitleField("Parameter Condition")]
class GC_ParameterCondition : GC_ConditionBase
{
	[Attribute("", UIWidgets.Auto, "Owner faction of the parameter")]
	FactionKey m_sFaction;

	[Attribute("", UIWidgets.EditBox, "Stable parameter key on this faction")]
	string m_sKey;

	[Attribute("", UIWidgets.EditBox, "Exact text, selection key or lowercase true/false. For numbers use Numeric Value instead.")]
	string m_sValue;

	[Attribute("0", UIWidgets.EditBox, "Comparison target for integer and float inputs")]
	float m_fNumericValue;

	[Attribute("0", UIWidgets.ComboBox, "Ordered comparisons require a numeric parameter", enums: {ParamEnum("Equals", "0"), ParamEnum("Not equal", "1"), ParamEnum("At least", "2"), ParamEnum("At most", "3")})]
	int m_iComparison;

	//------------------------------------------------------------------------------------------------
	override GC_RuleCondition BuildCheck(int depth = 0)
	{
		GC_RuleCondition check = new GC_RuleCondition();
		check.m_iCheck = GC_RuleCondition.PARAMETER;
		check.m_Parameter = this;
		if (!check.IsValid(depth))
			return null;
		return check;
	}

	//------------------------------------------------------------------------------------------------
	bool TryEvaluate(out bool answer)
	{
		GC_LobbyManager manager = GC_LobbyManager.GetManager();
		if (!manager)
			return false;

		GC_LobbyParameterValue value = manager.GC_ReadParameter(m_sFaction, m_sKey);
		if (!value)
			return false;

		if (value.GetType() == GC_ELobbyParameterType.INTEGER || value.GetType() == GC_ELobbyParameterType.FLOAT)
		{
			float actual = value.GetFloatValue();
			if (value.GetType() == GC_ELobbyParameterType.INTEGER)
				actual = value.GetIntValue();
			answer = Math.AbsFloat(actual - m_fNumericValue) < 0.0001;
			if (m_iComparison == 2)
				answer = answer || actual > m_fNumericValue;
			if (m_iComparison == 3)
				answer = answer || actual < m_fNumericValue;
		}
		else
		{
			if (m_iComparison > 1)
				return false;
			if (value.GetType() == GC_ELobbyParameterType.BOOL)
			{
				if (m_sValue != "true" && m_sValue != "false")
					return false;
				answer = value.GetBoolValue() == (m_sValue == "true");
			}
			else
				answer = value.GetNormalizedValue() == m_sValue;
		}
		if (m_iComparison == 1)
			answer = !answer;
		return true;
	}
}
