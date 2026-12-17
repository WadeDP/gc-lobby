#ifdef WORKBENCH
//! One draft per selected character. Read-only parents can seed a new child.
class GC_RoleGearEditor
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
		return !GC_RoleGearView.Active(pc.GetControlledEntity());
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
	string Read(ResourceName current)
	{
		if (!Available() || current.IsEmpty())
			return "#GC-RoleGear_Writable";
		// The Play resource can still describe the parent immediately after registering
		// a child. Read the saved container, just like the dependency scanner.
		Resource resource = BaseContainerTools.LoadContainer(current);
		if (!resource || !resource.IsValid())
			return "#GC-RoleGear_Writable";
		GC_LoadoutMetadata metadata = GC_LoadoutMetadata.Read(current);
		if (!metadata)
			return "#GC-RoleGear_Writable";
		array<ref ContainerIdPathEntry> path = {};
		BaseContainer source = resource.GetResource().ToBaseContainer();
		if (!source)
			return "#GC-RoleGear_Writable";
		BaseContainer component = GC_LoadoutMetadata.FindComponent(source, GC_RoleGearComponent, path);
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
		BindSaved(current, metadata);
		return string.Empty;
	}

	//------------------------------------------------------------------------------------------------
	void BindSaved(ResourceName current, GC_LoadoutMetadata metadata)
	{
		m_sDraftOwner = current;
		m_sName = metadata.m_sFaction + " " + WidgetManager.Translate(metadata.m_sName);
		m_bDirty = false;
	}

	//------------------------------------------------------------------------------------------------
	bool Matches(ResourceName prefab)
	{
		return !m_sDraftOwner.IsEmpty() && m_sDraftOwner == prefab;
	}

	//------------------------------------------------------------------------------------------------
	bool Valid()
	{
		if (!Available() || m_sDraftOwner.IsEmpty())
			return false;
		foreach (ResourceName prefab, int limit : m_mItems)
		{
			GC_ItemCatalogueEntry entry = GC_ItemCatalogue.ReadResource(prefab);
			if (!entry || !entry.m_bPortable || limit < 1 || limit > 100)
				return false;
		}
		return true;
	}
}
#endif
