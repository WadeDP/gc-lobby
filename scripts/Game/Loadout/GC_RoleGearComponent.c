[BaseContainerProps()]
class GC_RoleGearItem
{
	[Attribute("", UIWidgets.ResourceNamePicker, "Portable item", "et")]
	ResourceName m_sPrefab;

	[Attribute("1", UIWidgets.EditBox, "Per player, including starting items. Returns preserve the original item.", "1 100 1")]
	int m_iLimit;
}

//! Inline on the character. Never requires an external config or an example inventory.
[BaseContainerProps()]
class GC_RoleGearList
{
	[Attribute("", UIWidgets.Object, "Additional gear available during setup")]
	ref array<ref GC_RoleGearItem> m_aItems;

	//------------------------------------------------------------------------------------------------
	void AddTo(GC_RoleGearOffer offer)
	{
		if (!m_aItems)
			return;
		foreach (GC_RoleGearItem item : m_aItems)
		{
			if (!item || item.m_sPrefab.IsEmpty() || !item.m_sPrefab.GetPath().EndsWith(".et") || item.m_iLimit < 1 || item.m_iLimit > 100)
				continue;
			int limit;
			if (!offer.m_mLimits.Find(item.m_sPrefab, limit) || item.m_iLimit < limit)
				offer.m_mLimits.Set(item.m_sPrefab, item.m_iLimit);
		}
	}
}

[BaseContainerProps()]
class GC_RoleGearOption : GC_RoleGearList
{
	[Attribute("", UIWidgets.EditBox, "Optional parameter key for this group of items")]
	string m_sParameterKey;

	[Attribute("1", UIWidgets.EditBox, "1 or 0 for a checkbox, or the desired option key or normalized value")]
	string m_sRequiredValue;

	[Attribute("0", UIWidgets.CheckBox, "Read a faction parameter instead of a mission admin parameter")]
	bool m_bFactionParameter;
}

[ComponentEditorProps(category: "GC Lobby", description: "Personal setup inventory and optional role choices")]
class GC_RoleGearComponentClass : ScriptComponentClass
{
}

//! Configuration only. The server reads the actual character occupying the claimed slot.
class GC_RoleGearComponent : ScriptComponent
{
	[Attribute("", UIWidgets.Object, "Items available to this role. Edit here or in Workbench Gear → Role gear.")]
	protected ref GC_RoleGearList m_Whitelist;

	[Attribute("0", UIWidgets.EditBox, "Maximum magazines per compatible magazine well, including loaded weapons. Zero disables the shared limit.", "0 100 1")]
	protected int m_iMagazineWellLimit;

	[Attribute("", UIWidgets.EditBox, "Optional key to enable the entire role. Blank means enabled.")]
	protected string m_sParameterKey;

	[Attribute("1", UIWidgets.EditBox, "1 or 0 for a checkbox, or the desired option key or normalized value")]
	protected string m_sRequiredValue;

	[Attribute("0", UIWidgets.CheckBox, "Read the player's own faction parameter instead of a mission admin parameter")]
	protected bool m_bFactionParameter;

	[Attribute("", UIWidgets.Object, "Optional extra groups gated separately. Duplicate items use the lowest applicable limit.")]
	protected ref array<ref GC_RoleGearOption> m_aOptions;

	//------------------------------------------------------------------------------------------------
	protected bool Matches(GC_LobbyManager lobby, FactionKey faction, string key, bool byFaction, string expected)
	{
		if (key.IsEmpty())
			return true;
		GC_LobbyParameterValue value;
		if (byFaction)
			value = lobby.GC_ReadParameter(faction, key);
		else
			value = lobby.GC_ReadAdminParameter(key);
		if (!value)
			return false;
		if (value.GetType() == GC_ELobbyParameterType.BOOL)
			return (value.GetBoolValue() && expected == "1") || (!value.GetBoolValue() && expected == "0");
		return value.GetNormalizedValue() == expected;
	}

	//------------------------------------------------------------------------------------------------
	void Resolve(GC_LobbyManager lobby, FactionKey faction, GC_RoleGearOffer offer)
	{
		if (!Matches(lobby, faction, m_sParameterKey, m_bFactionParameter, m_sRequiredValue))
			return;
		offer.m_iMagazineWellLimit = m_iMagazineWellLimit;
		if (m_Whitelist)
			m_Whitelist.AddTo(offer);
		if (!m_aOptions)
			return;
		foreach (GC_RoleGearOption option : m_aOptions)
		{
			if (option && Matches(lobby, faction, option.m_sParameterKey, option.m_bFactionParameter, option.m_sRequiredValue))
				option.AddTo(offer);
		}
	}
}
