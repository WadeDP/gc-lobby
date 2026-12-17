#ifdef WORKBENCH
//! Use the same editable character as Save / Load. Only the inline whitelist is replaced.
class GC_RoleGearEditor : GC_LoadoutPrefab
{
	ref map<ResourceName, int> m_mItems = new map<ResourceName, int>();
	string m_sName;
	bool m_bDirty;
	protected ResourceName m_sDraftOwner;

	//------------------------------------------------------------------------------------------------
	static bool Available()
	{
		PlayerController pc = GetGame().GetPlayerController();
		if (!pc || RplSession.Mode() != RplMode.None || !GC_PrefabAuthoringSession.IsAvailable(pc.GetControlledEntity()))
			return false;
		return GC_GearSession.IsWorkbench(pc.GetControlledEntity()) || GC_GearSession.IsAdmin(pc.GetControlledEntity());
	}

	//------------------------------------------------------------------------------------------------
	bool SetLimit(ResourceName prefab, int limit)
	{
		if (limit < 0 || limit > 100 || prefab.IsEmpty() || !Available())
			return false;
		if (limit == 0)
			m_mItems.Remove(prefab);
		else
			m_mItems.Set(prefab, limit);
		m_bDirty = true;
		return true;
	}

	//------------------------------------------------------------------------------------------------
	string ReadCurrent()
	{
		ResourceName current = GC_PrefabAuthoringSession.GetEditingPrefab();
		if (!Available() || current.IsEmpty() || !Open(current))
			return "#GC-RoleGear_Writable";
		GC_LoadoutMetadata metadata = GC_LoadoutMetadata.Read(current);
		if (!metadata)
			return "#GC-RoleGear_Writable";
		array<ref ContainerIdPathEntry> path = {};
		BaseContainer component = GC_LoadoutMetadata.FindComponent(m_Source, GC_RoleGearComponent, path);
		BaseContainer list;
		if (component)
			list = component.GetObject("m_Whitelist");
		BaseContainerList items;
		if (list)
			items = list.GetObjectArray("m_aItems");
		map<ResourceName, int> draft = new map<ResourceName, int>();
		for (int i; items && i < items.Count(); i++)
		{
			ResourceName prefab;
			int limit = 1;
			BaseContainer item = items.Get(i);
			if (!item || !item.Get("m_sPrefab", prefab) || prefab.IsEmpty() || draft.Contains(prefab))
				return "#GC-RoleGear_Invalid";
			item.Get("m_iLimit", limit);
			if (limit < 1 || limit > 100)
				return "#GC-RoleGear_Invalid";
			draft.Set(prefab, limit);
		}
		m_mItems = draft;
		m_sDraftOwner = current;
		m_sName = metadata.m_sFaction + " " + WidgetManager.Translate(metadata.m_sName);
		m_bDirty = false;
		return string.Empty;
	}

	//------------------------------------------------------------------------------------------------
	protected bool WriteItems()
	{
		array<ref ContainerIdPathEntry> path = {};
		BaseContainer component = GC_LoadoutMetadata.FindComponent(m_Source, GC_RoleGearComponent, path);
		if (!component)
		{
			if (!m_API.CreateComponent(m_Source, "GC_RoleGearComponent"))
				return false;
			component = GC_LoadoutMetadata.FindComponent(m_Source, GC_RoleGearComponent, path);
		}
		if (!component)
			return false;
		// An empty local object masks an inherited list. Clearing the variable would
		// silently bring the parent's entries back after the final item was removed.
		if (!m_API.CreateObjectVariableMember(m_Source, path, "m_Whitelist", "GC_RoleGearList"))
			return false;
		path.Insert(new ContainerIdPathEntry("m_Whitelist"));
		int i;
		foreach (ResourceName prefab, int limit : m_mItems)
		{
			if (!m_API.CreateObjectArrayVariableMember(m_Source, path, "m_aItems", "GC_RoleGearItem", i))
				return false;
			path.Insert(new ContainerIdPathEntry("m_aItems", i));
			bool saved = m_API.SetVariableValue(m_Source, path, "m_sPrefab", prefab)
				&& m_API.SetVariableValue(m_Source, path, "m_iLimit", limit.ToString());
			path.Remove(path.Count() - 1);
			if (!saved)
				return false;
			i++;
		}
		return true;
	}

	//------------------------------------------------------------------------------------------------
	string SaveCurrent()
	{
		if (!Available() || !m_Source || m_sDraftOwner.IsEmpty() || m_sDraftOwner != m_sResource
			|| m_sDraftOwner != GC_PrefabAuthoringSession.GetEditingPrefab() || !IsWritable(m_sResource))
			return "#GC-RoleGear_Writable";
		foreach (ResourceName prefab, int limit : m_mItems)
		{
			GC_ItemCatalogueEntry entry = GC_ItemCatalogue.ReadResource(prefab);
			if (!entry || !entry.m_bPortable || limit < 1 || limit > 100)
				return "#GC-RoleGear_Invalid";
		}
		if (!m_API.BeginEntityAction("Save role gear"))
			return "#GC-RoleGear_WriteFailed";
		bool success = WriteItems();
		m_API.EndEntityAction();
		if (!success || !m_API.SaveEntityTemplate(m_Source))
			return "#GC-RoleGear_WriteFailed";
		m_bDirty = false;
		return string.Empty;
	}
}
#endif
