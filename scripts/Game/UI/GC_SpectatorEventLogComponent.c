//! Fixed personal history and a live spectator combat feed.
class GC_SpectatorEventLogComponent : SCR_ScriptedWidgetComponent
{
	protected GC_LobbyPlayerController m_Controller;
	protected bool m_bActive;
	protected bool m_bMapOpen;
	protected bool m_bEveryone = true;
	protected bool m_bFocused;
	protected bool m_bHeaderPressed;
	protected bool m_bHeaderDragged;
	protected vector m_vPressPosition;
	protected vector m_vPanelPosition;
	protected static const float DRAG_THRESHOLD = 5;
	protected ref array<string> m_aRows = {};
	protected ref map<ResourceName, string> m_mItemNames = new map<ResourceName, string>();
	protected ref map<SCR_ButtonBaseComponent, int> m_mRows = new map<SCR_ButtonBaseComponent, int>();
	ref ScriptInvoker m_OnClose = new ScriptInvoker();

	//------------------------------------------------------------------------------------------------
	override void HandlerAttached(Widget w)
	{
		super.HandlerAttached(w);
		m_Controller = GC_LobbyPlayerController.Cast(GetGame().GetPlayerController());
		Bind("EventYou", "MY EVENTS");
		Bind("EventPlayer", "FOCUS");
		Bind("EventEveryone", "EVERYONE");
		Bind("EventClose", "");
		InputManager input = GetGame().GetInputManager();
		if (input)
		{
			input.AddActionListener("MouseLeft", EActionTrigger.DOWN, BeginHeaderDrag);
			input.AddActionListener("MouseLeft", EActionTrigger.UP, EndHeaderDrag);
		}
		if (m_Controller)
		{
			m_Controller.m_OnGC_SpectatorEvents.Insert(OnRows);
			m_Controller.m_OnGC_SpectatorFocus.Insert(OnFocusChanged);
		}
	}

	//------------------------------------------------------------------------------------------------
	protected void BeginHeaderDrag()
	{
		if (!m_bActive || !m_wRoot.IsVisibleInHierarchy() || !HasAccess())
			return;

		CancelHeaderDrag();
		int x, y;
		WidgetManager.GetMousePos(x, y);
		float left, top, closeX, closeY, width, height;
		m_wRoot.GetScreenPos(left, top);
		Widget close = m_wRoot.FindAnyWidget("EventClose");
		close.GetScreenPos(closeX, closeY);
		close.GetScreenSize(width, height);
		if (x < left || x >= closeX || y < top || y >= closeY + height)
			return;

		m_bHeaderPressed = true;
		m_vPressPosition = Vector(x, y, 0);
		m_vPanelPosition = FrameSlot.GetPos(m_wRoot);
	}

	//------------------------------------------------------------------------------------------------
	void UpdateHeaderDrag()
	{
		if (!m_bHeaderPressed)
			return;

		int x, y;
		WidgetManager.GetMousePos(x, y);
		WorkspaceWidget workspace = GetGame().GetWorkspace();
		float dx = workspace.DPIUnscale(x - m_vPressPosition[0]);
		float dy = workspace.DPIUnscale(y - m_vPressPosition[1]);
		if (!m_bHeaderDragged && dx * dx + dy * dy < DRAG_THRESHOLD * DRAG_THRESHOLD)
			return;

		m_bHeaderDragged = true;
		// The panel's anchor and alignment are both bottom left.
		float width, height;
		m_wRoot.GetParent().GetScreenSize(width, height);
		float travelX = Math.Max(0, workspace.DPIUnscale(width) - FrameSlot.GetSizeX(m_wRoot));
		float travelY = Math.Max(0, workspace.DPIUnscale(height) - FrameSlot.GetSizeY(m_wRoot));
		FrameSlot.SetPos(m_wRoot, Math.Clamp(m_vPanelPosition[0] + dx, 0, travelX), Math.Clamp(m_vPanelPosition[1] + dy, -travelY, 0));
	}

	//------------------------------------------------------------------------------------------------
	protected void EndHeaderDrag()
	{
		if (!m_bHeaderPressed)
			return;

		UpdateHeaderDrag();
		m_bHeaderPressed = false;
		// Native tab clicks can be delivered after the release in the same frame.
		if (m_bHeaderDragged)
			GetGame().GetCallqueue().CallLater(CancelHeaderDrag, 0);
	}

	//------------------------------------------------------------------------------------------------
	protected void CancelHeaderDrag()
	{
		GetGame().GetCallqueue().Remove(CancelHeaderDrag);
		m_bHeaderPressed = false;
		m_bHeaderDragged = false;
	}

	//------------------------------------------------------------------------------------------------
	protected void OnFocusChanged()
	{
		if (m_Controller.GC_GetFocusedPlayer() > 0)
			return;
		m_wRoot.FindAnyWidget("EventPlayer").SetVisible(false);
		if (!m_bFocused)
			return;
		m_bFocused = false;
		m_bEveryone = true;
		if (m_bActive)
			ShowTab();
	}

	//------------------------------------------------------------------------------------------------
	void ShowFocusedPlayer()
	{
		m_bFocused = true;
		m_bEveryone = false;
		ShowTab();
	}

	protected void Bind(string name, string label)
	{
		SCR_ButtonTextComponent button = SCR_ButtonTextComponent.GetButtonText(name, m_wRoot);
		button.SetText(label);
		if (name == "EventClose")
			button.GetTextWidget().SetVisible(false);
		button.m_OnClicked.Insert(OnAction);
	}

	//------------------------------------------------------------------------------------------------
	void SetMapOpen(bool open)
	{
		m_bMapOpen = open;
		if (open)
			CancelHeaderDrag();
		m_wRoot.SetVisible(m_bActive && !open);
	}

	//------------------------------------------------------------------------------------------------
	void SetActive(bool active)
	{
		if (!active)
			CancelHeaderDrag();
		m_wRoot.SetVisible(active && !m_bMapOpen);
		if (m_bActive == active)
			return;
		m_bActive = active;
		GetGame().GetCallqueue().Remove(Poll);
		if (active)
		{
			ShowTab();
			GetGame().GetCallqueue().CallLater(Poll, 1000, true);
		}
	}

	//------------------------------------------------------------------------------------------------
	protected bool HasAccess()
	{
		return m_Controller && GC_LobbyGameMode.GetGameMode() && m_Controller.GetLobbyPlayerState() == GC_ELobbyPlayerState.SPECTATOR;
	}

	//------------------------------------------------------------------------------------------------
	protected void SelectTab(string name, bool selected)
	{
		SCR_ButtonTextComponent.GetButtonText(name, m_wRoot).SetToggled(selected, false, false);
		m_wRoot.FindAnyWidget(name).FindAnyWidget("Accent").SetVisible(selected);
	}

	//------------------------------------------------------------------------------------------------
	protected void ShowTab()
	{
		ScrollLayoutWidget.Cast(m_wRoot.FindAnyWidget("EventScroll")).SetSliderPos(0, 0);
		SelectTab("EventYou", !m_bEveryone && !m_bFocused);
		SelectTab("EventEveryone", m_bEveryone && !m_bFocused);
		SelectTab("EventPlayer", m_bFocused);
		int focused;
		if (m_Controller)
			focused = m_Controller.GC_GetFocusedPlayer();
		m_wRoot.FindAnyWidget("EventPlayer").SetVisible(focused > 0);
		if (focused > 0)
		{
			string playerName = GetGame().GetPlayerManager().GetPlayerName(focused);
			if (playerName.IsEmpty())
				playerName = "FOCUS";
			SCR_ButtonTextComponent.GetButtonText("EventPlayer", m_wRoot).SetText(playerName);
		}
		if (HasAccess() && !m_bFocused)
			m_Controller.GC_EnsureSpectatorEvents(m_bEveryone);
		RefreshRows();
	}

	//------------------------------------------------------------------------------------------------
	//! Local pagination only. Everyone updates arrive from the controller cache.
	protected void Poll()
	{
		if (!HasAccess())
		{
			SetActive(false);
			ClearRows();
			return;
		}
		if (!m_bFocused && (m_bEveryone || m_Controller.GC_GetPersonalEventNext() <= 0))
			return;
		float x, y;
		ScrollLayoutWidget.Cast(m_wRoot.FindAnyWidget("EventScroll")).GetSliderPos(x, y);
		if (y >= 0.9)
		{
			if (m_bFocused)
				m_Controller.GC_LoadFocusedEventPage();
			else
				m_Controller.GC_LoadPersonalEventPage();
		}
	}

	//------------------------------------------------------------------------------------------------
	protected void OnAction(SCR_ButtonBaseComponent button)
	{
		if (!m_bActive || !HasAccess())
			return;
		if (m_bHeaderDragged)
		{
			Widget accent = button.GetRootWidget().FindAnyWidget("Accent");
			if (accent)
				button.SetToggled(accent.IsVisible(), false, false);
			return;
		}
		string name = button.GetRootWidget().GetName();
		if (name == "EventClose")
		{
			m_OnClose.Invoke();
			return;
		}
		bool everyone = name == "EventEveryone";
		bool focused = name == "EventPlayer";
		if (m_bEveryone == everyone && m_bFocused == focused)
		{
			button.SetToggled(true, false, false);
			return;
		}
		m_bEveryone = everyone;
		m_bFocused = focused;
		ShowTab();
	}

	//------------------------------------------------------------------------------------------------
	protected void OnRows(bool everyone)
	{
		if (m_bActive && HasAccess() && (m_bFocused || everyone == m_bEveryone))
			RefreshRows();
	}

	//------------------------------------------------------------------------------------------------
	protected void RefreshRows()
	{
		if (!HasAccess())
			return;
		array<string> rows = m_Controller.GC_GetCachedSpectatorEvents(m_bEveryone);
		if (m_bFocused)
		{
			rows = m_Controller.GC_GetFocusEvents();
			SetStatus(m_Controller.GC_GetFocusEventStatus());
		}
		else
			SetStatus(m_Controller.GC_GetSpectatorEventStatus(m_bEveryone));
		bool same = rows.Count() == m_aRows.Count();
		for (int i; same && i < rows.Count(); i++)
			same = rows[i] == m_aRows[i];
		if (same)
			return;
		float scrollX, scrollY;
		ScrollLayoutWidget scroll = ScrollLayoutWidget.Cast(m_wRoot.FindAnyWidget("EventScroll"));
		scroll.GetSliderPosPixels(scrollX, scrollY);
		ClearRows();
		m_aRows.Copy(rows);
		AppendRows(0);
		if (!m_bEveryone || m_bFocused)
			scroll.SetSliderPosPixels(scrollX, scrollY);
	}

	//------------------------------------------------------------------------------------------------
	protected void AppendRows(int first)
	{
		Widget parent = m_wRoot.FindAnyWidget("EventRows");
		for (int i = first; i < m_aRows.Count(); i += GC_ESpectatorEventField.COUNT)
		{
			Widget row = GetGame().GetWorkspace().CreateWidgets("{D378A10029000002}UI/layouts/Spectator/Lobby_Spectator_Event_Row.layout", parent);
			row.SetName("SpectatorEvent_" + m_aRows[i]);
			SCR_ButtonBaseComponent button = SCR_ButtonBaseComponent.Cast(row.FindHandler(SCR_ButtonBaseComponent));
			button.m_OnClicked.Insert(OnRow);
			m_mRows.Set(button, i);
			string time = m_aRows[i + GC_ESpectatorEventField.TIME];
			TextWidget.Cast(row.FindAnyWidget("EventTime")).SetText(time);
			if (time.Length() > 5)
				FrameSlot.SetPosX(row.FindAnyWidget("EventClock"), -111);
			ImageWidget icon = ImageWidget.Cast(row.FindAnyWidget("EventIcon"));
			string kind = m_aRows[i + GC_ESpectatorEventField.KIND];
			if (kind == "damage")
			{
				icon.LoadImageFromSet(0, "{6A56000000000007}UI/Textures/Icons/Lobby_Spectator_Atlas_x64.imageset", "LobbySpectatorWounded");
				FrameSlot.SetOffsets(icon, 7, -23, -53, -23);
			}
			else
				icon.LoadImageFromSet(0, "{2EFEA2AF1F38E7F0}UI/Textures/Icons/icons_wrapperUI-64.imageset", kind);
			TextWidget headline = TextWidget.Cast(row.FindAnyWidget("EventSummary"));
			headline.SetText(m_aRows[i + GC_ESpectatorEventField.HEADLINE]);
			if (m_aRows[i + GC_ESpectatorEventField.METRICS].IsEmpty())
				FrameSlot.SetPosY(headline, 23);
			TextWidget.Cast(row.FindAnyWidget("EventInfo")).SetText(m_aRows[i + GC_ESpectatorEventField.METRICS]);
		}
	}

	//------------------------------------------------------------------------------------------------
	string GetEventTooltip(Widget row)
	{
		int index;
		SCR_ButtonBaseComponent button = SCR_ButtonBaseComponent.Cast(row.FindHandler(SCR_ButtonBaseComponent));
		if (m_bHeaderDragged || !m_bActive || !HasAccess() || !m_mRows.Find(button, index))
			return string.Empty;

		string text = GetEventItemName(m_aRows[index + GC_ESpectatorEventField.ITEM]);
		string detail = m_aRows[index + GC_ESpectatorEventField.DETAIL];
		if (!text.IsEmpty() && !detail.IsEmpty())
		{
			if (detail.Length() > 24 || detail.Contains("\n"))
				text += "\n";
			else
				text += "   ·   ";
		}
		text += detail;
		if (!text.IsEmpty())
			text += "\n";
		text += "Session time   " + m_aRows[index + GC_ESpectatorEventField.TIME];
		if (m_aRows[index + GC_ESpectatorEventField.POSITION].IsEmpty())
			text += "\nLocation unavailable";
		return text;
	}

	//------------------------------------------------------------------------------------------------
	//! Resolve only hovered items, using the viewer's language and the prefab at the time of the hit.
	protected string GetEventItemName(ResourceName item)
	{
		if (item.IsEmpty())
			return string.Empty;

		string label;
		if (m_mItemNames.Find(item, label))
			return label;

		Resource resource = Resource.Load(item);
		if (!resource || !resource.IsValid())
			return string.Empty;

		IEntitySource source = SCR_BaseContainerTools.FindEntitySource(resource);
		IEntityComponentSource inventory = SCR_ComponentHelper.GetInventoryItemComponentSource(source);
		if (inventory)
		{
			SCR_ItemAttributeCollection attributes = SCR_ComponentHelper.GetInventoryItemInfo(inventory);
			if (attributes && attributes.GetUIInfo())
				label = WidgetManager.Translate(attributes.GetUIInfo().GetName()).Trim();
		}
		IEntityComponentSource weapon = SCR_ComponentHelper.GetWeaponComponentSource(source);
		if (weapon)
		{
			WeaponUIInfo info = SCR_ComponentHelper.GetWeaponComponentInfo(weapon);
			if (info && (label.IsEmpty() || label.StartsWith("#")))
				label = WidgetManager.Translate(info.GetName()).Trim();
			if (GrenadeUIInfo.Cast(info))
			{
				string lower = label;
				lower.ToLower();
				if (label.IsEmpty() || label.StartsWith("#"))
					label = "Grenade";
				else if (!lower.Contains("grenade"))
					label += " grenade";
			}
		}
		if (label.StartsWith("#"))
			label = string.Empty;
		if (m_mItemNames.Count() < 256)
			m_mItemNames.Set(item, label);
		return label;
	}

	//------------------------------------------------------------------------------------------------
	protected void OnRow(SCR_ButtonBaseComponent button)
	{
		int index;
		if (!m_bActive || !HasAccess() || !m_mRows.Find(button, index))
			return;
		if (m_aRows[index + GC_ESpectatorEventField.POSITION].IsEmpty())
		{
			ShowJumpError("Location unavailable");
			return;
		}
		GC_SpectatorManualCamera camera = GC_SpectatorManualCamera.Cast(GetGame().GetCameraManager().CurrentCamera());
		if (!camera || !camera.TeleportToWorldPosition(m_aRows[index + GC_ESpectatorEventField.POSITION].ToVector(), true))
			ShowJumpError("Camera unavailable");
		else
			SetStatus("");
	}

	//------------------------------------------------------------------------------------------------
	protected void ShowJumpError(string text)
	{
		SetStatus(text);
		FrameSlot.SetPosY(m_wRoot.FindAnyWidget("EventStatus"), 50);
		FrameSlot.SetOffsets(m_wRoot.FindAnyWidget("EventScroll"), 0, 94, 0, 0);
		GetGame().GetCallqueue().CallLater(SetStatus, 2400, false, "");
	}

	//------------------------------------------------------------------------------------------------
	protected void SetStatus(string text)
	{
		GetGame().GetCallqueue().Remove(SetStatus);
		FrameSlot.SetOffsets(m_wRoot.FindAnyWidget("EventScroll"), 0, 50, 0, 0);
		TextWidget status = TextWidget.Cast(m_wRoot.FindAnyWidget("EventStatus"));
		FrameSlot.SetPosY(status, 180);
		status.SetText(text);
		status.SetVisible(!text.IsEmpty());
	}

	//------------------------------------------------------------------------------------------------
	protected void ClearRows()
	{
		foreach (SCR_ButtonBaseComponent button, int index : m_mRows)
			button.m_OnClicked.Remove(OnRow);
		m_mRows.Clear();
		m_aRows.Clear();
		Widget parent = m_wRoot.FindAnyWidget("EventRows");
		while (parent.GetChildren())
			parent.GetChildren().RemoveFromHierarchy();
	}

	//------------------------------------------------------------------------------------------------
	override void HandlerDeattached(Widget w)
	{
		CancelHeaderDrag();
		InputManager input = GetGame().GetInputManager();
		if (input)
		{
			input.RemoveActionListener("MouseLeft", EActionTrigger.DOWN, BeginHeaderDrag);
			input.RemoveActionListener("MouseLeft", EActionTrigger.UP, EndHeaderDrag);
		}
		m_bActive = false;
		GetGame().GetCallqueue().Remove(SetStatus);
		GetGame().GetCallqueue().Remove(Poll);
		if (m_Controller)
		{
			m_Controller.m_OnGC_SpectatorEvents.Remove(OnRows);
			m_Controller.m_OnGC_SpectatorFocus.Remove(OnFocusChanged);
		}
		super.HandlerDeattached(w);
	}
}
