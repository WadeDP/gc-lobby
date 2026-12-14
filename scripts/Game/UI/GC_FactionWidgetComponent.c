class GC_FactionWidgetComponent : SCR_ScriptedWidgetComponent
{
	static string GetLobbyFactionName(Faction faction)
	{
		UIInfo info = faction.GetUIInfo();
		if (info)
			return WidgetManager.Translate(info.GetName());
		return WidgetManager.Translate(faction.GetFactionName());
	}

	protected FactionKey m_FactionKey;
	protected GC_LobbyManager m_LobbyManager;

	//------------------------------------------------------------------------------------------------
	override void HandlerAttached(Widget w)
	{
		super.HandlerAttached(w);

		if (SCR_Global.IsEditMode())
			return;

		m_LobbyManager = GC_LobbyManager.GetManager();
		if (!m_LobbyManager)
			return;

		m_LobbyManager.m_OnFactionRulesChanged.Insert(OnBalanceChanged);
		m_LobbyManager.m_OnFactionReadinessChanged.Insert(OnBalanceChanged);
		m_LobbyManager.m_OnLobbyPhaseChanged.Insert(OnPhaseChanged);
		m_LobbyManager.m_OnPlayerConnected.Insert(OnBalanceChanged);
		m_LobbyManager.m_OnPlayerDisconnected.Insert(OnBalanceChanged);
		m_LobbyManager.m_OnRegistryReset.Insert(OnBalanceChanged);
		m_LobbyManager.m_OnFactionPresentationChanged.Insert(OnFactionUpdated);
		m_LobbyManager.m_OnFactionTopologyChanged.Insert(OnFactionUpdated);
		Refresh();
	}

	//------------------------------------------------------------------------------------------------
	override void HandlerDeattached(Widget w)
	{
		if (m_LobbyManager)
		{
			m_LobbyManager.m_OnFactionRulesChanged.Remove(OnBalanceChanged);
			m_LobbyManager.m_OnFactionReadinessChanged.Remove(OnBalanceChanged);
			m_LobbyManager.m_OnLobbyPhaseChanged.Remove(OnPhaseChanged);
			m_LobbyManager.m_OnPlayerConnected.Remove(OnBalanceChanged);
			m_LobbyManager.m_OnPlayerDisconnected.Remove(OnBalanceChanged);
			m_LobbyManager.m_OnRegistryReset.Remove(OnBalanceChanged);
			m_LobbyManager.m_OnFactionPresentationChanged.Remove(OnFactionUpdated);
			m_LobbyManager.m_OnFactionTopologyChanged.Remove(OnFactionUpdated);
		}

		GetGame().GetCallqueue().Remove(Refresh);
		m_LobbyManager = null;
		super.HandlerDeattached(w);
	}

	//------------------------------------------------------------------------------------------------
	//! Assigns the faction represented by this runtime-created card.
	void SetFactionKey(FactionKey factionKey)
	{
		if (m_FactionKey == factionKey)
			return;

		m_FactionKey = factionKey;
		Refresh();
	}

	//------------------------------------------------------------------------------------------------
	FactionKey GetFactionKey()
	{
		return m_FactionKey;
	}

	//------------------------------------------------------------------------------------------------
	protected void OnFactionUpdated(Faction faction)
	{
		Refresh();
	}

	//------------------------------------------------------------------------------------------------
	protected void OnPhaseChanged(SCR_EGameModeState phase)
	{
		Refresh();
	}

	//------------------------------------------------------------------------------------------------
	protected void OnBalanceChanged(int value)
	{
		// Native disconnect cleanup can finish after its event is dispatched.
		GetGame().GetCallqueue().Remove(Refresh);
		GetGame().GetCallqueue().CallLater(Refresh, 0);
	}

	//------------------------------------------------------------------------------------------------
	protected void Refresh()
	{
		if (!m_LobbyManager || m_LobbyManager != GC_LobbyManager.GetManager())
			return;

		TextWidget text = TextWidget.Cast(m_wRoot.FindAnyWidget("Text"));
		TextWidget counter = TextWidget.Cast(m_wRoot.FindAnyWidget("Counter"));
		ImageWidget flag = ImageWidget.Cast(m_wRoot.FindAnyWidget("Flag"));
		Faction faction = m_LobbyManager.GetRegisteredFaction(m_FactionKey);
		m_wRoot.FindAnyWidget("SlotReadyOverlay").SetVisible(faction && m_LobbyManager.GetLobbyPhase() == SCR_EGameModeState.SLOTTING
			&& m_LobbyManager.IsFactionReady(m_FactionKey));
		if (!faction)
		{
			if (text)
				text.SetText("");

			if (counter)
				counter.SetText("");

			if (flag)
				flag.SetOpacity(0);

			return;
		}

		UIInfo factionUIInfo = faction.GetUIInfo();
		if (text)
			text.SetText(GetLobbyFactionName(faction));

		if (counter)
		{
			int currentCount, limit;
			if (!GetDisplayCounts(m_LobbyManager, m_FactionKey, currentCount, limit))
				counter.SetText("Locked");
			else
				counter.SetTextFormat("%1 / %2", currentCount, limit);
		}

		if (flag)
		{
			if (factionUIInfo && factionUIInfo.GetIconPath() != string.Empty)
			{
				flag.LoadImageTexture(0, factionUIInfo.GetIconPath());
				flag.SetOpacity(1);
			}
			else
			{
				flag.SetOpacity(0);
			}
		}

		ImageWidget color = ImageWidget.Cast(m_wRoot.FindAnyWidget("Color"));
		if (color)
		{
			Color factionColor = faction.GetFactionColor();
			SCR_Faction scrFaction = SCR_Faction.Cast(faction);
			if (scrFaction)
				factionColor = scrFaction.GetOutlineFactionColor();

			color.SetColor(factionColor);
		}
	}

	//------------------------------------------------------------------------------------------------
	//! The card and its walkthrough share the mission's displayed capacity.
	static bool GetDisplayCounts(GC_LobbyManager manager, FactionKey key, out int players, out int limit)
	{
		players = manager.GetFactionPlayerCount(key);
		int unlocked = manager.GetFactionSlotCount(key, false);
		limit = manager.GetFactionBalanceQuota(key);
		if (limit < 0)
			limit = unlocked;
		return unlocked > 0;
	}
}
