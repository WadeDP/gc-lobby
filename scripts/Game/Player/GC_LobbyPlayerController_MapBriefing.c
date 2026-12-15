//! The local GC Lobby controller owns the briefing drawer for the gameplay map.
modded class GC_LobbyPlayerController
{
	protected Widget m_wGC_MapBriefing;
	protected bool m_bGC_MapBriefingPinned;
	protected int m_iGC_MapTab = GC_BriefingViewComponent.TAB_NONE;
	protected GC_BriefingViewComponent m_GC_MapBriefingView;
	protected Widget m_wGC_VerticalTools;
	protected Widget m_wGC_HorizontalTools;
	protected Widget m_wGC_ToolMenu;
	protected static const float GC_TOOL_MENU_LIFT = 24;
	bool m_bGC_BriefingHidden;
	protected static const ResourceName GC_MAP_BRIEFING_LAYOUT = "{9D73A4B260E918C5}UI/layouts/Briefing/Lobby_Map_Briefing.layout";

	//------------------------------------------------------------------------------------------------
	protected void GC_OpenMapBriefing(MapConfiguration config)
	{
		if (m_wGC_MapBriefing || !config || config.MapEntityMode != EMapEntityMode.FULLSCREEN || !config.RootWidgetRef)
			return;
		if (GetGame().GetPlayerController() != this || !GC_LobbyGameMode.GetGameMode())
			return;

		GC_LayoutMapTools(config.RootWidgetRef);
		m_wGC_MapBriefing = GetGame().GetWorkspace().CreateWidgets(GC_MAP_BRIEFING_LAYOUT, config.RootWidgetRef);
		GC_SlideOutComponent drawer = GC_GetMapBriefingDrawer();
		if (!drawer)
			return;

		drawer.SetInitialPosition(m_bGC_MapBriefingPinned);
		Widget view = m_wGC_MapBriefing.FindAnyWidget("BriefingView");
		if (view)
			m_GC_MapBriefingView = GC_BriefingViewComponent.Cast(view.FindHandler(GC_BriefingViewComponent));
		if (m_bGC_MapBriefingPinned && m_GC_MapBriefingView)
			m_GC_MapBriefingView.RestoreTab(m_iGC_MapTab);

		config.RootWidgetRef.Update();
		Widget index = m_wGC_MapBriefing.FindAnyWidget("BriefingTitles");
		if (index)
		{
			GC_BriefingTitlesComponent titles = GC_BriefingTitlesComponent.Cast(index.FindHandler(GC_BriefingTitlesComponent));
			if (titles)
				titles.LayoutOnOpen();
		}
	}

	//------------------------------------------------------------------------------------------------
	//! The native menu already anchors top left. Supply its button parent before
	//! SCR_MapToolMenuUI registers entries, leaving populated or custom bars alone.
	protected void GC_LayoutMapTools(Widget root)
	{
		Widget menu = root.FindAnyWidget("ToolMenu");
		if (!menu || m_wGC_HorizontalTools)
			return;

		VerticalLayoutWidget column = VerticalLayoutWidget.Cast(menu.FindAnyWidget("ToolMenuHoriz"));
		if (!column || column.GetChildren() || !column.IsVisible() || !FrameWidget.Cast(column.GetParent()))
			return;

		m_wGC_HorizontalTools = GetGame().GetWorkspace().CreateWidget(
			WidgetType.HorizontalLayoutWidgetTypeID, column.GetFlags(), Color.White, 0, column.GetParent());
		if (!m_wGC_HorizontalTools)
			return;

		m_wGC_VerticalTools = column;
		column.SetName("GC_OriginalToolColumn");
		column.SetVisible(false);
		m_wGC_HorizontalTools.SetName("ToolMenuHoriz");
		FrameSlot.SetSizeToContent(m_wGC_HorizontalTools, true);

		// Raise only the button row. The journal shares its parent container.
		if (HorizontalLayoutWidget.Cast(menu.GetParent()))
		{
			float left, top, right, bottom;
			LayoutSlot.GetPadding(menu, left, top, right, bottom);
			if (top == 0)
			{
				m_wGC_ToolMenu = menu;
				LayoutSlot.SetPadding(menu, left, -GC_TOOL_MENU_LIFT, right, bottom);
			}
		}
	}

	//------------------------------------------------------------------------------------------------
	protected GC_SlideOutComponent GC_GetMapBriefingDrawer()
	{
		if (!m_wGC_MapBriefing)
			return null;

		return GC_SlideOutComponent.Cast(m_wGC_MapBriefing.FindHandler(GC_SlideOutComponent));
	}

	//------------------------------------------------------------------------------------------------
	bool GC_IsPointerOverMapBriefing(int mouseX, int mouseY)
	{
		if (!GC_LobbyGameMode.GetGameMode() || !m_wGC_MapBriefing)
			return false;

		GC_SlideOutComponent drawer = GC_GetMapBriefingDrawer();
		return drawer && drawer.ContainsPointer(mouseX, mouseY);
	}

	//------------------------------------------------------------------------------------------------
	protected void GC_CloseMapBriefing()
	{
		// Hover can temporarily expand the drawer without changing the player's choice.
		GC_SlideOutComponent drawer = GC_GetMapBriefingDrawer();
		if (drawer)
		{
			m_bGC_MapBriefingPinned = drawer.IsPinned();
			m_iGC_MapTab = GC_BriefingViewComponent.TAB_NONE;
			if (m_bGC_MapBriefingPinned && m_GC_MapBriefingView)
				m_iGC_MapTab = m_GC_MapBriefingView.GetSelectedTab();
		}
		m_GC_MapBriefingView = null;
		if (m_wGC_ToolMenu && HorizontalLayoutWidget.Cast(m_wGC_ToolMenu.GetParent()))
		{
			float left, top, right, bottom;
			LayoutSlot.GetPadding(m_wGC_ToolMenu, left, top, right, bottom);
			if (top == -GC_TOOL_MENU_LIFT)
				LayoutSlot.SetPadding(m_wGC_ToolMenu, left, 0, right, bottom);
		}
		m_wGC_ToolMenu = null;
		if (m_wGC_HorizontalTools)
			m_wGC_HorizontalTools.RemoveFromHierarchy();
		if (m_wGC_VerticalTools && m_wGC_VerticalTools.GetName() == "GC_OriginalToolColumn")
		{
			m_wGC_VerticalTools.SetName("ToolMenuHoriz");
			m_wGC_VerticalTools.SetVisible(true);
		}
		m_wGC_HorizontalTools = null;
		m_wGC_VerticalTools = null;
		if (m_wGC_MapBriefing)
			m_wGC_MapBriefing.RemoveFromHierarchy();
		m_wGC_MapBriefing = null;
	}

	//------------------------------------------------------------------------------------------------
	override void ShutdownLobbyPresentation()
	{
		GC_CloseMapBriefing();
		super.ShutdownLobbyPresentation();
	}
}
