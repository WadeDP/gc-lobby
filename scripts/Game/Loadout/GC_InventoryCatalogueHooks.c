//! Native Init hardcodes the local controller, even when its menu and storage belong to
//! another character. Every stock grid uses this initializer before creating its slots.
modded class SCR_InventoryStorageBaseUI
{
	override void Init()
	{
		super.Init();
		if (!m_MenuHandler || !m_MenuHandler.GC_IsViewingPlayerGear())
			return;
		m_InventoryManager = m_MenuHandler.GetInventoryStorageManager();
		m_Player = ChimeraCharacter.Cast(m_InventoryManager.GetOwner());
		m_InventoryStorage = SCR_CharacterInventoryStorageComponent.Cast(m_Player.FindComponent(SCR_CharacterInventoryStorageComponent));
	}
}

//! Read the same configuration used to build occupied AND empty native equipment slots.
modded class SCR_InventoryStoragesListUI
{
	// Stock HandlerAttached sets LayoutSlot sizing immediately. InventoryMain
	// supplies a grid instead, so the parent must be ready before super runs.
	override void HandlerAttached(Widget w)
	{
		if (m_MenuHandler && w && GridLayoutWidget.Cast(w.GetParent()))
			m_MenuHandler.GC_PrepareGearListParent(w);
		super.HandlerAttached(w);
	}

	string GC_GetCatalogueArea(SCR_InventorySlotUI slot)
	{
		if (!slot || slot.GetStorageUI() != this || !m_pInventoryUIConfig)
			return string.Empty;
		array<SCR_LoadoutArea> areas = {};
		m_pInventoryUIConfig.GetValidLoaddoutAreas(areas);
		int row = GridSlot.GetRow(slot.GetWidget());
		if (row < 0 || row >= areas.Count() || !areas[row].m_LoadoutArea)
			return string.Empty;
		return areas[row].m_LoadoutArea.Type().ToString();
	}
}

modded class SCR_InventorySlotWeaponSlotsUI
{
	string GC_GetCatalogueWeaponType()
	{
		return m_sWeaponSlotType;
	}
}

//! Native preset and all right-hand inventory behavior remain owned by the game.
modded class SCR_InventoryMenuUI
{
	protected ref GC_InventoryCataloguePanel m_GCCataloguePanel;
	protected float m_fGCPreviewRefresh;
	protected bool m_bGCRefreshWeaponSlots;
	protected GC_ItemCatalogueEntry m_GCGestureItem;
	protected IEntity m_GCRoleDrag;
	protected SCR_InventorySlotUI m_GCExistingGestureSlot;
	protected bool m_bGCShortcutBound;
	protected bool m_bGCDragged;
	protected bool m_bGCCatalogueInspecting;
	protected SCR_InputButtonComponent m_GCFilesButton;
	protected SCR_InputButtonComponent m_GCDeleteButton;
	protected BaseInventoryStorageComponent m_GCShownGearCrate;
	protected SCR_InventoryOpenedStorageUI m_GCOwnedGearCrateUI;
	protected bool m_bGCOpenedGearCrate;
	protected float m_fGCCrateResolveTime;
	protected ChimeraCharacter m_GCGearCharacter;
	protected bool m_bGCGearBound;
	protected bool m_bGCGearRebuild;
	protected Widget m_GCGearListParent;

	// Keep the original grid and its gamepad navigation. Reuse one layout
	// inside it across the stock rebuilds that follow equipment changes.
	void GC_PrepareGearListParent(Widget list)
	{
		GC_LobbyManager lobby = GC_LobbyManager.GetManager();
		GC_LobbyPlayerController pc = GC_LobbyPlayerController.Cast(GetGame().GetPlayerController());
		if (!lobby || !pc || !m_Player || pc.GetControlledEntity() != m_Player || lobby.GC_RoleGearSeconds(pc) <= 0)
			return;
		Widget grid = list.GetParent();
		if (grid.GetName() != "StoragesListSlot")
			return;
		if (!m_GCGearListParent || m_GCGearListParent.GetParent() != grid)
			m_GCGearListParent = GetGame().GetWorkspace().CreateWidget(WidgetType.VerticalLayoutWidgetTypeID, grid.GetFlags(), Color.White, 0, grid);
		if (m_GCGearListParent)
			m_GCGearListParent.AddChild(list);
	}

	//------------------------------------------------------------------------------------------------
	bool GC_IsViewingPlayerGear()
	{
		return m_bGCGearBound && m_GCGearCharacter && m_InventoryManager && GC_GearSession.IsAdmin(m_Player);
	}

	//------------------------------------------------------------------------------------------------
	//! The stock menu always initializes from the local controller. Rebind only its equipment
	//! widgets and inventory listeners. Possession, health, vicinity and menu lifetime stay local.
	bool GC_ShowGearCharacter(ChimeraCharacter body)
	{
		if (!body || !GC_GearSession.IsAdmin(m_Player))
			return false;
		if (m_bGCGearBound && body == m_GCGearCharacter)
			return true;
		SCR_InventoryStorageManagerComponent manager = SCR_InventoryStorageManagerComponent.Cast(body.FindComponent(SCR_InventoryStorageManagerComponent));
		SCR_CharacterInventoryStorageComponent storage = SCR_CharacterInventoryStorageComponent.Cast(body.FindComponent(SCR_CharacterInventoryStorageComponent));
		if (!manager || !storage || !storage.GetWeaponStorage())
			return false;

		GC_ClearGearFocus();
		if (m_bGCGearBound)
			GC_UnbindGearCharacter();
		else
		{
			m_InventoryManager.m_OnItemAddedInvoker.Remove(OnItemAddedListener);
			m_InventoryManager.m_OnItemRemovedInvoker.Remove(OnItemRemovedListener);
		}
		m_GCGearCharacter = body;
		m_bGCGearBound = true;
		m_InventoryManager = manager;
		m_StorageManager = storage;
		manager.m_OnItemAddedInvoker.Insert(GC_OnGearChanged);
		manager.m_OnItemRemovedInvoker.Insert(GC_OnGearChanged);
		GC_RebuildGearWidgets();
		return true;
	}

	//------------------------------------------------------------------------------------------------
	protected void GC_ClearGearFocus()
	{
		if (m_pInspectedSlot)
			InspectItem(null);
		GC_PrepareCatalogueRefresh();
		m_pActiveStorageUI = null;
		for (int i = m_aOpenedStoragesUI.Count() - 1; i >= 0; i--)
			RemoveOpenStorage(m_aOpenedStoragesUI[i]);
	}

	//------------------------------------------------------------------------------------------------
	protected void GC_OnGearChanged(IEntity item, BaseInventoryStorageComponent storage)
	{
		// Avoid replacing widgets in a native drag or inventory callback.
		m_bGCGearRebuild = true;
	}

	//------------------------------------------------------------------------------------------------
	protected void GC_RebuildGearWidgets()
	{
		m_bGCGearRebuild = false;
		ShowEquipedWeaponStorage();
		ShowStoragesList();
		ShowAllStoragesInList();
		ShowQuickSlotStorage();
		UpdateTotalWeightText();
		UpdatePreview();
	}

	//------------------------------------------------------------------------------------------------
	protected void GC_UnbindGearCharacter()
	{
		if (m_InventoryManager)
		{
			m_InventoryManager.m_OnItemAddedInvoker.Remove(GC_OnGearChanged);
			m_InventoryManager.m_OnItemRemovedInvoker.Remove(GC_OnGearChanged);
		}
		m_bGCGearBound = false;
		m_GCGearCharacter = null;
		m_bGCGearRebuild = false;
	}

	//------------------------------------------------------------------------------------------------
	void GC_RestoreGearCharacter(bool closing = false)
	{
		if (!m_bGCGearBound)
			return;
		if (!closing && m_InventoryManager && m_StorageManager)
			GC_ClearGearFocus();
		GC_UnbindGearCharacter();
		if (!m_Player)
			return;
		m_InventoryManager = SCR_InventoryStorageManagerComponent.Cast(m_Player.FindComponent(SCR_InventoryStorageManagerComponent));
		m_StorageManager = SCR_CharacterInventoryStorageComponent.Cast(m_Player.FindComponent(SCR_CharacterInventoryStorageComponent));
		if (!m_InventoryManager || !m_StorageManager)
			return;
		m_InventoryManager.m_OnItemAddedInvoker.Insert(OnItemAddedListener);
		m_InventoryManager.m_OnItemRemovedInvoker.Insert(OnItemRemovedListener);
		if (!closing)
			GC_RebuildGearWidgets();
	}

	//------------------------------------------------------------------------------------------------
	override protected void UpdateCharacterPreview()
	{
		if (!m_GCGearCharacter || !GC_GearSession.IsAdmin(m_Player))
		{
			super.UpdateCharacterPreview();
			return;
		}
		if (m_wPlayerRender && m_pPreviewManager)
			m_pPreviewManager.SetPreviewItem(m_wPlayerRender, m_GCGearCharacter, m_PlayerRenderAttributes);
	}

	//------------------------------------------------------------------------------------------------
	override void RefreshPlayerWidget()
	{
		if (!m_GCGearCharacter || m_pInspectedSlot || !GC_GearSession.IsAdmin(m_Player))
		{
			super.RefreshPlayerWidget();
			return;
		}
		UpdateCharacterPreview();
		if (m_wPlayerRenderSmall && m_pPreviewManager)
			m_pPreviewManager.SetPreviewItem(m_wPlayerRenderSmall, m_GCGearCharacter, m_PlayerRenderAttributes);
	}

	//------------------------------------------------------------------------------------------------
	override void OnMenuUpdate(float tDelta)
	{
		if (m_bGCGearBound)
		{
			if (!m_GCGearCharacter || !m_InventoryManager || !m_StorageManager || !GC_GearSession.IsAdmin(m_Player))
				GC_RestoreGearCharacter();
			else if (m_bGCGearRebuild && !m_bDraggingEnabled && !m_GCGestureItem)
			{
				GC_ClearGearFocus();
				GC_RebuildGearWidgets();
			}
		}
		super.OnMenuUpdate(tDelta);
		GC_UpdateFilesButton();
		GC_UpdateRoleGear(tDelta);
		if (!GC_GearSession.IsActive(m_Player))
		{
			GC_ReleaseCatalogue();
			return;
		}
		if (m_bProcessInitQueue || !m_widget)
			return;
		if (!m_GCCataloguePanel)
		{
			m_GCCataloguePanel = new GC_InventoryCataloguePanel();
			if (!m_GCCataloguePanel.Attach(m_widget))
			{
				GC_ReleaseCatalogue();
				GC_GearSession.Disable();
				return;
			}
			GetGame().GetInputManager().AddActionListener("Inventory_Drop", EActionTrigger.DOWN, GC_ActionCatalogueShortcut);
			GetGame().GetInputManager().AddActionListener("GC_CatalogueInspect", EActionTrigger.DOWN, GC_ActionCatalogueInspect);
			m_bGCShortcutBound = true;
		}
		GC_SyncCatalogueInspection();
		m_GCCataloguePanel.Tick(tDelta);
		GC_UpdateGearCrateView(tDelta);
		GC_UpdateDeleteButton();
		// The native animated preview expires while idle in Workbench. Renew through its owner.
		m_fGCPreviewRefresh += tDelta;
		if (m_fGCPreviewRefresh >= 10 && !m_InspectionScreen)
		{
			if (GC_GearSession.IsWorkbench(m_Player))
				UpdatePreview();
			m_bGCRefreshWeaponSlots = true;
			m_fGCPreviewRefresh = 0;
		}
		if (m_bGCRefreshWeaponSlots && !m_bDraggingEnabled && !m_GCGestureItem)
			GC_RefreshWeaponPreviews();
	}

	//------------------------------------------------------------------------------------------------
	//! Native storage refresh can replace the slot widgets. Resolve them after the menu consumes it.
	protected void GC_RefreshWeaponPreviews()
	{
		m_bGCRefreshWeaponSlots = false;
		if (!m_pWeaponStorage || !m_pPreviewManager)
			return;
		array<SCR_InventorySlotUI> slots = {};
		m_pWeaponStorage.GetSlots(slots);
		foreach (SCR_InventorySlotUI slot : slots)
		{
			if (!slot || !slot.GetWidget() || !slot.GetWidget().IsVisibleInHierarchy() || !slot.GetInventoryItemComponent())
				continue;
			IEntity item = slot.GetInventoryItemComponent().GetOwner();
			if (!item || !item.FindComponent(BaseWeaponComponent))
				continue;
			ItemPreviewWidget preview = ItemPreviewWidget.Cast(slot.GetWidget().FindAnyWidget("item"));
			if (preview)
			{
				preview.SetVisible(true);
				m_pPreviewManager.SetPreviewItem(preview, item, null, true);
			}
		}
	}

	//------------------------------------------------------------------------------------------------
	override protected void Action_SelectItem()
	{
		if (m_GCCataloguePanel && GC_RoleGearView.Active(m_Player))
			return;
		bool catalogueActive = m_GCCataloguePanel && GC_GearSession.IsActive(m_Player);
		if (catalogueActive && (m_GCGestureItem || m_GCCataloguePanel.EntryAt(WidgetManager.GetWidgetUnderCursor())))
			return;
		if (catalogueActive && GetCanInteract())
			GC_FilterCatalogueSlot(m_pFocusedSlotUI);
		super.Action_SelectItem();
	}

	//------------------------------------------------------------------------------------------------
	protected void GC_FilterCatalogueSlot(SCR_InventorySlotUI slot)
	{
		if (m_GCCataloguePanel && m_GCCataloguePanel.EditingLists())
			return;
		if (!slot)
			return;
		SCR_InventorySlotGearInspectionUI inspection = SCR_InventorySlotGearInspectionUI.Cast(slot);
		if (inspection)
		{
			GC_SelectInspectionSlot(inspection);
			return;
		}
		SCR_InventorySlotWeaponSlotsUI weapon = SCR_InventorySlotWeaponSlotsUI.Cast(slot);
		if (weapon)
		{
			m_GCCataloguePanel.SetWeaponSlot(m_pWeaponStorageComp, weapon.GetWeaponSlotIndex(), weapon.GC_GetCatalogueWeaponType());
			return;
		}
		SCR_InventoryStoragesListUI clothing = SCR_InventoryStoragesListUI.Cast(slot.GetStorageUI());
		if (clothing)
		{
			string area = clothing.GC_GetCatalogueArea(slot);
			if (!area.IsEmpty())
				m_GCCataloguePanel.SetSlot(area);
		}
	}

	//------------------------------------------------------------------------------------------------
	protected void GC_ReleaseCatalogue()
	{
		if (m_GCDeleteButton)
		{
			m_GCDeleteButton.m_OnActivated.Remove(GC_DeleteGear);
			m_GCDeleteButton.GetRootWidget().RemoveFromHierarchy();
			m_GCDeleteButton = null;
		}
		GC_CancelCatalogueDrag();
		GC_CloseGearCrateView();
		if (m_bGCShortcutBound)
		{
			GetGame().GetInputManager().RemoveActionListener("Inventory_Drop", EActionTrigger.DOWN, GC_ActionCatalogueShortcut);
			GetGame().GetInputManager().RemoveActionListener("GC_CatalogueInspect", EActionTrigger.DOWN, GC_ActionCatalogueInspect);
		}
		m_bGCShortcutBound = false;
		m_bGCCatalogueInspecting = false;
		m_bGCRefreshWeaponSlots = false;
		if (m_GCCataloguePanel)
			m_GCCataloguePanel.Detach();
		m_GCCataloguePanel = null;
	}

	//------------------------------------------------------------------------------------------------
	protected void GC_CloseGearCrateView()
	{
		if (!m_bGCOpenedGearCrate)
			return;
		if (m_GCOwnedGearCrateUI && m_aOpenedStoragesUI.Contains(m_GCOwnedGearCrateUI))
			RemoveOpenStorage(m_GCOwnedGearCrateUI);
		m_GCOwnedGearCrateUI = null;
		m_GCShownGearCrate = null;
		m_bGCOpenedGearCrate = false;
	}

	//------------------------------------------------------------------------------------------------
	protected void GC_UpdateGearCrateView(float timeSlice)
	{
		if (!GC_GearSession.IsAdmin(m_Player))
			return;
		GC_LobbyPlayerController controller = GC_LobbyPlayerController.Cast(GetGame().GetPlayerController());
		BaseInventoryStorageComponent storage;
		if (GC_GearSession.s_bCrate)
			storage = controller.GC_GetSelectedGearCrate();
		if (GC_GearSession.s_bCrate && !storage)
		{
			m_fGCCrateResolveTime += timeSlice;
			if (m_fGCCrateResolveTime > 5)
			{
				GC_GearSession.s_bCrate = false;
				controller.GC_CancelGearAmount();
				GC_GearMessage("Crate is no longer available.");
			}
		}
		else
			m_fGCCrateResolveTime = 0;
		if (storage && vector.Distance(m_Player.GetOrigin(), storage.GetOwner().GetOrigin()) > 5)
		{
			GC_GearSession.s_bCrate = false;
			controller.GC_CancelGearAmount();
			storage = null;
			GC_GearMessage("Crate is no longer nearby.");
		}
		if (m_GCShownGearCrate != storage || !GC_GearSession.s_bCrate)
			GC_CloseGearCrateView();
		m_GCCataloguePanel.SetCrateView(GC_GearSession.s_bCrate);
		if (!storage || !GC_GearSession.s_bCrate || GetOpenedStorage(storage))
			return;
		// Use the native container owner, refresh events and scrolling grid in the right host.
		OpenStorageAsContainer(storage, false, true);
		m_GCShownGearCrate = storage;
		m_GCOwnedGearCrateUI = GetOpenedStorage(storage);
		m_bGCOpenedGearCrate = m_GCOwnedGearCrateUI != null;
		m_GCCataloguePanel.HideCrateCapacityIndicator();
	}

	//------------------------------------------------------------------------------------------------
	override protected SCR_InventoryOpenedStorageUI CreateOpenedStorageUI(BaseInventoryStorageComponent storage)
	{
		GC_LobbyPlayerController controller = GC_LobbyPlayerController.Cast(GetGame().GetPlayerController());
		if (GC_GearSession.IsAdmin(m_Player) && GC_GearSession.s_bCrate && controller && controller.GC_GetSelectedGearCrate() == storage)
			return new SCR_InventoryOpenedStorageUI(storage, null, this, 0, {storage}, 6, 8, true);
		return super.CreateOpenedStorageUI(storage);
	}

	//------------------------------------------------------------------------------------------------
	protected IEntity GC_GetDeleteItem()
	{
		if (!m_GCCataloguePanel || !GetCanInteract() || m_GCGestureItem || m_bDraggingEnabled || SCR_ConfigurableDialogUi.GetCurrentDialog()
			|| EditBoxWidget.Cast(GetGame().GetWorkspace().GetFocusedWidget()))
			return null;
		SCR_InventorySlotUI slot = GC_CatalogueSlotAt(WidgetManager.GetWidgetUnderCursor());
		if (!slot || !slot.GetInventoryItemComponent() || SCR_InventoryStorageQuickSlotsUI.Cast(slot.GetStorageUI()))
			return null;
		IEntity item = slot.GetInventoryItemComponent().GetOwner();
		if (!item || !m_InventoryManager)
			return null;
		if (GC_GearSession.IsWorkbench(m_Player))
		{
			if (m_InventoryManager.Contains(item))
				return item;
			return null;
		}
		GC_LobbyPlayerController controller = GC_LobbyPlayerController.Cast(GetGame().GetPlayerController());
		if (!controller || controller.GC_IsGearPending() || !GC_GearSession.IsAdmin(m_Player))
			return null;
		if (GC_GearSession.s_bCrate)
		{
			InventoryStorageSlot parent = slot.GetInventoryItemComponent().GetParentSlot();
			if (parent && parent.GetStorage() == controller.GC_GetSelectedGearCrate())
				return item;
			return null;
		}
		if (controller.GC_GetGearView() != 0 && (!m_bGCGearBound || controller.GC_GetViewedCharacter() != m_GCGearCharacter))
			return null;
		if (!m_InventoryManager.Contains(item))
			return null;
		return item;
	}

	//------------------------------------------------------------------------------------------------
	protected void GC_UpdateDeleteButton()
	{
		if (!m_pNavigationBar)
			return;
		bool available = GC_GetDeleteItem() != null;
		if (available && !m_GCDeleteButton)
		{
			Widget button = GetGame().GetWorkspace().CreateWidgets("{08CF3B69CB1ACBC4}UI/layouts/WidgetLibrary/Buttons/WLib_NavigationButton.layout", m_pNavigationBar.GetRootWidget());
			button.SetName("GearDelete");
			m_GCDeleteButton = SCR_InputButtonComponent.Cast(button.FindHandler(SCR_InputButtonComponent));
			m_GCDeleteButton.SetAction("GC_GearDelete", forceUpdate: true);
			m_GCDeleteButton.SetLabel("Delete");
			m_GCDeleteButton.m_OnActivated.Insert(GC_DeleteGear);
		}
		if (m_GCDeleteButton)
			m_GCDeleteButton.GetRootWidget().SetVisible(available);
	}

	//------------------------------------------------------------------------------------------------
	protected void GC_DeleteGear(SCR_InputButtonComponent button, string action)
	{
		IEntity item = GC_GetDeleteItem();
		if (!item)
			return;
		GC_PrepareCatalogueRefresh();
		if (GC_GearSession.IsWorkbench(m_Player))
		{
			if (!GC_CatalogueTransfer.Delete(item, m_Player, this))
				GC_CatalogueTransferResult(false, true);
			return;
		}
		GC_LobbyPlayerController controller = GC_LobbyPlayerController.Cast(GetGame().GetPlayerController());
		if (!controller.GC_EditPlayerGear(item, null, -1, true))
			GC_CatalogueTransferResult(false, true);
	}

	//------------------------------------------------------------------------------------------------
	protected SCR_InputButtonComponent m_GCRoleGearButton;
	protected GC_LobbyPlayerController m_GCRoleGearPlayer;
	protected int m_iGCRoleGearTime = -1;
	protected float m_fGCRoleCheck;
	protected int m_iGCRoleMenuSlot = -1;
	protected int m_iGCRoleMenuRevision = -1;

	//------------------------------------------------------------------------------------------------
	protected void GC_UpdateRoleGear(float delta)
	{
		if (m_bProcessInitQueue || !m_widget || !m_pNavigationBar || !m_Player)
			return;
		m_fGCRoleCheck -= delta;
		if (m_fGCRoleCheck > 0)
			return;
		m_fGCRoleCheck = 0.25;
		GC_LobbyManager lobby = GC_LobbyManager.GetManager();
		GC_LobbyPlayerController pc = GC_LobbyPlayerController.Cast(GetGame().GetPlayerController());
		if (!lobby || !pc || lobby.GC_RoleGearSeconds(pc) <= 0 || pc.GetControlledEntity() != m_Player
			|| !SCR_AIDamageHandling.IsAlive(m_Player) || GC_GearSession.IsAdmin(m_Player) || GC_GearSession.IsWorkbench(m_Player))
		{
			GC_ReleaseRoleGear();
			return;
		}
		GC_Slot slot = lobby.GetSlotByPlayerId(pc.GetPlayerId());
		if (!slot || slot.IsKIA())
		{
			GC_ReleaseRoleGear();
			return;
		}
		int revision = lobby.GetScenarioParameterRevision();
		GC_RoleGearView view = pc.GC_GetRoleGearView();
		if (!view || !view.IsCurrent(pc) || m_iGCRoleMenuSlot != slot.GetID() || m_iGCRoleMenuRevision != revision)
		{
			GC_ReleaseRoleGear();
			m_GCRoleGearPlayer = pc;
			m_iGCRoleMenuSlot = slot.GetID();
			m_iGCRoleMenuRevision = revision;
			pc.GC_QueryRoleGear(m_Player);
			return;
		}
		if (view.m_iSlot != slot.GetID() || view.m_iRevision != revision || view.m_mRemaining.IsEmpty())
			return;
		if (!m_GCRoleGearButton)
		{
			Widget button = GetGame().GetWorkspace().CreateWidgets("{08CF3B69CB1ACBC4}UI/layouts/WidgetLibrary/Buttons/WLib_NavigationButton.layout", m_pNavigationBar.GetRootWidget());
			button.SetName("RoleGear");
			m_GCRoleGearButton = SCR_InputButtonComponent.Cast(button.FindHandler(SCR_InputButtonComponent));
			m_GCRoleGearButton.SetAction("GC_RoleGear", forceUpdate: true);
			m_GCRoleGearButton.m_OnActivated.Insert(GC_OnRoleGearActivated);
			m_GCRoleGearButton.m_OnClicked.Insert(GC_OnRoleGearClicked);
		}
		int seconds = lobby.GC_RoleGearSeconds(pc);
		if (m_iGCRoleGearTime != seconds)
		{
			m_iGCRoleGearTime = seconds;
			string label = WidgetManager.Translate("#GC-RoleGear_Return");
			m_GCRoleGearButton.SetLabel(string.Format("%1  %2:%3", label, seconds / 60, (seconds % 60).ToString(2)));
		}
	}

	//------------------------------------------------------------------------------------------------
	protected void GC_ReleaseRoleGear()
	{
		if (m_GCRoleGearButton)
		{
			m_GCRoleGearButton.m_OnActivated.Remove(GC_OnRoleGearActivated);
			m_GCRoleGearButton.m_OnClicked.Remove(GC_OnRoleGearClicked);
			m_GCRoleGearButton.GetRootWidget().RemoveFromHierarchy();
			m_GCRoleGearButton = null;
		}
		if (m_GCRoleGearPlayer)
		{
			GC_RoleGearView view = m_GCRoleGearPlayer.GC_GetRoleGearView();
			if (view && view.m_Body == m_Player)
			{
				if (view.m_bOpen)
					GC_ReleaseCatalogue();
				m_GCRoleGearPlayer.GC_ClearRoleGear();
			}
			m_GCRoleGearPlayer = null;
		}
		m_iGCRoleGearTime = -1;
	}

	//------------------------------------------------------------------------------------------------
	protected void GC_OnRoleGearActivated(SCR_InputButtonComponent button, string action)
	{
		if (!EditBoxWidget.Cast(GetGame().GetWorkspace().GetFocusedWidget()))
			GC_OnRoleGearClicked(button);
	}

	//------------------------------------------------------------------------------------------------
	protected void GC_OnRoleGearClicked(SCR_ButtonBaseComponent button)
	{
		if (!m_GCRoleGearPlayer || !button || button != m_GCRoleGearButton)
			return;
		GC_RoleGearView view = m_GCRoleGearPlayer.GC_GetRoleGearView();
		if (!view || !view.IsCurrent(m_GCRoleGearPlayer) || view.m_bPending || view.m_mRemaining.IsEmpty())
			return;
		SCR_InventorySlotUI slot = GC_CatalogueSlotAt(WidgetManager.GetWidgetUnderCursor());
		if (!slot)
			slot = m_pFocusedSlotUI;
		GC_ReturnRoleSlot(slot);
	}

	//------------------------------------------------------------------------------------------------
	protected void GC_ReturnRoleSlot(SCR_InventorySlotUI slot)
	{
		if (!slot || !slot.GetInventoryItemComponent() || SCR_InventoryStorageQuickSlotsUI.Cast(slot.GetStorageUI()))
			return;
		IEntity item = slot.GetInventoryItemComponent().GetOwner();
		GC_LobbyPlayerController controller = GC_LobbyPlayerController.Cast(GetGame().GetPlayerController());
		if (!controller || !m_InventoryManager.Contains(item) || !controller.GC_MoveRoleGear(item))
			GC_GearMessage("#GC-RoleGear_Protected");
	}

	//------------------------------------------------------------------------------------------------
#ifdef WORKBENCH
	protected bool GC_CanOpenLoadoutFiles()
	{
		return m_GCCataloguePanel && !m_bGCGearBound && m_Player && GetGame().GetPlayerController()
			&& GetGame().GetPlayerController().GetControlledEntity() == m_Player && m_GCCataloguePanel.CanOpenLoadoutFiles();
	}
#endif

	//------------------------------------------------------------------------------------------------
	protected void GC_UpdateFilesButton()
	{
#ifdef WORKBENCH
		if (!GC_CanOpenLoadoutFiles())
		{
			GC_ReleaseFilesButton();
			return;
		}
		if (m_bProcessInitQueue || !m_widget || !m_pNavigationBar || m_GCFilesButton)
			return;
		Widget filesButton = GetGame().GetWorkspace().CreateWidgets("{08CF3B69CB1ACBC4}UI/layouts/WidgetLibrary/Buttons/WLib_NavigationButton.layout", m_pNavigationBar.GetRootWidget());
		filesButton.SetName("CatalogueFiles");
		m_GCFilesButton = SCR_InputButtonComponent.Cast(filesButton.FindHandler(SCR_InputButtonComponent));
		m_GCFilesButton.SetAction("GC_LoadoutFiles", forceUpdate: true);
		m_GCFilesButton.SetLabel("Save / Load");
		m_GCFilesButton.m_OnActivated.Insert(GC_OnFilesActivated);
		m_GCFilesButton.m_OnClicked.Insert(GC_OnFilesClicked);
#endif
	}

	//------------------------------------------------------------------------------------------------
	protected void GC_ReleaseFilesButton()
	{
		if (m_GCFilesButton)
		{
			m_GCFilesButton.m_OnActivated.Remove(GC_OnFilesActivated);
			m_GCFilesButton.m_OnClicked.Remove(GC_OnFilesClicked);
			m_GCFilesButton.GetRootWidget().RemoveFromHierarchy();
			m_GCFilesButton = null;
		}
	}

	//------------------------------------------------------------------------------------------------
	protected void GC_OnFilesActivated(SCR_InputButtonComponent button, string action)
	{
		GC_ActionLoadoutFiles();
	}

	//------------------------------------------------------------------------------------------------
	protected void GC_OnFilesClicked(SCR_ButtonBaseComponent button)
	{
#ifdef WORKBENCH
		if (!GC_CanOpenLoadoutFiles())
			return;
		// Clicking the footer is explicit navigation even while the search field owns typing.
		if (GetGame().GetMenuManager().FindMenuByPreset(ChimeraMenuPreset.GC_LoadoutFilesMenu))
			return;
		GetGame().GetWorkspace().SetFocusedWidget(null);
		GC_ActionLoadoutFiles();
#endif
	}

	//------------------------------------------------------------------------------------------------
	void GC_ActionLoadoutFiles()
	{
#ifdef WORKBENCH
		if (!GC_CanOpenLoadoutFiles() || EditBoxWidget.Cast(GetGame().GetWorkspace().GetFocusedWidget()))
			return;
		if (GetGame().GetMenuManager().FindMenuByPreset(ChimeraMenuPreset.GC_LoadoutFilesMenu))
			return;
		GetGame().GetMenuManager().OpenMenu(ChimeraMenuPreset.GC_LoadoutFilesMenu, 0, true);
#endif
	}

	//------------------------------------------------------------------------------------------------
	void GC_EquipCatalogueItem(GC_ItemCatalogueEntry entry)
	{
		if (!GC_GearSession.IsActive(m_Player) || (m_GCCataloguePanel && m_GCCataloguePanel.EditingLists()))
			return;
		GC_RoleGearView view = GC_RoleGearView.Active(m_Player);
		if (view && view.Available(entry) <= 0)
		{
			GC_GearMessage(WidgetManager.Translate("#GC-RoleGear_Locked"));
			return;
		}
		GC_LobbyPlayerController controller = GC_LobbyPlayerController.Cast(GetGame().GetPlayerController());
		if (controller && GC_GearSession.IsAdmin(m_Player) && (GC_GearSession.s_bCrate || GC_GearSession.s_bAllPlayers))
		{
			if (!GC_CatalogueTransfer.Insert(entry, m_Player, this))
				GC_CatalogueTransferResult(false);
			return;
		}
		IEntity weapon = GC_InspectedWeapon();
		if (m_GCCataloguePanel && (weapon || m_GCCataloguePanel.HasWeaponContext()))
		{
			if (!weapon)
				weapon = m_GCCataloguePanel.GetWeaponTarget();
			if (!GC_CatalogueTransfer.InsertWeapon(entry, m_Player, this, weapon, m_GCCataloguePanel.GetInspectionTarget()))
				GC_CatalogueTransferResult(false);
			return;
		}
		if (!GC_CatalogueTransfer.Insert(entry, m_Player, this))
			GC_CatalogueTransferResult(false);
	}

	//------------------------------------------------------------------------------------------------
	void GC_ClickWeaponCatalogueItem(GC_ItemCatalogueEntry entry)
	{
		// Admin double-click opens an amount prompt; its first click must not place an item.
		if (GC_GearSession.IsAdmin(m_Player))
			return;
		if (m_bGCDragged)
		{
			m_bGCDragged = false;
			return;
		}
		if (GC_RoleGearView.Active(m_Player) || (m_GCCataloguePanel && m_GCCataloguePanel.HasWeaponContext()))
			GC_EquipCatalogueItem(entry);
	}

	//------------------------------------------------------------------------------------------------
	void GC_GearMessage(string message)
	{
		if (m_GCCataloguePanel)
			m_GCCataloguePanel.GearMessage(message);
	}

	//------------------------------------------------------------------------------------------------
	void GC_CatalogueTransferResult(bool success, bool deleting = false)
	{
		if (!m_GCCataloguePanel || !GC_GearSession.IsActive(m_Player))
			return;
		m_GCCataloguePanel.TransferResult(success, deleting);
		if (success)
		{
			UpdatePreview();
			m_bGCRefreshWeaponSlots = true;
		}
		else
			SCR_UISoundEntity.SoundEvent(SCR_SoundEvent.SOUND_INV_DROP_ERROR);
	}

	//------------------------------------------------------------------------------------------------
	void GC_PrepareCatalogueRefresh()
	{
		if (!GC_GearSession.IsActive(m_Player))
			return;
		GC_CancelCatalogueDrag();
		// Native completion rebuilds equipment widgets. Do not preserve a pointer into the removed tree.
		Action_DeselectItem();
		m_pFocusedSlotUI = null;
		m_pActiveHoveredStorageUI = null;
	}

	//------------------------------------------------------------------------------------------------
	//! Native hints assume local possession. Don't offer local-only commands on someone else's gear.
	override void NavigationBarUpdate()
	{
		super.NavigationBarUpdate();
		if (!m_pNavigationBar || (!GC_IsViewingPlayerGear() && !GC_RoleGearView.Active(m_Player)))
			return;
		m_pNavigationBar.SetButtonEnabled(BUTTON_PICK_UP, false);
		m_pNavigationBar.SetButtonEnabled(BUTTON_DROP, false);
		m_pNavigationBar.SetButtonEnabled(BUTTON_USE, false);
		m_pNavigationBar.SetButtonEnabled(BUTTON_QUICK_ASSIGN, false);
		m_pNavigationBar.SetButtonEnabled(BUTTON_QUICK_UNASSIGN, false);
		m_pNavigationBar.SetButtonEnabled(BUTTON_REMOVE_TOURNIQUET, false);
		m_pNavigationBar.SetButtonEnabled(BUTTON_EQUIP, false);
	}

	//------------------------------------------------------------------------------------------------
	//! One scoped listener owns RMB / the native Inventory_Drop shortcut; suppress its old action.
	override void OnAction(SCR_InputButtonComponent comp, string action, SCR_InventoryStorageBaseUI pParentStorage = null, int traverseStorageIndex = -1)
	{
		if (m_GCCataloguePanel && GC_RoleGearView.Active(m_Player))
		{
			if (action == "Inventory_Drop" || action == "Inventory_Use" || action == "Inventory_DetachItem"
				|| action == "Inventory_Move" || action == "Inventory_Swap" || action == "Inventory_Equip")
				return;
		}
		if (m_bGCGearBound && GC_GearSession.IsAdmin(m_Player))
		{
			// Remote items must never reach local use, quick-slot or unaudited transfer commands.
			if (action == "Inventory_Drop" || action == "Inventory_Use" || action == "Inventory_DetachItem"
				|| action == "Inventory_AssignToQuickSlot" || action == "Inventory_UnassignFromQuickSlot")
				return;
			if (action == "Inventory_Move" || action == "Inventory_Swap" || action == "Inventory_Equip")
			{
				GC_MoveViewedGear(m_pSelectedSlotUI, m_pFocusedSlotUI, m_pActiveStorageUI);
				return;
			}
		}
		if (action == "Inventory_Drop" && m_GCCataloguePanel && GC_GearSession.IsActive(m_Player)
			&& (m_pGearInspectionPointUI || GC_GearSession.IsWorkbench(m_Player) || m_GCCataloguePanel.EntryAt(WidgetManager.GetWidgetUnderCursor())))
			return;
		super.OnAction(comp, action, pParentStorage, traverseStorageIndex);
	}

	//------------------------------------------------------------------------------------------------
	protected void GC_ActionCatalogueShortcut()
	{
		if (!m_GCCataloguePanel || !GC_GearSession.IsActive(m_Player) || !GetCanInteract() || m_GCGestureItem || m_bDraggingEnabled || SCR_ConfigurableDialogUi.GetCurrentDialog())
			return;
		Widget cursor = WidgetManager.GetWidgetUnderCursor();
		GC_ItemCatalogueEntry entry = m_GCCataloguePanel.EntryAt(cursor);
		if (entry)
		{
			GC_EquipCatalogueItem(entry);
			return;
		}
		SCR_InventorySlotUI slot = GC_CatalogueSlotAt(cursor);
		if (!slot || !slot.GetInventoryItemComponent() || SCR_InventoryStorageQuickSlotsUI.Cast(slot.GetStorageUI()))
			return;
		IEntity item = slot.GetInventoryItemComponent().GetOwner();
		if (m_pGearInspectionPointUI && !GC_GearSession.s_bCrate && !GC_GearSession.s_bAllPlayers)
		{
			if (SCR_InventorySlotWeaponSlotsUI.Cast(slot))
				return;
			IEntity weapon = GC_InspectedWeapon();
			if (SCR_InventorySlotGearInspectionUI.Cast(slot))
				weapon = null;
			Action_DeselectItem();
			if (!GC_CatalogueTransfer.MoveAvailable(item, m_Player, this, weapon))
				GC_CatalogueTransferResult(false);
			return;
		}
		if (GC_RoleGearView.Active(m_Player))
		{
			GC_ReturnRoleSlot(slot);
			return;
		}
		if (!GC_GearSession.IsWorkbench(m_Player))
			return;
		Action_DeselectItem();
		if (!GC_CatalogueTransfer.Delete(item, m_Player, this))
			GC_CatalogueTransferResult(false, true);
	}

	//------------------------------------------------------------------------------------------------
	protected IEntity GC_InspectedWeapon()
	{
		if (!m_pInspectedSlot || !m_pInspectedSlot.GetInventoryItemComponent())
			return null;
		IEntity weapon = m_pInspectedSlot.GetInventoryItemComponent().GetOwner();
		if (!weapon || !weapon.FindComponent(WeaponAttachmentsStorageComponent))
			return null;
		return weapon;
	}

	//------------------------------------------------------------------------------------------------
	protected void GC_ActionCatalogueInspect()
	{
		if (!m_GCCataloguePanel || !GC_GearSession.IsActive(m_Player) || !GetCanInteract() || m_bDraggingEnabled || m_GCGestureItem)
			return;
		SCR_InventorySlotUI slot = GC_CatalogueSlotAt(WidgetManager.GetWidgetUnderCursor());
		if (!slot || !slot.GetInventoryItemComponent())
			return;
		IEntity item = slot.GetInventoryItemComponent().GetOwner();
		if (!item.FindComponent(WeaponAttachmentsStorageComponent) || !m_InventoryManager.Contains(item))
			return;
		if (m_pInspectedSlot == slot)
			InspectItem(null);
		else
		{
			InspectItem(slot);
			if (m_pInspectedSlot == slot)
				GC_FilterCatalogueSlot(slot);
		}
		GC_SyncCatalogueInspection();
	}

	//------------------------------------------------------------------------------------------------
	// Escape and native inventory refreshes can close inspection without our middle-click action.
	protected void GC_SyncCatalogueInspection()
	{
		if (m_bGCCatalogueInspecting != (m_pInspectedSlot != null))
			m_bGCRefreshWeaponSlots = true;
		if (m_bGCCatalogueInspecting && !m_pInspectedSlot)
		{
			GC_CancelCatalogueDrag();
			m_bGCDragged = false;
			if (m_GCCataloguePanel.HasWeaponContext())
				m_GCCataloguePanel.SetSlot(string.Empty);
		}
		m_bGCCatalogueInspecting = m_pInspectedSlot != null;
	}

	//------------------------------------------------------------------------------------------------
	void GC_SelectInspectionSlot(SCR_InventorySlotGearInspectionUI slot)
	{
		if (!m_GCCataloguePanel || !GC_GearSession.IsActive(m_Player) || !slot || !m_pInspectedSlot)
			return;
		SCR_InventoryStorageBaseUI storageUI = slot.GetStorageUI();
		if (!storageUI || storageUI != m_pGearInspectionPointUI)
			return;
		BaseInventoryStorageComponent storage = storageUI.GetCurrentNavigationStorage();
		int id = storageUI.GetSlotId(slot);
		if (!storage || id < 0 || id >= storage.GetSlotsCount())
			return;
		InventoryStorageSlot target = storage.GetSlot(id);
		// Modded mounts can lack a native spin-box label and therefore a UI type.
		typename type = slot.m_tAttachmentType;
		AttachmentSlotComponent mount = AttachmentSlotComponent.Cast(target.GetParentContainer());
		if (mount && mount.GetAttachmentSlotType())
			type = mount.GetAttachmentSlotType().Type();
		if (type)
			m_GCCataloguePanel.SetInspectionSlot(target, type);
	}

	//------------------------------------------------------------------------------------------------
	//! Native focus can remain on the source during a data-only drag. Resolve the actual hit handler.
	protected SCR_InventorySlotUI GC_CatalogueSlotAt(Widget cursor)
	{
		while (cursor && cursor != m_widget)
		{
			SCR_InventorySlotUI slot = SCR_InventorySlotUI.Cast(cursor.FindHandler(SCR_InventorySlotUI));
			if (slot)
				return slot;
			cursor = cursor.GetParent();
		}
		return null;
	}

	//------------------------------------------------------------------------------------------------
	protected SCR_InventoryStorageBaseUI GC_CatalogueStorageAt(Widget cursor)
	{
		while (cursor && cursor != m_widget)
		{
			SCR_InventoryStorageBaseUI storage = SCR_InventoryStorageBaseUI.Cast(cursor.FindHandler(SCR_InventoryStorageBaseUI));
			if (storage)
				return storage;
			cursor = cursor.GetParent();
		}
		return null;
	}

	//------------------------------------------------------------------------------------------------
	//! Native drag input, threshold and cursor preview; catalogue items have no live source slot.
	override void Action_DragDown()
	{
		if (m_GCCataloguePanel && GC_GearSession.IsActive(m_Player) && SCR_ConfigurableDialogUi.GetCurrentDialog())
			return;
		m_bGCDragged = false;
		m_GCExistingGestureSlot = null;
		if (m_GCCataloguePanel && GC_GearSession.IsActive(m_Player))
		{
			GC_ItemCatalogueEntry entry = m_GCCataloguePanel.EntryAt(WidgetManager.GetWidgetUnderCursor());
			if (entry && m_GCCataloguePanel.EditingLists())
				return;
			if (!entry)
			{
				SCR_InventorySlotUI source = GC_CatalogueSlotAt(WidgetManager.GetWidgetUnderCursor());
				if (GC_RoleGearView.Active(m_Player))
				{
					if (!source || !source.GetInventoryItemComponent() || SCR_InventoryStorageQuickSlotsUI.Cast(source.GetStorageUI()))
						return;
					IEntity personal = source.GetInventoryItemComponent().GetOwner();
					if (!m_InventoryManager.Contains(personal))
						return;
					m_GCExistingGestureSlot = source;
					m_GCRoleDrag = personal;
					WidgetManager.GetMousePos(m_iMouseX, m_iMouseY);
					GetGame().GetInputManager().AddActionListener("Inventory_Drag", EActionTrigger.PRESSED, Action_OnDrag);
					GetGame().GetInputManager().AddActionListener("Inventory_Drag", EActionTrigger.UP, Action_DragUp);
					return;
				}
				if (source && source.IsDraggable() && source.GetInventoryItemComponent() && !SCR_InventoryStorageQuickSlotsUI.Cast(source.GetStorageUI()))
				{
					IEntity item = source.GetInventoryItemComponent().GetOwner();
					if (m_InventoryManager.Contains(item))
					{
						m_GCExistingGestureSlot = source;
					}
				}
			}
			if (entry)
			{
				m_GCGestureItem = entry;
				WidgetManager.GetMousePos(m_iMouseX, m_iMouseY);
				GetGame().GetInputManager().AddActionListener("Inventory_Drag", EActionTrigger.PRESSED, Action_OnDrag);
				GetGame().GetInputManager().AddActionListener("Inventory_Drag", EActionTrigger.UP, Action_DragUp);
				return;
			}
		}
		super.Action_DragDown();
	}

	//------------------------------------------------------------------------------------------------
	override void Action_OnDrag()
	{
		if (!m_GCGestureItem && !m_GCRoleDrag)
		{
			// Retain the pressed source while native code owns preview, highlights and drag state.
			if (m_GCExistingGestureSlot && !m_bDraggingEnabled && GC_GearSession.IsActive(m_Player))
			{
				SCR_InventorySlotUI focused = m_pFocusedSlotUI;
				m_pFocusedSlotUI = m_GCExistingGestureSlot;
				m_pSelectedSlotUI = m_GCExistingGestureSlot;
				super.Action_OnDrag();
				m_pFocusedSlotUI = focused;
				return;
			}
			super.Action_OnDrag();
			return;
		}
		if (!GC_GearSession.IsActive(m_Player))
		{
			GC_CancelCatalogueDrag();
			return;
		}
		int x, y;
		WidgetManager.GetMousePos(x, y);
		if (!m_bDraggingEnabled)
		{
			if (Math.AbsInt(x - m_iMouseX) < DRAG_THRESHOLD && Math.AbsInt(y - m_iMouseY) < DRAG_THRESHOLD)
				return;
			m_bDraggingEnabled = true;
			m_bGCDragged = true;
			m_wDragDropContainer.SetVisible(true);
			if (m_GCRoleDrag)
				m_pPreviewManager.SetPreviewItem(m_pDragDropPreviewImage, m_GCRoleDrag);
			else
				m_pPreviewManager.SetPreviewItemFromPrefab(m_pDragDropPreviewImage, m_GCGestureItem.m_sPrefab);
		}
		ContainerSetPos(x, y);
	}

	//------------------------------------------------------------------------------------------------
	override void Action_DragUp()
	{
		if (m_GCRoleDrag)
		{
			SCR_InventorySlotUI source = m_GCExistingGestureSlot;
			IEntity original = m_GCRoleDrag;
			bool moved = m_bDraggingEnabled;
			GC_CancelCatalogueDrag();
			if (!GC_RoleGearView.Active(m_Player) || !source || !source.GetInventoryItemComponent()
				|| source.GetInventoryItemComponent().GetOwner() != original)
				return;
			Widget hit = WidgetManager.GetWidgetUnderCursor();
			SCR_InventoryStorageBaseUI storage = GC_CatalogueStorageAt(hit);
			SCR_InventorySlotUI slot = GC_CatalogueSlotAt(hit);
			if (moved && (slot || storage))
				GC_MoveViewedGear(source, slot, storage);
			else if (!moved || (m_GCCataloguePanel && m_GCCataloguePanel.ContainsWidget(hit)))
				GC_ReturnRoleSlot(source);
			return;
		}
		if (!m_GCGestureItem)
		{
			super.Action_DragUp();
			m_GCExistingGestureSlot = null;
			return;
		}
		GC_ItemCatalogueEntry entry = m_GCGestureItem;
		bool dragged = m_bDraggingEnabled;
		GC_CancelCatalogueDrag();
		if (dragged && !GC_DropCatalogueItem(entry))
			GC_CatalogueTransferResult(false);
	}

	//------------------------------------------------------------------------------------------------
	protected void GC_CancelCatalogueDrag()
	{
		m_GCExistingGestureSlot = null;
		if (!m_GCGestureItem && !m_GCRoleDrag)
			return;
		m_GCRoleDrag = null;
		GetGame().GetInputManager().RemoveActionListener("Inventory_Drag", EActionTrigger.PRESSED, Action_OnDrag);
		GetGame().GetInputManager().RemoveActionListener("Inventory_Drag", EActionTrigger.UP, Action_DragUp);
		m_pPreviewManager.SetPreviewItem(m_pDragDropPreviewImage, null);
		m_wDragDropContainer.SetVisible(false);
		m_bDraggingEnabled = false;
		m_GCGestureItem = null;
	}

	//------------------------------------------------------------------------------------------------
	protected void GC_MoveViewedGear(SCR_InventorySlotUI source, SCR_InventorySlotUI slot, SCR_InventoryStorageBaseUI storageUI)
	{
		if (!source || !source.GetInventoryItemComponent() || SCR_InventoryStorageQuickSlotsUI.Cast(source.GetStorageUI()))
			return;
		IEntity item = source.GetInventoryItemComponent().GetOwner();
		if (slot)
			storageUI = slot.GetStorageUI();
		if (!storageUI || SCR_InventoryStorageQuickSlotsUI.Cast(storageUI) || source == slot)
			return;
		BaseInventoryStorageComponent target = storageUI.GetCurrentNavigationStorage();
		int id = -1;
		bool personal = GC_RoleGearView.Active(m_Player) != null;
		SCR_InventorySlotWeaponSlotsUI weapon = SCR_InventorySlotWeaponSlotsUI.Cast(slot);
		if (weapon)
		{
			target = m_pWeaponStorageComp;
			id = weapon.GetWeaponSlotIndex();
		}
		else if (slot && SCR_InventoryStoragesListUI.Cast(storageUI))
		{
			target = slot.GetAsStorage();
			if (slot.GetLoadoutArea())
			{
				InventoryStorageSlot equipment = m_StorageManager.GetSlotFromArea(slot.GetLoadoutArea().Type());
				if (equipment && ((!target && personal) || m_InventoryManager.CanMoveItemToStorage(item, equipment.GetStorage(), equipment.GetID())
					|| (equipment.GetAttachedEntity() && m_InventoryManager.CanSwapItemStorages(item, equipment.GetAttachedEntity()))))
				{
					target = equipment.GetStorage();
					id = equipment.GetID();
				}
			}
		}
		else if (slot && SCR_InventorySlotGearInspectionUI.Cast(slot))
			id = storageUI.GetSlotId(slot);
		else if (slot && slot.GetAsStorage())
			target = slot.GetAsStorage();
		else if (slot && slot.GetInventoryItemComponent())
		{
			InventoryStorageSlot occupied = slot.GetInventoryItemComponent().GetParentSlot();
			if (occupied && (personal || m_InventoryManager.CanSwapItemStorages(item, occupied.GetAttachedEntity())))
			{
				target = occupied.GetStorage();
				id = occupied.GetID();
			}
		}
		GC_LobbyPlayerController controller = GC_LobbyPlayerController.Cast(GetGame().GetPlayerController());
		if (personal)
		{
			if (!controller || !target || !controller.GC_MoveRoleGear(item, target, id))
				GC_GearMessage("#GC-RoleGear_Protected");
			return;
		}
		if (!controller || !controller.GC_EditPlayerGear(item, target, id))
			GC_CatalogueTransferResult(false);
	}

	//------------------------------------------------------------------------------------------------
	override protected void Action_Drop()
	{
		if (m_GCCataloguePanel && GC_RoleGearView.Active(m_Player))
		{
			GC_ReturnRoleSlot(m_pSelectedSlotUI);
			return;
		}
		if (m_bGCGearBound && GC_GearSession.IsAdmin(m_Player))
		{
			Widget hit = WidgetManager.GetWidgetUnderCursor();
			GC_MoveViewedGear(m_pSelectedSlotUI, GC_CatalogueSlotAt(hit), GC_CatalogueStorageAt(hit));
			Action_DeselectItem();
			return;
		}
		if (!m_GCCataloguePanel || !GC_GearSession.IsWorkbench(m_Player) || !m_pSelectedSlotUI || !m_pSelectedSlotUI.GetInventoryItemComponent())
		{
			super.Action_Drop();
			return;
		}
		IEntity item = m_pSelectedSlotUI.GetInventoryItemComponent().GetOwner();
		Widget cursor = WidgetManager.GetWidgetUnderCursor();
		SCR_InventorySlotUI slot = GC_CatalogueSlotAt(cursor);
		SCR_InventoryStorageBaseUI storageUI = GC_CatalogueStorageAt(cursor);
		if (slot)
			storageUI = slot.GetStorageUI();
		bool nativePreviewTarget = cursor == m_wPlayerRender || (cursor && cursor.GetName() == "HitZoneButton");
		if (!storageUI && !nativePreviewTarget && m_InventoryManager.Contains(item) && !SCR_InventoryStorageQuickSlotsUI.Cast(m_pSelectedSlotUI.GetStorageUI()))
		{
			if (!GC_CatalogueTransfer.Drop(item, m_Player, this))
				GC_CatalogueTransferResult(false);
			return;
		}
		if (SCR_InventorySlotGearInspectionUI.Cast(slot))
		{
			if (!GC_CatalogueTransfer.MoveTo(item, m_Player, this, storageUI.GetCurrentNavigationStorage(), storageUI.GetSlotId(slot)))
				GC_CatalogueTransferResult(false);
			return;
		}
		// All ordinary container, equipment and quick-slot destinations remain native.
		m_pFocusedSlotUI = slot;
		m_pActiveHoveredStorageUI = storageUI;
		super.Action_Drop();
	}

	//------------------------------------------------------------------------------------------------
	protected bool GC_DropCatalogueItem(GC_ItemCatalogueEntry entry)
	{
		if (!GC_GearSession.IsActive(m_Player))
			return false;
		Widget cursor = WidgetManager.GetWidgetUnderCursor();
		if (cursor == m_wPlayerRender)
		{
			IEntity inspected = GC_InspectedWeapon();
			if (inspected && !GC_GearSession.s_bCrate && !GC_GearSession.s_bAllPlayers)
				return GC_CatalogueTransfer.InsertWeapon(entry, m_Player, this, inspected, null);
			return GC_CatalogueTransfer.Insert(entry, m_Player, this);
		}
		SCR_InventorySlotUI slot = GC_CatalogueSlotAt(cursor);
		SCR_InventoryStorageBaseUI storageUI = GC_CatalogueStorageAt(cursor);
		if (slot)
			storageUI = slot.GetStorageUI();
		if (!storageUI || SCR_InventoryStorageQuickSlotsUI.Cast(storageUI))
			return false;
		if (SCR_InventorySlotGearInspectionUI.Cast(slot))
		{
			BaseInventoryStorageComponent inspectionStorage = storageUI.GetCurrentNavigationStorage();
			int inspectionID = storageUI.GetSlotId(slot);
			if (!inspectionStorage || inspectionID < 0 || inspectionID >= inspectionStorage.GetSlotsCount())
				return false;
			return GC_CatalogueTransfer.Insert(entry, m_Player, this, inspectionStorage, inspectionID, false);
		}
		SCR_InventorySlotWeaponSlotsUI weapon = SCR_InventorySlotWeaponSlotsUI.Cast(slot);
		if (weapon)
			return GC_CatalogueTransfer.Insert(entry, m_Player, this, m_pWeaponStorageComp, weapon.GetWeaponSlotIndex(), false);
		SCR_InventoryStoragesListUI clothing = SCR_InventoryStoragesListUI.Cast(storageUI);
		if (clothing)
		{
			if (!slot)
				return false;
			string area = clothing.GC_GetCatalogueArea(slot);
			if (!area.IsEmpty() && area == entry.m_sEquipmentSlot)
				return GC_CatalogueTransfer.Insert(entry, m_Player, this);
			// A consumable dropped on the shirt icon goes inside that shirt, not another container.
			BaseInventoryStorageComponent container = slot.GetAsStorage();
			return GC_CatalogueTransfer.Insert(entry, m_Player, this, container, -1, false);
		}
		BaseInventoryStorageComponent storage = storageUI.GetCurrentNavigationStorage();
		return GC_CatalogueTransfer.Insert(entry, m_Player, this, storage, -1, false);
	}

	//------------------------------------------------------------------------------------------------
	override void OnMenuClose()
	{
		GC_RestoreGearCharacter(true);
		if (GC_GearSession.IsAdmin(m_Player))
			GC_GearSession.Close();
#ifdef WORKBENCH
		GC_WorkbenchItemBrowser.OnInventoryClosed(m_Player);
#endif
		GC_ReleaseFilesButton();
		GC_ReleaseRoleGear();
		GC_ReleaseCatalogue();
		super.OnMenuClose();
	}
}
