#ifdef WORKBENCH
modded class GC_LobbyManager
{
	//------------------------------------------------------------------------------------------------
	string KitEdit(string action, string value)
	{
		SCR_InventoryMenuUI menu = SCR_InventoryMenuUI.GetInventoryMenu();
		if (!menu)
			return "no menu";
		return menu.KitEditorAction(action, value);
	}
}

modded class SCR_InventoryMenuUI
{
	//------------------------------------------------------------------------------------------------
	string KitEditorAction(string action, string value)
	{
		if (!m_GCCataloguePanel)
			return "no catalogue";
		return m_GCCataloguePanel.KitEditorAction(action, value);
	}
}

modded class GC_InventoryCataloguePanel
{
	//------------------------------------------------------------------------------------------------
	string KitEditorAction(string action, string value)
	{
		if (!m_Editor || !m_ListName)
			return "no editor";
		if (action == "Search")
			m_Search.SetText(value);
		if (action == "Page")
			OnPageChanged(m_Paging, value.ToInt());
		if (action == "Cancel" && m_QuantityDialog)
			m_QuantityDialog.Close();
		if (action == "Limit" && m_QuantityDialog)
			m_QuantityDialog.KitLimit(value);
		if (action == "Item")
		{
			foreach (int i, GC_ItemCatalogueEntry row : m_aPage)
			{
				if (row.m_sPrefab.Contains(value))
				{
					ProcessClick(m_aCells[i].FindAnyWidget("SelectItem"));
					break;
				}
			}
		}
		if (action.StartsWith("List"))
		{
			Widget button = m_Root.FindAnyWidget(action);
			if (button)
				ProcessClick(button);
		}
		return string.Format("editor=%1 current=%2 count=%3 rows=%4 dirty=%5 dialog=%6 status=%7", m_bEditingLists,
			m_Editor.m_sName, m_Editor.m_mItems.Count(), m_aPage.Count(), m_Editor.m_bDirty,
			m_QuantityDialog != null, TextWidget.Cast(m_Root.FindAnyWidget("Status")).GetText());
	}
}

modded class GC_GearQuantityDialog
{
	//------------------------------------------------------------------------------------------------
	void KitLimit(string value)
	{
		m_Editbox.SetValue(value);
		OnAmountChanged(value);
		OnConfirm();
	}
}
#endif
