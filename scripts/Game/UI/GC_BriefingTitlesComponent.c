class GC_BriefingTitlesComponent : SCR_ScriptedWidgetComponent
{
    protected static const ResourceName TITLE_ROW_LAYOUT = "{6A4B000000000001}UI/layouts/Briefing/Lobby_Briefing_Title_Row.layout";
    protected static const float BOTTOM_MARGIN = 14;
    protected static const float FIT_PADDING = 2;
	protected static const int LAYOUT_SETTLE_DELAY_MS = 50;

    ref ScriptInvoker<GC_BriefingTitleRowComponent> m_OnTitleSelected = new ScriptInvoker<GC_BriefingTitleRowComponent>();

    protected ref array<GC_BriefingTitleRowComponent> m_aRows = {};
    protected int m_iSelectedBriefingOrder = -1;
    protected SizeLayoutWidget m_wViewportSize;
    protected ScrollLayoutWidget m_wScroll;
    protected GC_BriefingScrollComponent m_ScrollComponent;
    protected Widget m_wBriefingView;
    protected Widget m_wBriefingEntryRows;

    override void HandlerAttached(Widget w)
    {
        super.HandlerAttached(w);

        RegisterRow("BriefingTitleRow01");
        RegisterRow("BriefingTitleRow02");
        RegisterRow("BriefingTitleRow03");
        RegisterRow("BriefingTitleRow04");
        m_wBriefingEntryRows = w.FindAnyWidget("BriefingEntryRows");

        m_wScroll = ScrollLayoutWidget.Cast(w.GetParent());
        if (m_wScroll)
        {
            m_wViewportSize = SizeLayoutWidget.Cast(m_wScroll.GetParent());
            m_ScrollComponent = GC_BriefingScrollComponent.Cast(
                m_wScroll.FindHandler(GC_BriefingScrollComponent));
        }

        m_wBriefingView = w;
        while (m_wBriefingView && m_wBriefingView.GetName() != "BriefingView")
            m_wBriefingView = m_wBriefingView.GetParent();
        ScheduleLayoutRefresh();
    }

    override void HandlerDeattached(Widget w)
    {
        GetGame().GetCallqueue().Remove(UpdateViewportHeight);
        for (int i = 0; i < m_aRows.Count(); i++)
        {
            if (m_aRows[i])
                m_aRows[i].m_OnClicked.Remove(OnRowClicked);
        }

        m_aRows.Clear();
        m_wViewportSize = null;
        m_wScroll = null;
        m_ScrollComponent = null;
        m_wBriefingView = null;
        m_wBriefingEntryRows = null;
        super.HandlerDeattached(w);
    }

    protected void RegisterRow(string rowName)
    {
        Widget rowRoot = m_wRoot.FindAnyWidget(rowName);
        if (!rowRoot)
            return;

        GC_BriefingTitleRowComponent row =
            GC_BriefingTitleRowComponent.Cast(rowRoot.FindHandler(GC_BriefingTitleRowComponent));
        if (!row)
            return;

        RegisterRowComponent(row);
    }

    protected void RegisterRowComponent(GC_BriefingTitleRowComponent row)
    {
        if (!row || m_aRows.Contains(row))
            return;

        m_aRows.Insert(row);
        row.m_OnClicked.Insert(OnRowClicked);
    }

    protected void EnsureRowCapacity(int requiredCount)
    {
        WorkspaceWidget workspace = GetGame().GetWorkspace();
        if (!workspace || !m_wBriefingEntryRows)
            return;

        while (m_aRows.Count() < requiredCount)
        {
            Widget rowRoot = workspace.CreateWidgets(TITLE_ROW_LAYOUT, m_wBriefingEntryRows);
            if (!rowRoot)
                return;

            GC_BriefingTitleRowComponent row = GC_BriefingTitleRowComponent.Cast(
                rowRoot.FindHandler(GC_BriefingTitleRowComponent));
            if (!row)
            {
                rowRoot.RemoveFromHierarchy();
                return;
            }

            RegisterRowComponent(row);
        }
    }

    protected void ScheduleLayoutRefresh()
    {
        GetGame().GetCallqueue().Remove(UpdateViewportHeight);
		// Read dimensions after the view's width/height change reaches layout.
        GetGame().GetCallqueue().CallLater(UpdateViewportHeight, LAYOUT_SETTLE_DELAY_MS);
    }

    // The first map layout can still be in unscaled units. Use its measured scale
    // until the workspace applies DPI, then let the normal layout refresh verify it.
    void LayoutOnOpen()
    {
        SizeLayoutWidget view = SizeLayoutWidget.Cast(m_wBriefingView);
        if (!view || view.GetHeightOverride() <= 0)
            return;

        float width, height;
        view.GetScreenSize(width, height);
        if (height > 0)
            FitViewport(height / view.GetHeightOverride());
    }

    protected void UpdateViewportHeight()
    {
        FitViewport(GetGame().GetWorkspace().DPIScale(1));
    }

    protected void FitViewport(float scale)
    {
        if (!m_wRoot || !m_wScroll || !m_wViewportSize || !m_wBriefingView)
            return;

        float contentWidth;
        float contentHeight;
        float indexX;
        float indexY;
        float viewWidth;
        float viewHeight;
        float scrollX;
        float scrollY;
        m_wRoot.GetScreenSize(contentWidth, contentHeight);
        // The map centers the index. Its temporary one-pixel viewport must
        // not count the space above the index as part of the header.
        Widget indexPanel = m_wBriefingView.FindAnyWidget("BriefingIndexPanel");
        if (!indexPanel)
            return;
        indexPanel.GetScreenPos(indexX, indexY);
        m_wBriefingView.GetScreenSize(viewWidth, viewHeight);
        m_wScroll.GetScreenPos(scrollX, scrollY);

        float maxViewportHeight = (viewHeight - (scrollY - indexY)) / scale - BOTTOM_MARGIN;
        if (maxViewportHeight < 1)
            return;

        // Leave a rounding allowance only when the full list fits.
        float viewportHeight = contentHeight / scale;
        if (viewportHeight <= maxViewportHeight)
            viewportHeight += FIT_PADDING;
        else
            viewportHeight = maxViewportHeight;

        m_wViewportSize.SetHeightOverride(viewportHeight);
        if (m_ScrollComponent)
            m_ScrollComponent.RefreshOverflow();
    }

    protected void OnRowClicked(SCR_ButtonBaseComponent baseButton)
    {
        GC_BriefingTitleRowComponent selectedRow = GC_BriefingTitleRowComponent.Cast(baseButton);
        if (!selectedRow)
            return;

        bool clearSelection = selectedRow.IsSelected();
        if (clearSelection)
            m_iSelectedBriefingOrder = -1;
        else
            m_iSelectedBriefingOrder = selectedRow.GetBriefingOrder();

        for (int i = 0; i < m_aRows.Count(); i++)
            m_aRows[i].SetSelected(!clearSelection && m_aRows[i] == selectedRow);

        m_OnTitleSelected.Invoke(selectedRow);
    }

	//------------------------------------------------------------------------------------------------
	int GetSelectedOrder()
	{
		return m_iSelectedBriefingOrder;
	}

	//------------------------------------------------------------------------------------------------
	void RestoreOrder(int order)
	{
		// ConfigureBriefings validates this against the current audience.
		m_iSelectedBriefingOrder = order;
	}

    void ClearSelection()
    {
        m_iSelectedBriefingOrder = -1;
        for (int i = 0; i < m_aRows.Count(); i++)
        {
            if (m_aRows[i])
                m_aRows[i].SetSelected(false);
        }
    }

    void RefreshLayout()
    {
        ScheduleLayoutRefresh();
    }

    //! Applies the current local audience-filtered snapshot, adding reusable rows as needed.
    GC_BriefingTitleRowComponent ConfigureBriefings(array<ref GC_Briefing> briefings)
    {
        GC_BriefingTitleRowComponent selectedRow;

        if (briefings)
            EnsureRowCapacity(briefings.Count());

        for (int index = 0; index < m_aRows.Count(); index++)
        {
            GC_BriefingTitleRowComponent row = m_aRows[index];
            if (!row)
                continue;

            if (briefings && index < briefings.Count())
            {
                row.SetBriefingData(briefings[index]);
                if (m_iSelectedBriefingOrder >= 0 && row.GetBriefingOrder() == m_iSelectedBriefingOrder)
                    selectedRow = row;
            }
            else
            {
                row.ClearBriefingData();
            }
        }

        if (!selectedRow && m_iSelectedBriefingOrder >= 0)
        {
            // The selected briefing was hidden, removed, or became unavailable
            // to this faction. Keep the document closed until the player chooses.
            m_iSelectedBriefingOrder = -1;
        }

        for (int rowIndex = 0; rowIndex < m_aRows.Count(); rowIndex++)
            m_aRows[rowIndex].SetSelected(m_aRows[rowIndex] == selectedRow);

        ScheduleLayoutRefresh();

        return selectedRow;
    }
}
