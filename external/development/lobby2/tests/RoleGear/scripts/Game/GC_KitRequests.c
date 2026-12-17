#ifdef WORKBENCH
modded class GC_LobbyManager
{
	//------------------------------------------------------------------------------------------------
	string KitSettings(int toggle)
	{
		int id = GetGame().GetPlayerController().GetPlayerId();
		if (toggle > 0)
		{
			GC_LobbyParameterValue val = new GC_LobbyParameterValue();
			val.SetBool(toggle, false);
			array<ref GC_LobbyParameterValue> changed = {val};
			if (!TryApplyScenarioParameters(id, GetScenarioParameterRevision(), changed))
				return "apply failed";
		}
		string roles;
		foreach (GC_LobbyParameterDefinition def : GetScenarioParameterDefinitions())
			roles += " " + def.GetParameterKey();
		return string.Format("timer=%1 parameters=%2 page=%3", m_iGC_RoleGearSeconds, roles, GetBriefing(4).GetContent());
	}

	//------------------------------------------------------------------------------------------------
	string KitState(int action, string name)
	{
		GC_LobbyPlayerController pc = GC_LobbyPlayerController.Cast(GetGame().GetPlayerController());
		if (!pc || !pc.GetControlledEntity())
			return "not ready";
		SCR_InventoryMenuUI menu = SCR_InventoryMenuUI.GetInventoryMenu();
		string ui;
		if (menu)
			ui = menu.KitButton(action, name);
		if (action == 9)
			return ui;
		GC_RoleGearOffer offer = GC_ResolveRoleGear(pc, GC_LobbyPlayerController.GC_GearEntityId(pc.GetControlledEntity()));
		string items = "closed";
		if (offer)
		{
			items = "";
			foreach (ResourceName key, int limit : offer.m_mLimits)
				items += " " + FilePath.StripPath(key) + "=" + GC_GearRemaining(offer, key).ToString();
		}
		array<IEntity> carried = {};
		SCR_InventoryStorageManagerComponent manager = SCR_InventoryStorageManagerComponent.Cast(pc.GetControlledEntity().FindComponent(SCR_InventoryStorageManagerComponent));
		int take;
		if (manager)
		{
			manager.GetItems(carried);
			foreach (IEntity item : carried)
			{
				if (SCR_ResourceNameUtils.GetPrefabName(item).Contains(name))
					take++;
			}
		}
		return string.Format("seconds=%1 carried=%2 ui=%3 allowed=%4", GC_RoleGearSeconds(pc), take, ui, items);
	}

	//------------------------------------------------------------------------------------------------
	bool KitProbe(int type, string prefab)
	{
		GC_LobbyPlayerController pc = GC_LobbyPlayerController.Cast(GetGame().GetPlayerController());
		if (!pc || !pc.GetControlledEntity())
			return false;
		return pc.KitProbeRequest(type, prefab);
	}
}

modded class GC_LobbyPlayerController
{
	//------------------------------------------------------------------------------------------------
	bool KitProbeRequest(int type, ResourceName item)
	{
		GC_LobbyManager lobby = GC_LobbyManager.GetManager();
		GC_Slot claim = lobby.GetSlotByPlayerId(GetPlayerId());
		if (!claim || !Replication.IsServer())
			return false;
		int index = claim.GetID();
		int rev = lobby.GetScenarioParameterRevision();
		RplId body = GC_GearEntityId(GetControlledEntity());
		if (type == 5)
		{
			GC_RpcAskGearItem(item, body, RplId.Invalid(), -1, true, false, RplId.Invalid(), 0);
			return true;
		}
		if (type == 1)
			index++;
		if (type == 2)
			rev--;
		if (type == 3)
			body = RplId.Invalid();
		GC_RpcAskRoleItem(m_iGC_RoleGearRequest, body, index, rev, item, RplId.Invalid(), -1, type != 4);
		return true;
	}
}

modded class SCR_InventoryMenuUI
{
	//------------------------------------------------------------------------------------------------
	string KitButton(int action, string name)
	{
		if (action == 1 && m_GCRoleGearButton)
			GC_OnRoleGearClicked(m_GCRoleGearButton);
		string status = string.Format("button=%1", m_GCRoleGearButton != null);
		if (action == 9)
			status += string.Format(" F6=%1 timed=%2 open=%3 ", m_GCFilesButton != null, m_iGCRoleGearTime, m_GCCataloguePanel != null);
		if (m_GCCataloguePanel)
			status += m_GCCataloguePanel.KitEntry(action, name);
		return status;
	}
}

modded class GC_InventoryCataloguePanel
{
	//------------------------------------------------------------------------------------------------
	string KitEntry(int action, string name)
	{
		if (action == 9)
		{
			string rows;
			foreach (int i, GC_ItemCatalogueEntry entry : m_aPage)
			{
				TextWidget count = TextWidget.Cast(m_aCells[i].FindAnyWidget("IssueCount"));
				if (count && count.IsVisibleInHierarchy())
					rows += FilePath.StripPath(entry.m_sPrefab) + "=" + count.GetText() + " ";
			}
			return State() + " " + rows;
		}
		if (action == 2)
		{
			foreach (int index, GC_ItemCatalogueEntry entry : m_aPage)
			{
				if (entry.m_sPrefab.Contains(name))
				{
					ProcessClick(m_aCells[index].FindAnyWidget("SelectItem"));
					break;
				}
			}
		}
		if (action == 3)
			m_Search.SetText(name);
		if (action == 4)
			ProcessClick(m_Root.FindAnyWidget("Category" + name));
		return string.Format(" total=%1 visible=%2 status=%3", m_iTotal, m_aPage.Count(), TextWidget.Cast(m_Root.FindAnyWidget("Status")).GetText());
	}
}
#endif
