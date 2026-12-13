//! The local GC Lobby controller owns the briefing drawer for the gameplay map.
modded class GC_LobbyPlayerController
{
	protected Widget m_wGC_MapBriefing;
	protected bool m_bGC_MapBriefingPinned;
	bool m_bGC_BriefingHidden;
	protected static const ResourceName GC_MAP_BRIEFING_LAYOUT = "{9D73A4B260E918C5}UI/layouts/Briefing/Lobby_Map_Briefing.layout";

	//------------------------------------------------------------------------------------------------
	protected void GC_OpenMapBriefing(MapConfiguration config)
	{
		if (m_wGC_MapBriefing || !config || config.MapEntityMode != EMapEntityMode.FULLSCREEN || !config.RootWidgetRef)
			return;
		if (GetGame().GetPlayerController() != this || !GC_LobbyGameMode.GetGameMode())
			return;

		m_wGC_MapBriefing = GetGame().GetWorkspace().CreateWidgets(GC_MAP_BRIEFING_LAYOUT, config.RootWidgetRef);
		GC_SlideOutComponent drawer = GC_GetMapBriefingDrawer();
		if (!drawer)
			return;

		drawer.SetInitialPosition(m_bGC_MapBriefingPinned);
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
			m_bGC_MapBriefingPinned = drawer.IsPinned();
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
