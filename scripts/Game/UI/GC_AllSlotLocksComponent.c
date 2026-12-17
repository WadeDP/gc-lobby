//! Slotting toolbar. Command and admin permissions are independent.
class GC_AllSlotLocksComponent : SCR_ScriptedWidgetComponent
{
	protected GC_LobbyManager m_Manager;
	protected GC_LobbyPlayerController m_Controller;
	protected SCR_ButtonTextComponent m_Button;
	protected Widget m_wAdminControls;
	protected ImageWidget m_Icon;
	protected SCR_ButtonTextComponent m_RatioButton;
	protected ImageWidget m_RatioIcon;
	protected TextWidget m_Status;
	protected int m_iPending = -1;
	protected bool m_bLockRequested;
	protected Widget m_wCommanderControls;
	protected SCR_ButtonTextComponent m_ReadyButton;
	protected ImageWidget m_ReadyIcon;
	protected FactionKey m_sCommandKey;
	protected int m_iCommandSlot;
	protected int m_iReadyRevision;
	protected bool m_bReady;

	//------------------------------------------------------------------------------------------------
	override void HandlerAttached(Widget w)
	{
		super.HandlerAttached(w);
		if (SCR_Global.IsEditMode())
			return;
		m_Manager = GC_LobbyManager.GetManager();
		m_Button = SCR_ButtonTextComponent.GetButtonText("AllSlotLocksButton", w);
		m_wAdminControls = w.FindAnyWidget("SlotAdminControls");
		m_Icon = ImageWidget.Cast(w.FindAnyWidget("AllSlotLocksImage"));
		m_RatioButton = SCR_ButtonTextComponent.GetButtonText("FactionRatioButton", w);
		m_RatioIcon = ImageWidget.Cast(w.FindAnyWidget("FactionRatioImage"));
		m_Status = TextWidget.Cast(w.FindAnyWidget("AllSlotLocksStatus"));
		m_wCommanderControls = w.FindAnyWidget("SlotCommanderControls");
		m_ReadyButton = SCR_ButtonTextComponent.GetButtonText("SlotReadyButton", w);
		m_ReadyIcon = ImageWidget.Cast(w.FindAnyWidget("SlotReadyImage"));
		m_ReadyButton.m_OnClicked.Insert(OnReadyClicked);
		m_Button.m_OnClicked.Insert(OnClicked);
		m_RatioButton.m_OnClicked.Insert(OnClicked);
		if (m_Manager)
		{
			m_Manager.m_OnSlotPresentationChanged.Insert(OnSlotChanged);
			m_Manager.m_OnRegistryReset.Insert(OnRegistryChanged);
			m_Manager.m_OnFactionTopologyChanged.Insert(OnTopologyChanged);
			m_Manager.m_OnPlayerRoleChanged.Insert(OnRegistryChanged);
			m_Manager.m_OnFactionRulesChanged.Insert(OnRegistryChanged);
			m_Manager.m_OnFactionReadinessChanged.Insert(OnRegistryChanged);
			m_Manager.m_OnPlayerAffiliationChanged.Insert(OnRegistryChanged);
			m_Manager.m_OnLobbyPhaseChanged.Insert(OnPhaseChanged);
		}
		Refresh();
	}

	//------------------------------------------------------------------------------------------------
	// The roster can open before the local controller arrives on reconnect.
	void BindLocalController(GC_LobbyPlayerController controller)
	{
		if (controller && controller == m_Controller)
			return;
		if (m_Controller)
		{
			m_Controller.m_OnAdminGroupLockResult.Remove(OnResult);
			m_Controller.m_OnAdminFactionRulesResult.Remove(OnResult);
			m_Controller.m_OnFactionReadinessResult.Remove(OnReadyResult);
		}
		m_Controller = controller;
		m_iPending = -1;
		if (!controller)
			return;
		m_Status.SetText("");
		controller.m_OnAdminGroupLockResult.Insert(OnResult);
		controller.m_OnAdminFactionRulesResult.Insert(OnResult);
		controller.m_OnFactionReadinessResult.Insert(OnReadyResult);
		Refresh();
	}

	//------------------------------------------------------------------------------------------------
	protected bool HasAccess()
	{
		return m_Manager && m_Manager == GC_LobbyManager.GetManager() && m_Controller
			&& m_Controller == GetGame().GetPlayerController() && GC_AdminSession.HasAccess(m_Controller);
	}

	//------------------------------------------------------------------------------------------------
	protected void RefreshCommander()
	{
		m_sCommandKey = string.Empty;
		if (m_Manager && m_Manager == GC_LobbyManager.GetManager() && m_Controller
			&& m_Manager.GetLobbyPhase() == SCR_EGameModeState.SLOTTING)
		{
			int playerId = m_Controller.GetPlayerId();
			Faction faction = m_Manager.GetPlayerFaction(playerId);
			if (playerId > 0 && faction && m_Manager.GetFactionCommanderPlayerId(faction.GetFactionKey()) == playerId)
				m_sCommandKey = faction.GetFactionKey();
		}

		m_wCommanderControls.SetVisible(!m_sCommandKey.IsEmpty());
		if (m_sCommandKey.IsEmpty())
			return;

		m_iCommandSlot = m_Manager.GetFactionCommanderSlot(m_sCommandKey).GetID();
		m_iReadyRevision = m_Manager.GetFactionReadinessRevision();
		m_bReady = m_Manager.IsFactionReady(m_sCommandKey);
		m_ReadyButton.SetEnabled(!m_Controller.IsFactionReadinessPending());
		m_ReadyIcon.SetColor(Color.White);
		if (m_bReady)
			m_ReadyIcon.SetColor(Color.FromRGBA(126, 218, 139, 255));
	}

	//------------------------------------------------------------------------------------------------
	protected void OnReadyClicked(SCR_ButtonBaseComponent button)
	{
		if (!m_Manager || m_Manager != GC_LobbyManager.GetManager() || !m_Controller || m_sCommandKey.IsEmpty()
			|| m_Controller != GetGame().GetPlayerController() || m_Manager.GetLobbyPhase() != SCR_EGameModeState.SLOTTING
			|| m_Manager.GetFactionCommanderPlayerId(m_sCommandKey) != m_Controller.GetPlayerId())
			return;

		m_Controller.RequestFactionReadiness(m_sCommandKey, m_iCommandSlot, m_iReadyRevision, !m_bReady, SCR_EGameModeState.SLOTTING);
	}

	//------------------------------------------------------------------------------------------------
	protected void OnReadyResult(string error)
	{
		RefreshCommander();
		if (!error.IsEmpty() && !m_sCommandKey.IsEmpty())
			GC_LobbyPlayerController.ShowLocalFrameworkMessage("Ready up", error);
	}

	//------------------------------------------------------------------------------------------------
	protected void Refresh()
	{
		RefreshCommander();
		bool access = HasAccess();
		m_wAdminControls.SetVisible(access);
		m_Button.SetEnabled(access && m_iPending < 0 && !m_Manager.GetSlots().IsEmpty());
		m_RatioButton.SetEnabled(access && m_iPending < 0 && m_Manager.GetLobbyPhase() != SCR_EGameModeState.POSTGAME);
		m_Status.SetVisible(access && !m_Status.GetText().IsEmpty());
		if (!access)
			return;

		bool enforceRatio = m_Manager.IsFactionBalanceEnforced();
		// The icon conveys the rule state; the button highlights only interaction.
		if (enforceRatio)
		{
			m_RatioIcon.SetColor(Color.FromInt(Color.WHITE));
			m_RatioIcon.ClearFlags(WidgetFlags.FLIPU);
		}
		else
		{
			m_RatioIcon.SetColor(Color.FromInt(Color.RED));
			m_RatioIcon.SetFlags(WidgetFlags.FLIPU);
		}
		if (m_iPending >= 0)
		{
			m_Status.SetText("Waiting for server...");
			m_Status.SetVisible(true);
			return;
		}

		bool hasEmptySlot;
		m_bLockRequested = true;
		foreach (GC_Slot slot : m_Manager.GetSlots())
		{
			if (!slot.CanAdminLock())
				continue;
			hasEmptySlot = true;
			if (slot.IsAdminLocked())
			{
				m_bLockRequested = false;
				break;
			}
		}
		m_Button.SetEnabled(hasEmptySlot);
		if (m_bLockRequested)
			m_Icon.LoadImageFromSet(0, "{2EFEA2AF1F38E7F0}UI/Textures/Icons/icons_wrapperUI-64.imageset", "server-unlocked");
		else
			m_Icon.LoadImageFromSet(0, "{2EFEA2AF1F38E7F0}UI/Textures/Icons/icons_wrapperUI-64.imageset", "server-locked");
	}

	//------------------------------------------------------------------------------------------------
	protected void OnClicked(SCR_ButtonBaseComponent button)
	{
		if (!HasAccess() || m_iPending >= 0 || !button.GetRootWidget().IsEnabled())
			return;
		// Send the displayed direction, never a server-side toggle that can invert on retry.
		m_iPending = m_Controller.ReserveAdminPlayerToolRequest();
		m_Status.SetText("");
		Refresh();
		if (button == m_RatioButton)
		{
			// Preserve faction-lock policy; the displayed revision prevents stale overwrites.
			m_Controller.RequestAdminFactionRules(m_Manager.GetFactionRulesRevision(),
				m_Manager.GetFactionLockOverride(), !m_Manager.IsFactionBalanceEnforced(), m_iPending);
		}
		else
			m_Controller.RequestAdminGroupLock(RplId.Invalid(), m_bLockRequested, m_iPending);
	}

	//------------------------------------------------------------------------------------------------
	protected void OnResult(int requestId, string outcome)
	{
		if (requestId != m_iPending)
			return;
		m_iPending = -1;
		m_Status.SetText("");
		if (outcome != "applied")
			m_Status.SetText(GC_AdminActionResultText.Get(outcome));
		Refresh();
	}

	//------------------------------------------------------------------------------------------------
	protected void OnSlotChanged(GC_Slot slot)
	{
		// Bulk updates emit several slot events in one tick; refresh the aggregate once.
		GetGame().GetCallqueue().Remove(Refresh);
		GetGame().GetCallqueue().CallLater(Refresh, 0);
	}

	//------------------------------------------------------------------------------------------------
	protected void OnRegistryChanged(int value)
	{
		Refresh();
	}

	//------------------------------------------------------------------------------------------------
	protected void OnTopologyChanged(Faction faction)
	{
		Refresh();
	}

	//------------------------------------------------------------------------------------------------
	protected void OnPhaseChanged(SCR_EGameModeState phase)
	{
		Refresh();
	}

	//------------------------------------------------------------------------------------------------
	override void HandlerDeattached(Widget w)
	{
		GetGame().GetCallqueue().Remove(Refresh);
		if (m_Button)
			m_Button.m_OnClicked.Remove(OnClicked);
		if (m_RatioButton)
			m_RatioButton.m_OnClicked.Remove(OnClicked);
		if (m_ReadyButton)
			m_ReadyButton.m_OnClicked.Remove(OnReadyClicked);
		BindLocalController(null);
		if (m_Manager)
		{
			m_Manager.m_OnSlotPresentationChanged.Remove(OnSlotChanged);
			m_Manager.m_OnRegistryReset.Remove(OnRegistryChanged);
			m_Manager.m_OnFactionTopologyChanged.Remove(OnTopologyChanged);
			m_Manager.m_OnPlayerRoleChanged.Remove(OnRegistryChanged);
			m_Manager.m_OnFactionRulesChanged.Remove(OnRegistryChanged);
			m_Manager.m_OnFactionReadinessChanged.Remove(OnRegistryChanged);
			m_Manager.m_OnPlayerAffiliationChanged.Remove(OnRegistryChanged);
			m_Manager.m_OnLobbyPhaseChanged.Remove(OnPhaseChanged);
		}
		super.HandlerDeattached(w);
	}
}
