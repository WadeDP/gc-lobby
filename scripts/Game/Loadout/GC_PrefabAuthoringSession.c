#ifdef WORKBENCH
//! Only an explicit offline Workbench gear session may author the controlled character.
class GC_PrefabAuthoringSession
{
	protected static IEntity s_Owner;
	protected static ResourceName s_sEditingPrefab;

	//------------------------------------------------------------------------------------------------
	static bool IsAvailable(IEntity owner)
	{
		if (!IsEditingSelf(owner))
			return false;
		GC_LobbyPlayerController controller = GC_LobbyPlayerController.Cast(GetGame().GetPlayerController());
		return !controller.GC_IsGearPending();
	}

	//! Native inventory checks also run while an authorized edit is pending.
	static bool IsEditingSelf(IEntity owner)
	{
		GC_LobbyPlayerController controller = GC_LobbyPlayerController.Cast(GetGame().GetPlayerController());
		if (!owner || !controller || controller.GetControlledEntity() != owner || RplSession.Mode() != RplMode.None
			|| !GC_LobbyGameMode.GetGameMode() || GC_RoleGearView.Active(owner))
			return false;
		if (!GC_GearSession.IsWorkbench(owner) && !GC_GearSession.IsAdmin(owner))
			return false;
		return controller.GC_GetGearView() == 0 && !GC_GearSession.s_bCrate && !GC_GearSession.s_bAllPlayers
			&& Workbench.GetModule(WorldEditor) && owner.FindComponent(SCR_InventoryStorageManagerComponent);
	}

	//------------------------------------------------------------------------------------------------
	static ResourceName GetEditingPrefab()
	{
		PlayerController controller = GetGame().GetPlayerController();
		// Open() reads the selected prefab while switching from admin gear to the local browser.
		if (!controller || !controller.GetControlledEntity())
			return string.Empty;
		IEntity owner = controller.GetControlledEntity();
		if (s_Owner != owner)
		{
			s_Owner = owner;
			s_sEditingPrefab = SCR_ResourceNameUtils.GetPrefabName(owner);
		}
		return s_sEditingPrefab;
	}

	//------------------------------------------------------------------------------------------------
	static void SetEditingPrefab(ResourceName prefab)
	{
		PlayerController controller = GetGame().GetPlayerController();
		if (!controller || !IsAvailable(controller.GetControlledEntity()))
			return;
		s_Owner = controller.GetControlledEntity();
		s_sEditingPrefab = prefab;
	}

	//------------------------------------------------------------------------------------------------
	static bool LoadPrefab(ResourceName prefab)
	{
		PlayerController controller = GetGame().GetPlayerController();
		if (!controller || !IsAvailable(controller.GetControlledEntity()) || RplSession.Mode() != RplMode.None)
			return false;
		if (!GC_WorkbenchItemBrowser.IsActive(controller.GetControlledEntity()) && !GC_WorkbenchItemBrowser.Open(false))
			return false;
		if (!GC_WorkbenchItemBrowser.LoadPrefab(prefab))
			return false;
		SetEditingPrefab(prefab);
		return true;
	}
}
#endif
