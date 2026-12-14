enum GC_GuideRole
{
	NONE,
	COMMANDER,
	LEADER,
	TEAM_LEADER,
	MEMBER,
	RIFLEMAN_ICON,
	RIFLEMAN
}

class GC_FactionListComponent : SCR_ScriptedWidgetComponent
{
    protected static const ResourceName FACTION_CARD_LAYOUT = "{BF292F3C1D6C5FB5}UI/layouts/Factions/Lobby_Faction.layout";

    protected Widget m_wContent;
    protected GC_LobbyManager m_LobbyManager;
    protected ref map<FactionKey, Widget> m_mFactionCards = new map<FactionKey, Widget>();
    protected FactionKey m_SelectedFactionKey;

    ref ScriptInvoker<FactionKey> m_OnFactionSelected = new ScriptInvoker<FactionKey>();

    override void HandlerAttached(Widget w)
    {
        super.HandlerAttached(w);

        if (SCR_Global.IsEditMode())
            return;

        m_wContent = m_wRoot.FindAnyWidget("FactionContent");
        m_LobbyManager = GC_LobbyManager.GetManager();
        if (!m_wContent || !m_LobbyManager)
            return;

        m_LobbyManager.m_OnFactionTopologyChanged.Insert(OnFactionUpdated);
		m_LobbyManager.m_OnRegistryReset.Insert(OnRegistryReset);
        Refresh();
    }

    override void HandlerDeattached(Widget w)
    {
        if (m_LobbyManager)
        {
            m_LobbyManager.m_OnFactionTopologyChanged.Remove(OnFactionUpdated);
			m_LobbyManager.m_OnRegistryReset.Remove(OnRegistryReset);
		}

        ClearCards();
        m_LobbyManager = null;
        m_wContent = null;
        super.HandlerDeattached(w);
    }

    //! Rebuilds the presentation from the lobby manager's authoritative faction index.
    void Refresh()
    {
        if (!m_LobbyManager || !m_wContent)
            return;

        array<Faction> factions = m_LobbyManager.GetRegisteredFactions();
        FactionKey previousSelection = m_SelectedFactionKey;

        ClearCards();

        bool selectionStillExists;
        foreach (Faction faction : factions)
        {
            if (faction && faction.GetFactionKey() == previousSelection)
                selectionStillExists = true;
        }

        m_SelectedFactionKey = string.Empty;
        foreach (Faction faction : factions)
        {
            if (!faction)
                continue;

			FactionKey factionKey = faction.GetFactionKey();
			EnsureFactionCard(factionKey);

            if (selectionStillExists && factionKey == previousSelection)
                m_SelectedFactionKey = factionKey;
        }

        UpdateSelectionVisuals();
    }

    FactionKey GetSelectedFactionKey()
    {
        return m_SelectedFactionKey;
    }

    //! Selects a faction and optionally notifies the owning menu of the user action.
    void SetSelectedFaction(FactionKey factionKey, bool invokeAction = true)
    {
        if (!FindFaction(factionKey))
            return;

        if (m_SelectedFactionKey == factionKey)
            return;

        m_SelectedFactionKey = factionKey;
        UpdateSelectionVisuals();

        if (invokeAction)
            m_OnFactionSelected.Invoke(factionKey);
    }

    protected void OnFactionUpdated(Faction faction)
    {
		if (!faction)
		{
			ReconcileFactionCards();
			return;
		}

		FactionKey factionKey = faction.GetFactionKey();
		if (m_LobbyManager.GetRegisteredFaction(factionKey))
			EnsureFactionCard(factionKey);
		else
			RemoveFactionCard(factionKey);
		UpdateSelectionVisuals();
    }

	protected void ReconcileFactionCards()
	{
		array<FactionKey> desiredKeys = {};
		foreach (Faction faction : m_LobbyManager.GetRegisteredFactions())
		{
			if (!faction)
				continue;
			FactionKey factionKey = faction.GetFactionKey();
			desiredKeys.Insert(factionKey);
			EnsureFactionCard(factionKey);
		}

		array<FactionKey> removedKeys = {};
		foreach (FactionKey existingKey, Widget card : m_mFactionCards)
		{
			if (!desiredKeys.Contains(existingKey))
				removedKeys.Insert(existingKey);
		}
		foreach (FactionKey removedKey : removedKeys)
			RemoveFactionCard(removedKey);
		UpdateSelectionVisuals();
	}

	protected void OnRegistryReset(int revision)
	{
		Refresh();
	}

    protected void OnFactionButtonClicked(SCR_ButtonBaseComponent baseButton)
    {
        GC_FactionButtonComponent button = GC_FactionButtonComponent.Cast(baseButton);
        if (!button)
            return;

        SetSelectedFaction(button.GetFactionKey());
		// Only explicit clicks count, including confirmation of the default card.
		GC_LobbyPlayerController player = GC_LobbyPlayerController.Cast(GetGame().GetPlayerController());
		if (player && m_SelectedFactionKey == button.GetFactionKey())
			player.GC_NoticeFactionChoice();
    }

    protected bool FindFaction(FactionKey factionKey)
    {
        if (!m_LobbyManager)
            return false;

        return m_LobbyManager.GetRegisteredFaction(factionKey) != null;
    }

    protected void UpdateSelectionVisuals()
    {
		foreach (FactionKey factionKey, Widget card : m_mFactionCards)
        {
            if (!card)
                continue;

            GC_FactionButtonComponent button = GC_FactionButtonComponent.Cast(card.FindHandler(GC_FactionButtonComponent));
            if (button)
			{
                button.SetFactionSelected(button.GetFactionKey() == m_SelectedFactionKey);
				button.SetFactionInteractable(true);
			}
        }
    }

	protected void EnsureFactionCard(FactionKey factionKey)
	{
		if (factionKey.IsEmpty() || m_mFactionCards.Contains(factionKey))
			return;

		Widget card = GetGame().GetWorkspace().CreateWidgets(FACTION_CARD_LAYOUT, m_wContent);
		if (!card)
			return;

		GC_FactionWidgetComponent factionWidget = GC_FactionWidgetComponent.Cast(card.FindHandler(GC_FactionWidgetComponent));
		if (factionWidget)
			factionWidget.SetFactionKey(factionKey);

		GC_FactionButtonComponent button = GC_FactionButtonComponent.Cast(card.FindHandler(GC_FactionButtonComponent));
		if (button)
		{
			button.SetFactionKey(factionKey);
			button.m_OnClicked.Insert(OnFactionButtonClicked);
		}

		m_mFactionCards.Set(factionKey, card);
	}

	protected void RemoveFactionCard(FactionKey factionKey)
	{
		Widget card;
		if (!m_mFactionCards.Find(factionKey, card))
			return;

		GC_FactionButtonComponent button;
		if (card)
			button = GC_FactionButtonComponent.Cast(card.FindHandler(GC_FactionButtonComponent));
		if (button)
			button.m_OnClicked.Remove(OnFactionButtonClicked);
		if (card)
			card.RemoveFromHierarchy();
		m_mFactionCards.Remove(factionKey);

		if (m_SelectedFactionKey == factionKey)
		{
			m_SelectedFactionKey = string.Empty;
			m_OnFactionSelected.Invoke(m_SelectedFactionKey);
		}
	}

    protected void ClearCards()
    {
		foreach (FactionKey factionKey, Widget card : m_mFactionCards)
        {
            if (!card)
                continue;

            GC_FactionButtonComponent button = GC_FactionButtonComponent.Cast(card.FindHandler(GC_FactionButtonComponent));
            if (button)
                button.m_OnClicked.Remove(OnFactionButtonClicked);

            card.RemoveFromHierarchy();
        }

		m_mFactionCards.Clear();
    }

	// Cache only authored display metadata. Claims and permissions always come from the roster.
	protected ref map<ResourceName, GC_GuideRole> m_GuideRoles = new map<ResourceName, GC_GuideRole>();

	protected GC_GuideRole GuideRole(GC_Slot slot, GC_Slot commander)
	{
		if (slot == commander)
			return GC_GuideRole.COMMANDER;
		if (slot.GetGroupSlotIndex() == 0)
			return GC_GuideRole.LEADER;

		ResourceName prefab = slot.GetAuthoredPrefab();
		GC_GuideRole role;
		if (m_GuideRoles.Find(prefab, role))
			return role;

		role = GC_GuideRole.MEMBER;
		SCR_UIInfo info;
		if (!prefab.IsEmpty())
			info = GC_Slot.GetPrefabRoleInfo(prefab);
		if (info)
		{
			string icon = info.GetIconSetName();
			if (icon.IsEmpty())
				icon = FilePath.StripExtension(FilePath.StripPath(info.GetIconPath()));
			switch (icon)
			{
				case "EditableEntity_Character_Rifleman":
					// Several specialist loadouts share the plain rifleman icon.
					role = GC_GuideRole.RIFLEMAN_ICON;
					if (info.GetName() == "#AR-Role_Rifleman")
						role = GC_GuideRole.RIFLEMAN;
					break;
				case "EditableEntity_Character_Leader_Team":
					role = GC_GuideRole.TEAM_LEADER;
					break;
				case "EditableEntity_Character_Leader":
				case "EditableEntity_Character_Leader_Squad":
				case "EditableEntity_Character_Officer":
				case "EditableEntity_Character_SquadLeaderALT":
					role = GC_GuideRole.LEADER;
					break;
			}
		}
		m_GuideRoles.Set(prefab, role);
		return role;
	}

	protected GC_Slot BestGuideSlot(FactionKey key, int playerId, inout GC_GuideRole best)
	{
		int players, limit;
		if (!GC_FactionWidgetComponent.GetDisplayCounts(m_LobbyManager, key, players, limit) || players >= limit)
			return null;

		GC_Slot result;
		GC_Slot commander = m_LobbyManager.GetFactionCommanderSlot(key);
		foreach (SCR_AIGroup group : m_LobbyManager.GetGroupsForFaction(key))
		{
			foreach (GC_Slot slot : m_LobbyManager.GetSlotsForGroup(group))
			{
				if (!slot || slot.GetState() != GC_SlotState.FREE || slot.HasClaim() || slot.IsAdminLocked() || slot.IsAwaitingInitialJoin())
					continue;
				GC_GuideRole role = GuideRole(slot, commander);
				if (role <= best || !m_LobbyManager.CanPlayerRequestSlot(playerId, slot))
					continue;
				best = role;
				result = slot;
				if (role == GC_GuideRole.RIFLEMAN)
					return result;
			}
		}
		return result;
	}

	//! Keep this faction when possible, but never suggest leadership over an available member slot.
	GC_Slot FindGuideSlot(int playerId, out FactionKey available)
	{
		GC_GuideRole best = GC_GuideRole.NONE;
		available = m_SelectedFactionKey;
		GC_Slot result = BestGuideSlot(available, playerId, best);
		foreach (FactionKey key, Widget card : m_mFactionCards)
		{
			if (best >= GC_GuideRole.MEMBER)
				break;
			if (!card || key == m_SelectedFactionKey)
				continue;
			GC_Slot candidate = BestGuideSlot(key, playerId, best);
			if (candidate)
			{
				result = candidate;
				available = key;
			}
		}
		return result;
	}

	void ShowGuideFaction(FactionKey key)
	{
		SetSelectedFaction(key);
		Widget card = m_mFactionCards.Get(key);
		ScrollLayoutWidget scroll = ScrollLayoutWidget.Cast(m_wContent.GetParent());
		RevealGuideItem(scroll, card);
	}

	static void RevealGuideItem(ScrollLayoutWidget scroll, Widget card)
	{
		if (!scroll || !card)
			return;
		float x, y, w, h, vx, vy, vw, vh, sx, sy;
		card.GetScreenPos(x, y);
		card.GetScreenSize(w, h);
		scroll.GetScreenPos(vx, vy);
		scroll.GetScreenSize(vw, vh);
		if (vh <= 0 || (y >= vy && y + h <= vy + vh))
			return;
		scroll.GetSliderPosPixels(sx, sy);
		scroll.SetSliderPosPixels(sx, Math.Max(0, sy + y - vy - (vh - h) * 0.5));
	}

	//------------------------------------------------------------------------------------------------
	Widget FindGuideCounter(FactionKey key)
	{
		Widget card = m_mFactionCards.Get(key);
		if (!card)
			return null;
		Widget counter = card.FindAnyWidget("Counter");
		if (!counter)
			return null;
		float x, top, width, height, cx, cy, cw, ch;
		m_wRoot.GetScreenPos(x, top);
		m_wRoot.GetScreenSize(width, height);
		counter.GetScreenPos(cx, cy);
		counter.GetScreenSize(cw, ch);
		if (ch > 0 && cy >= top && cy + ch <= top + height)
			return counter;
		return null;
	}
}
