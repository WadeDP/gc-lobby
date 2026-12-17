//! Switching faction changes visibility only. Apply commits one atomic draft.
class GC_LobbyParametersComponent : SCR_ScriptedWidgetComponent
{
	protected static const ResourceName ROW_LAYOUT = "{6A4D000000000008}UI/layouts/Briefing/Lobby_Briefing_Parameter_Row.layout";
	protected static const ResourceName SIDE_LAYOUT = "{6A4B000000000001}UI/layouts/Briefing/Lobby_Briefing_Title_Row.layout";
	protected Widget m_wSides;
	protected ScrollLayoutWidget m_wScroll;
	protected TextWidget m_wPermission;
	protected ref array<GC_BriefingTitleRowComponent> m_aSides = {};
	protected ref array<string> m_aKeys = {};
	protected string m_sSelected;
	protected Widget m_wRows;
	protected TextWidget m_wStatus;
	protected ref GC_CountdownAudio m_LockAudio = new GC_CountdownAudio();
	protected TextWidget m_wLock;
	protected SCR_ButtonBaseComponent m_ApplyButton;
	protected SCR_ButtonBaseComponent m_RevertButton;
	protected GC_LobbyManager m_LobbyManager;
	protected GC_LobbyPlayerController m_Controller;
	protected ref array<GC_BriefingParameterRowComponent> m_aRows = {};
	protected Faction m_ViewerFaction;
	protected bool m_bViewerAdmin;
	protected bool m_bShowMission;
	protected ref array<int> m_aChanges = {};
	protected int m_iBaseRevision;
	protected bool m_bDirty;
	protected bool m_bStale;
	protected bool m_bSubmitting;
	protected int m_iAcceptedRevision = -1;
	protected int m_iInitializeAttempts;

	//------------------------------------------------------------------------------------------------
	override void HandlerAttached(Widget w)
	{
		super.HandlerAttached(w);
		m_wSides = w.FindAnyWidget("ParametersSides");
		m_wPermission = TextWidget.Cast(w.FindAnyWidget("ParametersPermission"));
		m_wScroll = ScrollLayoutWidget.Cast(w.FindAnyWidget("ScenarioParametersScroll"));
		m_wRows = w.FindAnyWidget("ScenarioParametersRows");
		m_wStatus = TextWidget.Cast(w.FindAnyWidget("ScenarioParametersStatus"));
		m_wLock = TextWidget.Cast(w.FindAnyWidget("ParametersLock"));
		m_ApplyButton = SCR_ButtonBaseComponent.Cast(w.FindAnyWidget("ScenarioParametersApply").FindHandler(SCR_ButtonBaseComponent));
		m_RevertButton = SCR_ButtonBaseComponent.Cast(w.FindAnyWidget("ScenarioParametersRevert").FindHandler(SCR_ButtonBaseComponent));
		m_ApplyButton.m_OnClicked.Insert(OnApplyClicked);
		m_RevertButton.m_OnClicked.Insert(OnRevertClicked);
		m_LobbyManager = GC_LobbyManager.GetManager();
		if (m_LobbyManager)
			m_LobbyManager.m_OnScenarioParametersChanged.Insert(OnParametersChanged);
		GetGame().GetCallqueue().CallLater(InitializeView, 0);
	}

	//------------------------------------------------------------------------------------------------
	override void HandlerDeattached(Widget w)
	{
		GetGame().GetCallqueue().Remove(InitializeView);
		GetGame().GetCallqueue().Remove(UpdateAccess);
		if (m_Controller)
			m_Controller.m_OnScenarioParameterResult.Remove(OnSubmissionResult);
		if (m_LobbyManager)
			m_LobbyManager.m_OnScenarioParametersChanged.Remove(OnParametersChanged);
		if (m_ApplyButton)
			m_ApplyButton.m_OnClicked.Remove(OnApplyClicked);
		if (m_RevertButton)
			m_RevertButton.m_OnClicked.Remove(OnRevertClicked);
		ClearRows();
		super.HandlerDeattached(w);
	}

	//------------------------------------------------------------------------------------------------
	protected void InitializeView()
	{
		m_Controller = GC_LobbyPlayerController.Cast(GetGame().GetPlayerController());
		if (!m_Controller || !m_LobbyManager || !m_LobbyManager.IsScenarioParameterCatalogValid())
		{
			m_iInitializeAttempts++;
			if (m_iInitializeAttempts < 20)
				GetGame().GetCallqueue().CallLater(InitializeView, 250);
			else
				SetStatus("Parameters unavailable.");
			return;
		}
		if (!m_LobbyManager.HasScenarioParameters())
			return;
		m_Controller.m_OnScenarioParameterResult.Insert(OnSubmissionResult);
		RefreshViewer();
		GetGame().GetCallqueue().CallLater(UpdateAccess, 500, true);
	}

	//------------------------------------------------------------------------------------------------
	protected void RefreshViewer()
	{
		int playerId = m_Controller.GetPlayerId();
		m_ViewerFaction = m_LobbyManager.GetPlayerFaction(playerId);
		m_bViewerAdmin = SCR_Global.IsAdmin(playerId);
		m_bShowMission = m_LobbyManager.CanManageMissionParameters(playerId);
		m_sSelected = "";
		if (m_ViewerFaction)
			m_sSelected = m_ViewerFaction.GetFactionKey();
		m_Controller.RequestParameterView();
		LoadCurrentValues();
	}

	//------------------------------------------------------------------------------------------------
	protected void ClearRows()
	{
		foreach (GC_BriefingParameterRowComponent row : m_aRows)
		{
			if (!row)
				continue;
			row.m_OnChanged.Remove(OnRowChanged);
			if (row.GetWidgetRoot())
				row.GetWidgetRoot().RemoveFromHierarchy();
		}
		m_aRows.Clear();
		foreach (GC_BriefingTitleRowComponent side : m_aSides)
		{
			if (!side)
				continue;
			side.m_OnClicked.Remove(OnSideClicked);
			if (side.GetRootWidget())
				side.GetRootWidget().RemoveFromHierarchy();
		}
		m_aSides.Clear();
		m_aKeys.Clear();
	}

	//------------------------------------------------------------------------------------------------
	protected void OnSideClicked(SCR_ButtonBaseComponent button)
	{
		int index = m_aSides.Find(GC_BriefingTitleRowComponent.Cast(button));
		if (index < 0 || m_sSelected == m_aKeys[index])
			return;
		// One draft may span factions, but cannot combine faction and mission changes.
		if ((m_bDirty || m_bSubmitting) && m_sSelected.IsEmpty() != m_aKeys[index].IsEmpty())
		{
			SetStatus("Apply or revert before changing scope");
			return;
		}
		m_sSelected = m_aKeys[index];
		ShowSelectedSide();
		m_wScroll.SetSliderPos(0, 0);
		UpdateAccess();
	}

	//------------------------------------------------------------------------------------------------
	protected void ShowSelectedSide()
	{
		foreach (int index, GC_BriefingTitleRowComponent side : m_aSides)
			side.SetSelected(m_aKeys[index] == m_sSelected);
		foreach (GC_BriefingParameterRowComponent row : m_aRows)
			row.GetWidgetRoot().SetVisible(row.GetFactionKey() == m_sSelected);
	}

	//------------------------------------------------------------------------------------------------
	protected void LoadCurrentValues()
	{
		ClearRows();
		m_bDirty = false;
		m_bStale = false;
		m_iBaseRevision = m_LobbyManager.GetScenarioParameterRevision();
		if (!m_wRows)
			return;
		m_aChanges.Clear();
		GC_LobbyParameterCatalog catalog = m_LobbyManager.GetScenarioParameterCatalog();
		foreach (int index, GC_LobbyParameterDefinition definition : catalog.GetDefinitions())
		{
			if (definition.IsAdminOnly() && !m_bShowMission)
				continue;
			if (!m_bViewerAdmin && !definition.IsVisibleToFaction(m_ViewerFaction))
				continue;

			string key = definition.GetOwnerFactionKey();
			if (!m_aKeys.Contains(key))
			{
				Faction faction = null;
				if (!definition.IsAdminOnly())
				{
					faction = GetGame().GetFactionManager().GetFactionByKey(key);
					if (!faction)
						continue;
				}
				Widget tab = GetGame().GetWorkspace().CreateWidgets(SIDE_LAYOUT, m_wSides);
				tab.SetName("ParameterSide" + key);
				GC_BriefingTitleRowComponent side = GC_BriefingTitleRowComponent.Cast(tab.FindHandler(GC_BriefingTitleRowComponent));
				side.SetParameterFaction(faction);
				side.m_OnClicked.Insert(OnSideClicked);
				m_aSides.Insert(side);
				m_aKeys.Insert(key);
			}
			Widget root = GetGame().GetWorkspace().CreateWidgets(ROW_LAYOUT, m_wRows);
			GC_BriefingParameterRowComponent row = GC_BriefingParameterRowComponent.Cast(root.FindHandler(GC_BriefingParameterRowComponent));
			row.Configure(definition, catalog.FindValue(index), false, index);
			row.m_OnChanged.Insert(OnRowChanged);
			m_aRows.Insert(row);
		}
		if (!m_aKeys.Contains(m_sSelected) && !m_aKeys.IsEmpty())
			m_sSelected = m_aKeys[0];
		ShowSelectedSide();
		SetStatus("");
		if (m_aRows.IsEmpty())
			SetStatus("No visible parameters");
		UpdateAccess();
	}

	//------------------------------------------------------------------------------------------------
	//! Updates permissions without rebuilding rows or discarding a focused draft.
	protected void UpdateAccess()
	{
		if (!m_Controller || !m_LobbyManager || GC_LobbyManager.GetManager() != m_LobbyManager)
			return;
		int playerId = m_Controller.GetPlayerId();
		if (m_bShowMission != m_LobbyManager.CanManageMissionParameters(playerId)
			|| m_ViewerFaction != m_LobbyManager.GetPlayerFaction(playerId) || m_bViewerAdmin != SCR_Global.IsAdmin(playerId))
		{
			RefreshViewer();
			return;
		}
		int editable;
		bool selectedEditable;
		foreach (GC_BriefingParameterRowComponent row : m_aRows)
		{
			bool allowed = !m_bSubmitting && !m_bStale && m_LobbyManager.CanModifyScenarioParameter(playerId, row.GetDefinitionIndex());
			if (row.IsEditable() != allowed)
				row.SetEditable(allowed);
			if (allowed)
			{
				editable++;
				if (row.GetFactionKey() == m_sSelected)
					selectedEditable = true;
			}
		}
		bool missionSelected = m_bShowMission && m_sSelected.IsEmpty();
		int remaining = m_LobbyManager.GC_GetParameterLockRemaining();
		if (missionSelected)
			remaining = -1;
		string lockText = "Pre-briefing";
		if (remaining > 0)
			lockText = string.Format("CO lock in %1:%2", remaining / 60, (remaining % 60).ToString(2));
		else if (remaining == 0)
			lockText = "Locked · admins only";
		else if (remaining == -2)
			lockText = "Synchronizing deadline…";
		if (m_LobbyManager.GetLobbyPhase() == SCR_EGameModeState.POSTGAME)
			lockText = "Mission ended";
		if (missionSelected)
			lockText = "Locks at match start";
		m_wLock.SetText(lockText);
		if (!missionSelected && m_LobbyManager.GetLobbyPhase() == SCR_EGameModeState.BRIEFING)
			m_LockAudio.Update(m_wLock, remaining);
		else
			m_LockAudio.Reset();
		if (remaining > 0 && remaining <= 30)
			m_wLock.SetColor(GC_LobbyPalette.Selection(255));
		else
			m_wLock.SetColor(Color.FromRGBA(220, 220, 220, 255));
		string permission = "VIEW ONLY";
		if (selectedEditable)
		{
			permission = "COMMANDING OFFICER";
			if (missionSelected)
				permission = "MISSION ADMIN";
			else if (m_bViewerAdmin)
				permission = "ADMIN OVERRIDE";
		}
		m_wPermission.SetText(permission);
		bool showActions = selectedEditable || m_bDirty || m_bSubmitting;
		m_ApplyButton.GetRootWidget().SetVisible(showActions);
		m_RevertButton.GetRootWidget().SetVisible(showActions);
		m_ApplyButton.SetEnabled(editable > 0 && m_bDirty && !m_bSubmitting && !m_bStale);
		m_RevertButton.SetEnabled((m_bDirty || m_bStale) && !m_bSubmitting);
	}

	//------------------------------------------------------------------------------------------------
	protected void SetStatus(string text)
	{
		if (m_wStatus)
			m_wStatus.SetText(text);
	}

	//------------------------------------------------------------------------------------------------
	protected void OnRowChanged(GC_BriefingParameterRowComponent row)
	{
		if (!row || !row.IsEditable())
			return;
		int index = row.GetDefinitionIndex();
		bool changed = !GC_LobbyParameterCatalog.AreValuesEqual(row.BuildValue(), m_LobbyManager.GetScenarioParameterCatalog().FindValue(index));
		row.SetDraft(changed);
		m_aChanges.RemoveItem(index);
		if (changed)
			m_aChanges.Insert(index);
		m_bDirty = !m_aChanges.IsEmpty();
		SetStatus("");
		if (m_bDirty)
			SetStatus("Unsaved changes");
		UpdateAccess();
	}

	//------------------------------------------------------------------------------------------------
	protected void OnRevertClicked(SCR_ButtonBaseComponent button)
	{
		if (!m_bSubmitting)
			LoadCurrentValues();
	}

	//------------------------------------------------------------------------------------------------
	protected void OnParametersChanged(int revision)
	{
		if (m_bSubmitting)
		{
			if (m_iAcceptedRevision >= 0 && revision >= m_iAcceptedRevision)
				CompleteSubmission();
			return;
		}
		if (revision != m_iBaseRevision && m_bDirty)
		{
			m_bStale = true;
			SetStatus("New values available · Revert to refresh");
			UpdateAccess();
		}
		else if (!m_bDirty)
			LoadCurrentValues();
	}

	//------------------------------------------------------------------------------------------------
	protected void OnSubmissionResult(bool accepted, int revision)
	{
		if (!m_bSubmitting)
			return;
		if (accepted)
		{
			m_iAcceptedRevision = revision;
			if (m_LobbyManager.GetScenarioParameterRevision() >= revision)
				CompleteSubmission();
			return;
		}
		m_bSubmitting = false;
		m_bStale = revision != m_iBaseRevision;
		SetStatus("Not applied · Check values or access");
		UpdateAccess();
	}

	//------------------------------------------------------------------------------------------------
	protected void CompleteSubmission()
	{
		m_bSubmitting = false;
		m_iAcceptedRevision = -1;
		LoadCurrentValues();
		SetStatus("Applied");
	}

	//------------------------------------------------------------------------------------------------
	protected void OnApplyClicked(SCR_ButtonBaseComponent button)
	{
		if (!m_Controller || !m_bDirty || m_bStale || m_bSubmitting)
			return;
		array<ref GC_LobbyParameterValue> values = {};
		foreach (GC_BriefingParameterRowComponent row : m_aRows)
		{
			if (!m_aChanges.Contains(row.GetDefinitionIndex()))
				continue;

			GC_LobbyParameterValue draft = row.BuildValue();
			if (!draft || !row.IsEditable())
			{
				SetStatus("Check value or access");
				return;
			}
			values.Insert(draft);
		}
		m_bSubmitting = true;
		m_iAcceptedRevision = -1;
		SetStatus("Applying…");
		UpdateAccess();
		m_Controller.RequestApplyScenarioParameters(m_iBaseRevision, values);
	}
}
