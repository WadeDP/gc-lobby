#ifdef WORKBENCH
modded class GC_LobbyManager
{
	//------------------------------------------------------------------------------------------------
	string KitEdit(string action, string value)
	{
		GC_LoadoutFilesMenu files = GC_LoadoutFilesMenu.Cast(GetGame().GetMenuManager().FindMenuByPreset(ChimeraMenuPreset.GC_LoadoutFilesMenu));
		if (files)
			return files.KitFilesAction(action, value);
		SCR_InventoryMenuUI menu = SCR_InventoryMenuUI.GetInventoryMenu();
		if (!menu)
			return "no menu";
		if (action == "Files")
		{
			menu.GC_ActionLoadoutFiles();
			return "files requested";
		}
		return menu.KitEditorAction(action, value);
	}
}

modded class GC_LoadoutFilesMenu
{
	//------------------------------------------------------------------------------------------------
	string KitFilesAction(string action, string value)
	{
		Widget root = GetRootWidget();
		if (action == "Inspect")
		{
			string label;
			Widget named = root.FindAnyWidget(value);
			if (named && named.FindAnyWidget("Text"))
				label = TextWidget.Cast(named.FindAnyWidget("Text")).GetText();
			return string.Format("label=%1 dirty=%2 discard=%3 preserve=%4", label, GearDirty(), m_DiscardDialog != null, PreserveSelectedKit());
		}
		if (action == "CancelDiscard" && m_DiscardDialog)
		{
			m_DiscardDialog.Close();
			return "canceled";
		}
		if (action == "Button")
		{
			Widget target = root.FindAnyWidget(value);
			if (!target)
				return "missing";
			SCR_ButtonBaseComponent button = SCR_ButtonBaseComponent.Cast(target.FindHandler(SCR_ButtonBaseComponent));
			if (button && target.IsEnabled() && target.IsVisible())
				button.m_OnClicked.Invoke(button);
			return "activated " + value;
		}
		if (action == "Back")
		{
			OnBack();
			return "back";
		}
		if (action == "Right")
		{
			foreach (int index, ResourceName prefab : m_aRowResources)
			{
				if (prefab.Contains(value))
					return m_RowContext.OnClick(m_aRows[index].GetRootWidget(), 0, 0, 1).ToString();
			}
			return "no row";
		}
		if (action == "Name")
			m_Name.SetText(value);
		if (action == "Bounds")
		{
			float x, y, w, h;
			Widget widget = root.FindAnyWidget(value);
			if (!widget)
				return "missing";
			widget.GetScreenPos(x, y);
			widget.GetScreenSize(w, h);
			return string.Format("%1 %2 %3 %4 visible=%5 enabled=%6", x, y, w, h, widget.IsVisible(), widget.IsEnabled());
		}
		if (action == "Files" || !m_GearPanel)
		{
			string actions;
			Widget child = root.FindAnyWidget("ActionRows").GetChildren();
			while (child && m_ActionLayer.IsVisible())
			{
				if (child.IsVisible())
					actions += " " + child.GetName();
				child = child.GetSibling();
			}
			return string.Format("character=%1 name=%2 faction=%3 team=%4 editor=%5 dirty=%6 status=%7", Label(m_sSelected),
				m_Name.GetText(), m_Faction.GetText(), m_Group.GetText(), m_GearPanel != null, GearDirty(), m_Status.GetText()) + actions;
		}
		if (action.StartsWith("All"))
			return m_AllGear.KitEditorAction(action.Substring(3, action.Length() - 3), value);
		return m_GearPanel.KitEditorAction(action, value);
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
		if (!m_Editor && action == "ListStart")
		{
			ProcessClick(m_Root.FindAnyWidget(action));
			return "editor requested";
		}
		if (!m_Editor || !m_ListName)
			return "no editor";
		if (action == "Pane")
		{
			float x, y, w, h, rail, top, rows, other;
			m_Root.GetScreenPos(x, y);
			m_Root.GetScreenSize(w, h);
			m_Root.FindAnyWidget("Categories").GetScreenPos(rail, top);
			m_Root.FindAnyWidget("Results").GetScreenPos(rows, other);
			string result = string.Format("%1 x=%2 y=%3 w=%4 h=%5 rail=%6 rows=%7 total=%8", m_ListName.GetText(), x, y, w, h, rail, rows, m_iTotal);
			foreach (int pos, GC_ItemCatalogueEntry entry : m_aPage)
			{
				if (entry.m_sPrefab.Contains(value))
					result += " " + FilePath.StripPath(entry.m_sPrefab) + "=" + TextWidget.Cast(m_aCells[pos].FindAnyWidget("IssueCount")).GetText();
			}
			return result;
		}
		if (action == "Category")
			SCR_ButtonBaseComponent.Cast(m_Root.FindAnyWidget("Category" + value).FindHandler(SCR_ButtonBaseComponent)).m_OnClicked.Invoke(SCR_ButtonBaseComponent.Cast(m_Root.FindAnyWidget("Category" + value).FindHandler(SCR_ButtonBaseComponent)));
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
					SCR_ButtonBaseComponent select = SCR_ButtonBaseComponent.Cast(m_aCells[i].FindAnyWidget("SelectItem").FindHandler(SCR_ButtonBaseComponent));
					select.m_OnClicked.Invoke(select);
					break;
				}
			}
		}
		if (action.StartsWith("List"))
		{
			Widget button = m_Root.FindAnyWidget(action);
			if (button)
				ProcessClick(button);
			if (action == "ListBack")
				return "back";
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
