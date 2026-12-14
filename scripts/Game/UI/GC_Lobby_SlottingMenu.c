class GC_Lobby_SlottingMenu : GC_LobbyPhaseMenu
{
    protected static const ResourceName PREVIEW_MANAGER_PREFAB = "{9F18C476AB860F3B}Prefabs/World/Game/ItemPreviewManager.et";
    protected static const ResourceName GROUP_LAYOUT = "{6A25000000000001}UI/layouts/Groups/Lobby_Group.layout";

    protected Widget m_wRoot;
    protected GC_HeaderComponent m_Header;
    protected GC_FactionListComponent m_FactionList;
    protected GC_LobbyManager m_LobbyManager;
    protected Widget m_wGroups;
    protected ScrollLayoutWidget m_wGroupScroll;
    protected ref array<Widget> m_aGroupCards = {};
	protected ref array<SCR_AIGroup> m_aCollapsedGroups = {};
	protected SCR_ButtonTextComponent m_SlotViewToggle;
	protected ImageWidget m_wSlotViewToggleImage;
    protected FactionKey m_SelectedFactionKey;
    protected ItemPreviewWidget m_wPlayerRender;
    protected Widget m_wPreviewInteractionArea;
    protected Widget m_wLoadoutInventory;
	protected GC_LobbyInventoryPreviewComponent m_InventoryPreview;
	protected GC_LobbyInventoryDetailComponent m_InventoryDetail;
    protected ItemPreviewManagerEntity m_PreviewManager;
    protected PreviewRenderAttributes m_PlayerRenderAttributes;
    protected GC_LobbyCharacterPreviewHelper m_CharacterWidgetHelper;
    protected IEntity m_PreviewEntity;
	protected GC_Slot m_InspectedSlot;
	protected GC_Slot m_PendingHoveredSlot;
	protected bool m_bWasManipulatingPreview;
	protected ref GC_LobbyMenuChat m_MenuChat;
	protected GC_LobbyPlayerController m_VoiceController;
	protected RichTextWidget m_wVoiceBindings;
	protected int m_iBriefingSlotOnOpen = -1;
	protected bool m_bJoinSelection;
	protected Widget m_wFirstVisitGuide;
	protected static const string DISCORD_HOST = "discord.globalconflicts.net";
	protected Widget m_wWelcome;
	protected SCR_ButtonTextComponent m_WelcomeStart;
	protected SCR_ButtonTextComponent m_WelcomeDiscord;
	protected int m_iWelcomeSeconds;
	protected Widget m_wGuideShade;
	protected float m_fGuideLeft, m_fGuideRight, m_fGuideTop, m_fGuideBottom;
	protected bool m_bTrackingGuide;
	protected bool m_bGuideEntered;
	protected string m_sGuideStep;
	protected float m_fGuideDelay;
	protected float m_fGuideIdle;

	//------------------------------------------------------------------------------------------------
	//! Initial replication can restore a reservation or a live body before the player chooses.
	void BeginJoinSelection()
	{
		m_bJoinSelection = true;
	}

	//------------------------------------------------------------------------------------------------
	bool IsJoinSelection()
	{
		return m_bJoinSelection;
	}

	//------------------------------------------------------------------------------------------------
	void SelectRole(GC_Slot slot)
	{
		if (!slot || !m_VoiceController || !m_LobbyManager || m_LobbyManager != GC_LobbyManager.GetManager())
			return;

		// On arrival, clicking the restored role enters it instead of releasing it.
		if (m_bJoinSelection && slot.GetPlayerId() == m_VoiceController.GetPlayerId())
		{
			if (m_LobbyManager.GetLobbyPhase() == SCR_EGameModeState.BRIEFING)
			{
				m_bJoinSelection = false;
				m_iBriefingSlotOnOpen = -1;
				QueueBriefingCheck();
				return;
			}
			if (m_LobbyManager.GetLobbyPhase() == SCR_EGameModeState.GAME)
			{
				m_bJoinSelection = false;
				// The slot's replicated entity reference may still be streaming in.
				IEntity body = m_VoiceController.GetControlledEntity();
				if (body && !body.FindComponent(GC_LobbySpectatorBodyComponent))
					Close();
				return;
			}
		}

		m_bJoinSelection = false;
		m_VoiceController.RequestLobbySlot(slot.GetID());
	}

    override void OnMenuOpen()
    {
		m_bJoinSelection = false;
        if (SCR_Global.IsEditMode())
            return;

		GC_LobbyGameMode lobbyGameMode = GC_LobbyGameMode.GetGameMode();
		string phaseName = "NO_GAME_MODE";
		if (lobbyGameMode)
			phaseName = GC_LobbyManager.GetPhaseName(lobbyGameMode.GetState());
		PrintFormat("GC | Phase UI | slotting menu opened: menu=%1 state=%2", this, phaseName);


        m_wRoot = GetRootWidget();
		Widget hints = m_wRoot.FindAnyWidget("VoiceHints");
		if (hints)
			m_wVoiceBindings = RichTextWidget.Cast(hints.FindAnyWidget("Bindings"));
		m_VoiceController = GC_LobbyPlayerController.Cast(GetGame().GetPlayerController());
		if (m_VoiceController)
			m_VoiceController.m_OnLobbyRadioChanged.Insert(RefreshVoiceHints);
		m_SlotViewToggle = SCR_ButtonTextComponent.GetButtonText("ToggleAllSlotsButton", m_wRoot);
		m_wSlotViewToggleImage = ImageWidget.Cast(m_wRoot.FindAnyWidget("SlotViewToggleImage"));
		if (m_SlotViewToggle)
			m_SlotViewToggle.m_OnClicked.Insert(OnSlotViewClicked);
		m_MenuChat = new GC_LobbyMenuChat();
		m_MenuChat.Start(this);

        InitializeFactionList();
        InitializeGroupWidget();
		// Keep explicit visits to the roster open until the local claim changes.
		m_iBriefingSlotOnOpen = -1;
		if (m_LobbyManager && m_VoiceController && m_LobbyManager.GetLobbyPhase() == SCR_EGameModeState.BRIEFING)
		{
			GC_Slot slot = m_LobbyManager.GetBriefingSlot(m_VoiceController.GetPlayerId());
			if (slot)
				m_iBriefingSlotOnOpen = slot.GetID();
		}
		RefreshVoiceHints();
        SelectLocalPlayerFaction();
        InitializePlayerPreview();

        Widget headerRoot = m_wRoot.FindAnyWidget("MenuBar");
        if (!headerRoot)
        {
            PrintFormat("GC | Header root not found");
            return;
        }

        m_Header = GC_HeaderComponent.Cast(headerRoot.FindHandler(GC_HeaderComponent));
        if (!m_Header)
        {
            PrintFormat("GC | Header component not found");
            return;
        }

		// LOBBY is a local view, not a game-mode phase.
        m_Header.SetActiveState(1);
		m_wGuideShade = m_wRoot.FindAnyWidget("GuideShade");
		m_wWelcome = m_wRoot.FindAnyWidget("GuideWelcome");
		m_WelcomeStart = SCR_ButtonTextComponent.GetButtonText("WelcomeStart", m_wRoot);
		m_WelcomeDiscord = SCR_ButtonTextComponent.GetButtonText("WelcomeDiscord", m_wRoot);
		if (m_WelcomeStart)
			m_WelcomeStart.m_OnClicked.Insert(StartTutorial);
		if (m_WelcomeDiscord)
		{
			m_WelcomeDiscord.SetText(WidgetManager.Translate("#GC-Welcome_Discord", DISCORD_HOST));
			m_WelcomeDiscord.m_OnClicked.Insert(OpenWelcomeDiscord);
		}
		m_wFirstVisitGuide = m_wRoot.FindAnyWidget("FirstVisitGuide");
		ImageWidget.Cast(m_wFirstVisitGuide.FindAnyWidget("GuidePointer")).SetRotation(45);
		if (m_VoiceController)
			m_VoiceController.m_OnGC_FirstVisit.Insert(RefreshGuide);
		RefreshGuide();
    }

	//------------------------------------------------------------------------------------------------
	void NoticeFactionChoice()
	{
		if (!m_VoiceController)
			return;
		m_VoiceController.GC_NoticeFactionChoice();
		RefreshGuide();
	}

	//------------------------------------------------------------------------------------------------
	protected void RefreshGuide()
	{
		if (!m_wFirstVisitGuide || !m_wGuideShade || !m_VoiceController || !m_LobbyManager)
			return;
		HideGuide();
		m_bTrackingGuide = false;
		if (!m_VoiceController.GC_ShowRosterTips() || m_LobbyManager != GC_LobbyManager.GetManager()
			|| GetGame().GetPlayerController() != m_VoiceController || m_SelectedFactionKey.IsEmpty())
			return;
		if (m_LobbyManager.GetSlotByPlayerId(m_VoiceController.GetPlayerId()))
		{
			m_VoiceController.GC_DismissRosterTips();
			return;
		}
		SCR_EGameModeState phase = m_LobbyManager.GetLobbyPhase();
		m_bTrackingGuide = phase == SCR_EGameModeState.SLOTTING || phase == SCR_EGameModeState.BRIEFING || phase == SCR_EGameModeState.GAME;
		m_fGuideDelay = 0;
	}

	//------------------------------------------------------------------------------------------------
	protected Widget VisibleGuideRole()
	{
		if (!m_wGroupScroll)
			return null;
		float x, y, width, height;
		m_wGroupScroll.GetScreenPos(x, y);
		m_wGroupScroll.GetScreenSize(width, height);
		foreach (Widget card : m_aGroupCards)
		{
			GC_GroupWidgetComponent group = GC_GroupWidgetComponent.Cast(card.FindHandler(GC_GroupWidgetComponent));
			if (!group)
				continue;
			Widget row = group.FindGuideRole(y, y + height);
			if (row)
				return row;
		}
		return null;
	}

	//------------------------------------------------------------------------------------------------
	protected void HideGuide()
	{
		if (m_wWelcome)
			m_wWelcome.SetVisible(false);
		if (m_wGuideShade)
			m_wGuideShade.SetVisible(false);
		if (m_wFirstVisitGuide)
			m_wFirstVisitGuide.SetVisible(false);
	}

	//------------------------------------------------------------------------------------------------
	protected bool WelcomeActive()
	{
		return m_wWelcome && m_wWelcome.IsVisible() && IsFocused() && m_bTrackingGuide
			&& m_LobbyManager && m_LobbyManager == GC_LobbyManager.GetManager()
			&& m_VoiceController && GetGame().GetPlayerController() == m_VoiceController && m_VoiceController.GC_ShowRosterTips();
	}

	//------------------------------------------------------------------------------------------------
	protected void StartTutorial(SCR_ButtonBaseComponent button)
	{
		if (!WelcomeActive())
			return;
		m_VoiceController.GC_ContinueWelcome();
		RefreshGuide();
	}

	//------------------------------------------------------------------------------------------------
	protected void OpenWelcomeDiscord(SCR_ButtonBaseComponent button)
	{
		if (!WelcomeActive())
			return;
		PlatformService platform = GetGame().GetPlatformService();
		if (platform)
			platform.OpenBrowser("https://" + DISCORD_HOST + "/");
	}

	//------------------------------------------------------------------------------------------------
	protected void PlaceShade(string name, float x, float y, float width, float height)
	{
		Widget panel = m_wGuideShade.FindAnyWidget(name);
		panel.SetVisible(width > 0 && height > 0);
		FrameSlot.SetPos(panel, x, y);
		FrameSlot.SetSize(panel, width, height);
	}

	//------------------------------------------------------------------------------------------------
	//! Keep all choices readable. Mask only the area outside the visible list.
	protected void SpotlightGuide(Widget list, Widget viewport, float padding = 4)
	{
		float x, y, width, height, vx, vy, vw, vh;
		list.GetScreenPos(x, y);
		list.GetScreenSize(width, height);
		viewport.GetScreenPos(vx, vy);
		viewport.GetScreenSize(vw, vh);
		WorkspaceWidget ws = GetGame().GetWorkspace();
		float screenW = ws.DPIUnscale(ws.GetWidth());
		float screenH = ws.DPIUnscale(ws.GetHeight());
		m_fGuideLeft = Math.Max(0, ws.DPIUnscale(vx) - padding);
		m_fGuideRight = Math.Min(screenW, ws.DPIUnscale(vx + vw) + padding);
		m_fGuideTop = Math.Max(0, ws.DPIUnscale(Math.Max(vy, y)) - padding);
		m_fGuideBottom = Math.Min(screenH, ws.DPIUnscale(Math.Min(vy + vh, y + height)) + padding);
		if (width <= 0 || height <= 0 || m_fGuideBottom <= m_fGuideTop || m_fGuideRight <= m_fGuideLeft)
		{
			m_wGuideShade.SetVisible(false);
			return;
		}
		float band = m_fGuideBottom - m_fGuideTop;
		PlaceShade("ShadeTop", 0, 0, screenW, m_fGuideTop);
		PlaceShade("ShadeBottom", 0, m_fGuideBottom, screenW, screenH - m_fGuideBottom);
		PlaceShade("ShadeLeft", 0, m_fGuideTop, m_fGuideLeft, band);
		PlaceShade("ShadeRight", m_fGuideRight, m_fGuideTop, screenW - m_fGuideRight, band);
		m_wGuideShade.SetVisible(true);
	}

	//------------------------------------------------------------------------------------------------
	protected void OnGuideMouseDown()
	{
		if (!m_bTrackingGuide || !IsFocused())
			return;
		int x, y;
		WidgetManager.GetMousePos(x, y);
		WorkspaceWidget ws = GetGame().GetWorkspace();
		DismissOutsideGuide(ws.DPIUnscale(x), ws.DPIUnscale(y));
	}

	//------------------------------------------------------------------------------------------------
	protected void DismissOutsideGuide(float x, float y)
	{
		if (!m_wGuideShade || !m_wGuideShade.IsVisible() || !m_VoiceController
			|| GetGame().GetPlayerController() != m_VoiceController || !m_LobbyManager || GC_LobbyManager.GetManager() != m_LobbyManager)
			return;
		if (x >= m_fGuideLeft && x <= m_fGuideRight && y >= m_fGuideTop && y <= m_fGuideBottom)
			return;
		m_VoiceController.GC_DismissRosterTips();
		RefreshGuide();
	}

	//------------------------------------------------------------------------------------------------
	//! A click-through arrow. Leaving the target or tip retires this step, even on menu reopen.
	protected void TrackGuide(float delta)
	{
		if (!IsFocused())
		{
			HideGuide();
			return;
		}
		if (!m_VoiceController || !m_LobbyManager || m_LobbyManager != GC_LobbyManager.GetManager()
			|| GetGame().GetPlayerController() != m_VoiceController || !m_VoiceController.GC_ShowRosterTips()
			|| (m_InventoryDetail && m_InventoryDetail.IsOpen()))
		{
			HideGuide();
			return;
		}

		int seconds = m_VoiceController.GC_TickWelcome(delta);
		if (seconds > 0 && m_wWelcome && m_WelcomeStart)
		{
			if (seconds != m_iWelcomeSeconds)
			{
				m_iWelcomeSeconds = seconds;
				m_WelcomeStart.SetText(WidgetManager.Translate("#GC-Welcome_Start", seconds.ToString()));
			}
			if (!m_wWelcome.IsVisible() || m_fGuideDelay <= 0)
			{
				m_wWelcome.SetVisible(true);
				SpotlightGuide(m_wWelcome, m_wWelcome, 0);
				m_fGuideDelay = 0.08;
			}
			m_fGuideDelay -= delta;
			return;
		}
		if (m_wWelcome && m_wWelcome.IsVisible())
		{
			m_wWelcome.SetVisible(false);
			m_fGuideDelay = 0;
		}
		m_fGuideIdle += delta;
		m_fGuideDelay -= delta;
		if (m_fGuideDelay > 0)
			return;
		m_fGuideDelay = 0.08;

		if (!m_FactionList || !m_wGroups || !m_wGroupScroll)
		{
			HideGuide();
			return;
		}

		int playerId = m_VoiceController.GetPlayerId();
		int players, limit;
		bool faction = !m_VoiceController.GC_ChoseFaction() && m_LobbyManager.GetRegisteredFactions().Count() > 1;
		Widget target;
		string step = "#GC-Guide_Role";
		string detail = "#GC-Guide_Empty";
		if (!faction && m_FactionList.HasGuideOpening(m_SelectedFactionKey, playerId, players, limit))
		{
			target = VisibleGuideRole();
			if (!target)
				step = "#GC-Guide_Browse";
		}
		else
			faction = true;
		if (faction)
		{
			bool hasOpening;
			target = m_FactionList.FindGuideCounter(playerId, hasOpening, players, limit);
			step = "#GC-Guide_Faction";
			detail = WidgetManager.Translate("#GC-Guide_Count", players.ToString(), limit.ToString());
			if (!target)
			{
				step = "#GC-Guide_Scroll";
				detail = "#GC-Guide_Faction";
				if (!hasOpening)
				{
					step = "#GC-Guide_Wait";
					detail = "#GC-Guide_Unavailable";
				}
			}
			Widget flags = m_wRoot.FindAnyWidget("FactionContent");
			if (!flags)
			{
				HideGuide();
				return;
			}
			SpotlightGuide(flags, flags.GetParent());
		}
		else
			SpotlightGuide(m_wGroups, m_wGroupScroll);

		if (!m_wGuideShade.IsVisible())
		{
			HideGuide();
			return;
		}
		WorkspaceWidget workspace = GetGame().GetWorkspace();
		float left = m_fGuideRight + 24;
		float top = m_fGuideTop + 52;
		if (target)
		{
			float x, y, width, height;
			target.GetScreenPos(x, y);
			target.GetScreenSize(width, height);
			top = workspace.DPIUnscale(y + height * 0.5) - 64;
		}
		float panelTop = Math.Clamp(top, 4, workspace.DPIUnscale(workspace.GetHeight()) - 132);
		if (step != m_sGuideStep)
		{
			m_sGuideStep = step;
			m_bGuideEntered = false;
			m_fGuideIdle = 0;
			TextWidget.Cast(m_wFirstVisitGuide.FindAnyWidget("GuideStep")).SetText(step);
		}
		TextWidget.Cast(m_wFirstVisitGuide.FindAnyWidget("GuideDetail")).SetText(detail);
		int mouseX, mouseY;
		WidgetManager.GetMousePos(mouseX, mouseY);
		float mx = workspace.DPIUnscale(mouseX);
		float my = workspace.DPIUnscale(mouseY);
		bool inside = (m_wGuideShade.IsVisible() && mx >= m_fGuideLeft && mx <= m_fGuideRight && my >= m_fGuideTop && my <= m_fGuideBottom)
			|| (mx >= left - 28 && mx <= left + 332 && my >= panelTop && my <= panelTop + 128);
		if (inside)
			m_bGuideEntered = true;
		if (m_fGuideIdle >= 10 || (m_bGuideEntered && !inside))
		{
			if (faction && !m_VoiceController.GC_ChoseFaction() && m_FactionList.HasGuideOpening(m_SelectedFactionKey, playerId, players, limit))
				m_VoiceController.GC_NoticeFactionChoice();
			else
				m_VoiceController.GC_DismissRosterTips();
			RefreshGuide();
			return;
		}

		FrameSlot.SetPos(m_wFirstVisitGuide, left, panelTop);
		Widget arrow = m_wFirstVisitGuide.FindAnyWidget("GuidePointer");
		arrow.SetVisible(target != null);
		FrameSlot.SetPos(arrow, -14, Math.Clamp(top + 50 - panelTop, 6, 94));
		m_wFirstVisitGuide.SetVisible(true);
	}

	//------------------------------------------------------------------------------------------------
	protected void RefreshVoiceHints()
	{
		if (!m_wVoiceBindings)
			return;
		if (m_VoiceController && m_VoiceController.CanUseLobbyFactionVoice())
			m_wVoiceBindings.SetText("#GC-Voice_MenuBindings");
		else
			m_wVoiceBindings.SetText("#GC-Voice_PreviewBindings");
	}

	//------------------------------------------------------------------------------------------------
	protected void OnVoiceAssignmentChanged(int playerId)
	{
		if (m_VoiceController && playerId == m_VoiceController.GetPlayerId())
			RefreshVoiceHints();
	}

    override void OnMenuUpdate(float tDelta)
    {
        super.OnMenuUpdate(tDelta);
		if (m_bTrackingGuide)
			TrackGuide(tDelta);
		if (m_MenuChat)
			m_MenuChat.Update(tDelta);

		if (m_InventoryDetail && m_InventoryDetail.IsOpen())
		{
			m_PendingHoveredSlot = null;
			return;
		}

        if (m_wPlayerRender && m_wPlayerRender.IsVisible())
            CenterPlayerPreview();

        if (!m_CharacterWidgetHelper || !m_PreviewManager || !m_PlayerRenderAttributes)
            return;

        bool isManipulatingPreview = m_CharacterWidgetHelper.IsManipulatingPreview();
        if (m_CharacterWidgetHelper.Update(tDelta, m_PlayerRenderAttributes))
            RefreshPlayerPreview();

		if (m_bWasManipulatingPreview && !isManipulatingPreview && m_PendingHoveredSlot)
		{
			m_InspectedSlot = m_PendingHoveredSlot;
			m_PendingHoveredSlot = null;
			ShowSlotPreview(m_InspectedSlot);
		}

		m_bWasManipulatingPreview = isManipulatingPreview;
    }

	protected void RefreshAdminNamePresentation(int playerId)
	{
		foreach (Widget groupCard : m_aGroupCards)
		{
			if (!groupCard)
				continue;

			GC_GroupWidgetComponent groupWidget = GC_GroupWidgetComponent.Cast(groupCard.FindHandler(GC_GroupWidgetComponent));
			if (groupWidget)
				groupWidget.RefreshAdminNamePresentation(playerId);
		}
	}

	//------------------------------------------------------------------------------------------------
	override void OnMenuFocusGained()
	{
		super.OnMenuFocusGained();
		GetGame().GetInputManager().AddActionListener("MouseLeft", EActionTrigger.DOWN, OnGuideMouseDown);
		RefreshGuide();
		QueueBriefingCheck();
		if (m_MenuChat)
			m_MenuChat.Show();
	}

	//------------------------------------------------------------------------------------------------
	override void OnMenuFocusLost()
	{
		GetGame().GetInputManager().RemoveActionListener("MouseLeft", EActionTrigger.DOWN, OnGuideMouseDown);
		HideGuide();
		if (m_CharacterWidgetHelper)
			m_CharacterWidgetHelper.ResetInput();
		if (m_MenuChat)
			m_MenuChat.Hide();
		super.OnMenuFocusLost();
	}

    override void OnMenuClose()
    {
		if (m_WelcomeStart)
			m_WelcomeStart.m_OnClicked.Remove(StartTutorial);
		if (m_WelcomeDiscord)
			m_WelcomeDiscord.m_OnClicked.Remove(OpenWelcomeDiscord);
		m_WelcomeStart = null;
		m_WelcomeDiscord = null;
		m_wWelcome = null;
		m_iWelcomeSeconds = 0;
		if (m_VoiceController)
			m_VoiceController.m_OnGC_FirstVisit.Remove(RefreshGuide);
		m_bTrackingGuide = false;
		m_wFirstVisitGuide = null;
		m_wGuideShade = null;
		GetGame().GetInputManager().RemoveActionListener("MouseLeft", EActionTrigger.DOWN, OnGuideMouseDown);
		GC_LobbyGameMode gameMode = GC_LobbyGameMode.GetGameMode();
		string phaseName = "NO_GAME_MODE";
		if (gameMode)
			phaseName = GC_LobbyManager.GetPhaseName(gameMode.GetState());
		PrintFormat("GC | Phase UI | slotting menu closed: menu=%1 state=%2", this, phaseName);

		if (m_SlotViewToggle)
			m_SlotViewToggle.m_OnClicked.Remove(OnSlotViewClicked);
		m_SlotViewToggle = null;
		m_wSlotViewToggleImage = null;

		CancelPendingGroupScrollReset();
		GetGame().GetCallqueue().Remove(CheckBriefingSlot);
		GetGame().GetCallqueue().Remove(RefreshBalanceInteraction);

        if (m_PlayerRenderAttributes)
            m_PlayerRenderAttributes.ResetDeltaRotation();

        if (m_CharacterWidgetHelper)
        {
            m_CharacterWidgetHelper.Destroy();
            m_CharacterWidgetHelper = null;
        }

        if (m_FactionList)
            m_FactionList.m_OnFactionSelected.Remove(OnFactionSelected);

		if (m_VoiceController)
			m_VoiceController.m_OnLobbyRadioChanged.Remove(RefreshVoiceHints);
		m_VoiceController = null;
		m_wVoiceBindings = null;

		if (m_LobbyManager)
		{
			m_LobbyManager.m_OnRegistryReset.Remove(OnRegistryReset);
			m_LobbyManager.m_OnFactionTopologyChanged.Remove(OnLobbyFactionUpdated);
			m_LobbyManager.m_OnFactionPresentationChanged.Remove(OnLobbyFactionUpdated);
			m_LobbyManager.m_OnPlayerAffiliationChanged.Remove(OnPlayerAffiliationChanged);
			m_LobbyManager.m_OnSlotPresentationChanged.Remove(OnBriefingClaimChanged);
			m_LobbyManager.m_OnVoiceAssignmentChanged.Remove(OnVoiceAssignmentChanged);
			m_LobbyManager.m_OnPriorityVoiceChanged.Remove(RefreshVoiceHints);
			m_LobbyManager.m_OnLobbyPhaseChanged.Remove(OnLobbyPhaseChanged);
			m_LobbyManager.m_OnFactionRulesChanged.Remove(OnFactionRulesChanged);
			m_LobbyManager.m_OnPlayerConnected.Remove(OnBalancePopulationChanged);
			m_LobbyManager.m_OnPlayerDisconnected.Remove(OnBalancePopulationChanged);
			m_LobbyManager.m_OnPlayerRoleChanged.Remove(OnPlayerRoleChanged);
		}

        m_PreviewEntity = null;
		m_InspectedSlot = null;
		m_PendingHoveredSlot = null;
		m_bWasManipulatingPreview = false;
        m_PlayerRenderAttributes = null;
        m_PreviewManager = null;
        m_wPlayerRender = null;
        m_wPreviewInteractionArea = null;
		if (m_InventoryPreview)
			m_InventoryPreview.SetInventoryDetail(null);
		m_InventoryPreview = null;
		m_InventoryDetail = null;
        m_wRoot = null;
        m_Header = null;
        m_FactionList = null;
		m_LobbyManager = null;
        m_aGroupCards.Clear();
		m_aCollapsedGroups.Clear();
        m_wGroups = null;
		m_wGroupScroll = null;
		m_SelectedFactionKey = string.Empty;

		if (m_MenuChat)
			m_MenuChat.Stop();
		m_MenuChat = null;
        super.OnMenuClose();
    }

	protected void OnPlayerRoleChanged(int playerId)
	{
		RefreshAdminNamePresentation(playerId);
		PlayerController controller = GetGame().GetPlayerController();
		if (controller && controller.GetPlayerId() == playerId)
		{
			RefreshVoiceHints();
			RefreshBalanceInteraction();
		}
	}

    protected void InitializeFactionList()
    {
        if (!m_wRoot)
            return;

        Widget factionContent = m_wRoot.FindAnyWidget("FactionContent");
        if (!factionContent)
        {
            PrintFormat("GC | Faction content not found");
            return;
        }

        Widget factionListRoot = factionContent.GetParent();
        if (!factionListRoot)
        {
            PrintFormat("GC | Faction list root not found");
            return;
        }

        m_FactionList = GC_FactionListComponent.Cast(factionListRoot.FindHandler(GC_FactionListComponent));
        if (!m_FactionList)
        {
            PrintFormat("GC | Faction list component not found");
            return;
        }

        m_FactionList.m_OnFactionSelected.Insert(OnFactionSelected);
        m_SelectedFactionKey = m_FactionList.GetSelectedFactionKey();
    }

    protected void OnFactionSelected(FactionKey factionKey)
    {
		CancelPendingGroupScrollReset();
		ResetGroupScrollPosition();
		m_SelectedFactionKey = factionKey;
		m_InspectedSlot = null;
		m_PendingHoveredSlot = null;
		RefreshGroupWidget();
		GetGame().GetCallqueue().CallLater(ResetGroupScrollPosition, 0);
		RefreshLoadoutPreview();
    }

	protected void SelectLocalPlayerFaction()
	{
		if (!m_FactionList || !m_LobbyManager)
			return;

		PlayerController playerController = GetGame().GetPlayerController();
		Faction selectedFaction;
		if (playerController)
			selectedFaction = m_LobbyManager.GetPlayerFaction(playerController.GetPlayerId());

		if (!selectedFaction)
		{
			foreach (Faction faction : m_LobbyManager.GetRegisteredFactions())
			{
				if (!faction)
					continue;

				selectedFaction = faction;
				break;
			}
		}

		if (!selectedFaction)
			return;

		m_FactionList.SetSelectedFaction(selectedFaction.GetFactionKey());
	}

    protected void InitializeGroupWidget()
    {
        if (!m_wRoot)
            return;

        m_wGroups = m_wRoot.FindAnyWidget("Groups");
        if (!m_wGroups)
        {
            PrintFormat("GC | Groups insertion list not found");
            return;
        }

		m_wGroupScroll = ScrollLayoutWidget.Cast(m_wGroups.GetParent());
		if (!m_wGroupScroll)
			PrintFormat("GC | Group scroll layout not found");

        m_LobbyManager = GC_LobbyManager.GetManager();
        if (!m_LobbyManager)
        {
            PrintFormat("GC | Lobby manager not found while creating groups");
            return;
        }

		m_LobbyManager.m_OnFactionTopologyChanged.Insert(OnLobbyFactionUpdated);
		m_LobbyManager.m_OnRegistryReset.Insert(OnRegistryReset);
		m_LobbyManager.m_OnFactionPresentationChanged.Insert(OnLobbyFactionUpdated);
		m_LobbyManager.m_OnPlayerAffiliationChanged.Insert(OnPlayerAffiliationChanged);
		m_LobbyManager.m_OnSlotPresentationChanged.Insert(OnBriefingClaimChanged);
		m_LobbyManager.m_OnVoiceAssignmentChanged.Insert(OnVoiceAssignmentChanged);
		m_LobbyManager.m_OnPriorityVoiceChanged.Insert(RefreshVoiceHints);
		m_LobbyManager.m_OnLobbyPhaseChanged.Insert(OnLobbyPhaseChanged);
		m_LobbyManager.m_OnFactionRulesChanged.Insert(OnFactionRulesChanged);
		m_LobbyManager.m_OnPlayerConnected.Insert(OnBalancePopulationChanged);
		m_LobbyManager.m_OnPlayerDisconnected.Insert(OnBalancePopulationChanged);
		m_LobbyManager.m_OnPlayerRoleChanged.Insert(OnPlayerRoleChanged);
		RefreshBalanceInteraction();
		RefreshGroupWidget();
	}

	//! Rebuilds the group and slot collection after a completed JIP snapshot has
	//! resolved all replicated group references.
	protected void OnRegistryReset(int revision)
	{
		QueueBriefingCheck();
		RefreshVoiceHints();
		m_InspectedSlot = null;
		m_PendingHoveredSlot = null;
		RefreshBalanceInteraction();

		if (m_SelectedFactionKey.IsEmpty() || !m_LobbyManager.GetRegisteredFaction(m_SelectedFactionKey))
			SelectLocalPlayerFaction();

		RefreshGroupWidget();
		RefreshLoadoutPreview();
	}

	protected void OnPlayerAffiliationChanged(int playerId)
	{
		OnBalancePopulationChanged(playerId);
		PlayerController playerController = GetGame().GetPlayerController();
		if (!playerController || playerController.GetPlayerId() != playerId)
			return;

		QueueBriefingCheck();
		RefreshVoiceHints();
		RefreshBalanceInteraction();
		if (m_Header)
			m_Header.SetActiveState(1);
	}

	//------------------------------------------------------------------------------------------------
	protected void OnBriefingClaimChanged(GC_Slot slot)
	{
		if (m_VoiceController && slot && slot.GetPlayerId() == m_VoiceController.GetPlayerId())
		{
			m_VoiceController.GC_DismissRosterTips();
			QueueBriefingCheck();
		}
		RefreshGuide();
	}

	//------------------------------------------------------------------------------------------------
	protected void QueueBriefingCheck()
	{
		if (!m_LobbyManager || m_LobbyManager.GetLobbyPhase() != SCR_EGameModeState.BRIEFING)
			return;

		// Finish roster notifications before closing their widgets.
		GetGame().GetCallqueue().Remove(CheckBriefingSlot);
		GetGame().GetCallqueue().CallLater(CheckBriefingSlot, 0);
	}

	//------------------------------------------------------------------------------------------------
	protected void CheckBriefingSlot()
	{
		if (m_bJoinSelection || !IsFocused() || !m_LobbyManager || m_LobbyManager != GC_LobbyManager.GetManager()
			|| m_LobbyManager.GetLobbyPhase() != SCR_EGameModeState.BRIEFING)
			return;

		PlayerController player = GetGame().GetPlayerController();
		if (!player)
			return;

		GC_Slot slot = m_LobbyManager.GetBriefingSlot(player.GetPlayerId());
		if (!slot)
		{
			m_iBriefingSlotOnOpen = -1;
			return;
		}
		if (slot.GetID() == m_iBriefingSlotOnOpen)
			return;

		Close();
		GetGame().GetMenuManager().OpenMenu(ChimeraMenuPreset.GC_Lobby_BriefingMenu, 0, true);
	}

	//------------------------------------------------------------------------------------------------
	protected void OnLobbyPhaseChanged(SCR_EGameModeState phase)
	{
		RefreshVoiceHints();
		RefreshBalanceInteraction();
	}

	protected void OnBalancePopulationChanged(int playerId)
	{
		if (!m_LobbyManager || !m_LobbyManager.IsFactionBalanceEnforced())
			return;
		// Disconnect events can precede native membership cleanup. Re-query next tick.
		GetGame().GetCallqueue().Remove(RefreshBalanceInteraction);
		GetGame().GetCallqueue().CallLater(RefreshBalanceInteraction, 0);
	}

	//------------------------------------------------------------------------------------------------
	protected void RefreshBalanceInteraction()
	{
		if (!m_LobbyManager || m_LobbyManager != GC_LobbyManager.GetManager())
			return;
		RefreshGuide();
		foreach (Widget card : m_aGroupCards)
		{
			GC_GroupWidgetComponent group = GC_GroupWidgetComponent.Cast(card.FindHandler(GC_GroupWidgetComponent));
			if (group)
				group.RefreshSlotInteraction();
		}
	}

	protected void OnFactionRulesChanged(int revision)
	{
		RefreshBalanceInteraction();
	}

	protected void OnLobbyFactionUpdated(Faction faction)
	{
		// Releasing a slot can leave faction membership unchanged and the slot owner empty.
		if (m_iBriefingSlotOnOpen >= 0)
			QueueBriefingCheck();

		// Slot capacity on another side also changes this side's proportional quota.
		OnBalancePopulationChanged(-1);
		if (m_SelectedFactionKey.IsEmpty())
			SelectLocalPlayerFaction();

		if (faction && faction.GetFactionKey() != m_SelectedFactionKey)
			return;

		if (!HasCurrentGroupTopology())
			RefreshGroupWidget();

		if (m_InspectedSlot && m_LobbyManager.GetSlot(m_InspectedSlot.GetID()) != m_InspectedSlot)
			m_InspectedSlot = null;

		if (!m_InspectedSlot && !m_PendingHoveredSlot && (!m_CharacterWidgetHelper || !m_CharacterWidgetHelper.IsManipulatingPreview()))
			RefreshLoadoutPreview();
	}

	//------------------------------------------------------------------------------------------------
	protected bool HasCurrentGroupTopology()
	{
		if (!m_LobbyManager || m_SelectedFactionKey.IsEmpty())
			return m_aGroupCards.IsEmpty();

		array<SCR_AIGroup> groups = m_LobbyManager.GetGroupsForFaction(m_SelectedFactionKey);
		if (groups.Count() != m_aGroupCards.Count())
			return false;

		for (int i = 0; i < groups.Count(); i++)
		{
			Widget groupCard = m_aGroupCards[i];
			GC_GroupWidgetComponent groupWidget;
			if (groupCard)
				groupWidget = GC_GroupWidgetComponent.Cast(groupCard.FindHandler(GC_GroupWidgetComponent));

			if (!groupWidget || groupWidget.GetGroup() != groups[i])
				return false;
		}

		return true;
	}

	protected void RefreshGroupWidget()
	{
		ClearGroupCards();
		RefreshGuide();

		if (!m_wGroups || !m_LobbyManager || m_SelectedFactionKey.IsEmpty())
		{
			UpdateSlotViewToggle();
			return;
		}

		foreach (SCR_AIGroup group : m_LobbyManager.GetGroupsForFaction(m_SelectedFactionKey))
        {
            if (!group)
                continue;

            Widget groupCard = GetGame().GetWorkspace().CreateWidgets(GROUP_LAYOUT, m_wGroups);
            if (!groupCard)
                continue;

            GC_GroupWidgetComponent groupWidget = GC_GroupWidgetComponent.Cast(groupCard.FindHandler(GC_GroupWidgetComponent));
            if (!groupWidget)
            {
                groupCard.RemoveFromHierarchy();
                continue;
            }

			groupWidget.m_OnSlotHovered.Insert(OnSlotHovered);
			groupWidget.m_OnSlotHoverEnded.Insert(OnSlotHoverEnded);
            groupWidget.SetGroup(group);
			groupWidget.SetCollapsed(m_aCollapsedGroups.Contains(group));
			groupWidget.m_OnCollapseChanged.Insert(UpdateSlotViewToggle);
            m_aGroupCards.Insert(groupCard);
        }

		UpdateSlotViewToggle();
	}

	//------------------------------------------------------------------------------------------------
	//! Disclosure affects only the displayed faction's local cards, never slot access.
	protected void OnSlotViewClicked(SCR_ButtonBaseComponent button)
	{
		bool collapsed = !HasCollapsedGroups();
		foreach (Widget groupCard : m_aGroupCards)
		{
			GC_GroupWidgetComponent groupWidget = GC_GroupWidgetComponent.Cast(groupCard.FindHandler(GC_GroupWidgetComponent));
			if (groupWidget)
				groupWidget.SetCollapsed(collapsed);
		}

		ResetGroupScrollPosition();
		UpdateSlotViewToggle();
	}

	//------------------------------------------------------------------------------------------------
	protected bool HasCollapsedGroups()
	{
		foreach (Widget groupCard : m_aGroupCards)
		{
			GC_GroupWidgetComponent groupWidget = GC_GroupWidgetComponent.Cast(groupCard.FindHandler(GC_GroupWidgetComponent));
			if (groupWidget && groupWidget.IsCollapsed())
				return true;
		}
		return false;
	}

	//------------------------------------------------------------------------------------------------
	protected void UpdateSlotViewToggle()
	{
		if (!m_SlotViewToggle || !m_wSlotViewToggleImage)
			return;
		bool collapsed = HasCollapsedGroups();
		m_SlotViewToggle.SetEnabled(!m_aGroupCards.IsEmpty());
		m_SlotViewToggle.SetToggled(collapsed, false, false);
		string icon = "Fold";
		if (collapsed)
			icon = "Unfold";
		m_wSlotViewToggleImage.LoadImageFromSet(0, "{CB9C19A2219A4BFC}UI/Textures/Icons/Lobby_PS_Atlas_x64.imageset", icon);
	}

	protected void ResetGroupScrollPosition()
	{
		if (m_wGroupScroll)
			m_wGroupScroll.SetSliderPos(0, 0);
	}

	protected void CancelPendingGroupScrollReset()
	{
		GetGame().GetCallqueue().Remove(ResetGroupScrollPosition);
	}

	protected void ClearGroupCards()
	{
		foreach (Widget groupCard : m_aGroupCards)
		{
			if (groupCard)
			{
				GC_GroupWidgetComponent groupWidget = GC_GroupWidgetComponent.Cast(groupCard.FindHandler(GC_GroupWidgetComponent));
				if (groupWidget)
				{
					// Preserve local disclosure state through card rebuilds and faction switches.
					SCR_AIGroup group = groupWidget.GetGroup();
					m_aCollapsedGroups.RemoveItem(group);
					if (group && groupWidget.IsCollapsed())
						m_aCollapsedGroups.Insert(group);

					groupWidget.m_OnSlotHovered.Remove(OnSlotHovered);
					groupWidget.m_OnSlotHoverEnded.Remove(OnSlotHoverEnded);
					groupWidget.m_OnCollapseChanged.Remove(UpdateSlotViewToggle);
				}

				groupCard.RemoveFromHierarchy();
			}
		}

		m_aGroupCards.Clear();
    }

    protected void InitializePlayerPreview()
    {
        if (!m_wRoot)
            return;

		Widget inventoryDetailRoot = m_wRoot.FindAnyWidget("InventoryDetail");
		if (inventoryDetailRoot)
		{
			m_InventoryDetail = GC_LobbyInventoryDetailComponent.Cast(inventoryDetailRoot.FindHandler(GC_LobbyInventoryDetailComponent));
			if (!m_InventoryDetail)
				PrintFormat("GC | Lobby inventory detail component not found");
		}

        m_wLoadoutInventory = m_wRoot.FindAnyWidget("LoadoutInventory");
        if (m_wLoadoutInventory)
		{
            m_wLoadoutInventory.SetVisible(false);
			m_InventoryPreview = GC_LobbyInventoryPreviewComponent.Cast(m_wLoadoutInventory.FindHandler(GC_LobbyInventoryPreviewComponent));
			if (!m_InventoryPreview)
				PrintFormat("GC | Lobby inventory preview component not found");
			else
				m_InventoryPreview.SetInventoryDetail(m_InventoryDetail);
		}

        m_wPlayerRender = ItemPreviewWidget.Cast(m_wRoot.FindAnyWidget("playerRender"));
        m_wPreviewInteractionArea = m_wRoot.FindAnyWidget("LoadoutPreview");
        if (!m_wPlayerRender)
        {
            PrintFormat("GC | Player preview widget not found");
            return;
        }

        RenderTargetWidget renderTarget = m_wPlayerRender;
        if (renderTarget)
        {
            renderTarget.SetClearColor(false, 0);
            renderTarget.SetBlendMode(RenderTargetWidgetBlendMode.ALPHA_BLEND);
        }

        ChimeraWorld world = GetGame().GetWorld();
        if (!world)
            return;

        m_PreviewManager = world.GetItemPreviewManager();
        if (!m_PreviewManager)
        {
            Resource resource = Resource.Load(PREVIEW_MANAGER_PREFAB);
            if (resource.IsValid())
                GetGame().SpawnEntityPrefabLocal(resource, world);

            m_PreviewManager = world.GetItemPreviewManager();
        }

        if (!m_PreviewManager)
        {
            PrintFormat("GC | Item preview manager not found");
            return;
        }

		RefreshLoadoutPreview();
    }

	protected void OnSlotHovered(GC_Slot slot)
	{
		if (!slot)
			return;

		if (m_InventoryDetail && m_InventoryDetail.IsOpen())
			return;

		if (m_CharacterWidgetHelper && m_CharacterWidgetHelper.IsManipulatingPreview())
		{
			m_PendingHoveredSlot = slot;
			return;
		}

		m_PendingHoveredSlot = null;
		m_InspectedSlot = slot;
		ShowSlotPreview(slot);
	}

	protected void OnSlotHoverEnded(GC_Slot slot)
	{
		if (m_InventoryDetail && m_InventoryDetail.IsOpen())
			return;

		if (slot && slot == m_PendingHoveredSlot)
			m_PendingHoveredSlot = null;
	}

	protected void RefreshLoadoutPreview()
	{
		if (!m_PreviewManager || !m_wPlayerRender)
			return;

		GC_Slot selectedSlot = GetLocalSelectedSlot();
		if (selectedSlot)
		{
			ShowSlotPreview(selectedSlot);
			return;
		}

		HideLoadoutPreview();
	}

	protected GC_Slot GetLocalSelectedSlot()
	{
		if (!m_LobbyManager)
			return null;

		PlayerController playerController = GetGame().GetPlayerController();
		if (!playerController)
			return null;

		return m_LobbyManager.GetSlotByPlayerId(playerController.GetPlayerId());
	}

	protected void ShowSlotPreview(GC_Slot slot)
	{
		if (!slot)
			return;

		ShowPrefabPreview(slot.GetResolvedPrefab());
	}

	protected void ShowPrefabPreview(ResourceName prefab)
	{
		if (!m_PreviewManager || !m_wPlayerRender)
			return;

		if (prefab == string.Empty)
		{
			HideLoadoutPreview();
			return;
		}

		ResetPreviewState();
		CenterPlayerPreview();
		m_wPlayerRender.SetVisible(true);
		if (m_wLoadoutInventory)
			m_wLoadoutInventory.SetVisible(true);

		m_PreviewManager.SetPreviewItemFromPrefab(m_wPlayerRender, prefab, null, true);
		m_PreviewEntity = m_PreviewManager.ResolvePreviewEntityForPrefab(prefab);
		LoadPreviewAttributes(m_PreviewEntity);
		if (m_InventoryPreview)
			m_InventoryPreview.SetCharacter(m_PreviewEntity);

		if (m_PreviewEntity)
			m_PreviewManager.SetPreviewItem(m_wPlayerRender, m_PreviewEntity, m_PlayerRenderAttributes, true);

		EnsurePreviewHelper();
	}

	protected void HideLoadoutPreview()
	{
		ResetPreviewState();
		if (m_InventoryPreview)
			m_InventoryPreview.ResetPreview();
		else if (m_InventoryDetail)
		{
			m_InventoryDetail.Close();
			m_InventoryDetail.SetCharacter(null, m_PreviewManager);
		}
		if (m_wPlayerRender)
			m_wPlayerRender.SetVisible(false);

		if (m_wLoadoutInventory)
			m_wLoadoutInventory.SetVisible(false);
	}

	protected void ResetPreviewState()
	{
		if (m_CharacterWidgetHelper)
			m_CharacterWidgetHelper.ResetInput();

		if (m_PlayerRenderAttributes)
			m_PlayerRenderAttributes.ResetDeltaRotation();

		m_PreviewEntity = null;
		m_PlayerRenderAttributes = null;
	}

	protected void EnsurePreviewHelper()
	{
		if (m_PlayerRenderAttributes && m_wPreviewInteractionArea && !m_CharacterWidgetHelper)
			m_CharacterWidgetHelper = GC_LobbyCharacterPreviewHelper(m_wPreviewInteractionArea);
	}

	//------------------------------------------------------------------------------------------------
	//! The renderer and hit area live in separate layers. Follow the actual column after layout and DPI changes.
	protected void CenterPlayerPreview()
	{
		if (!m_wPreviewInteractionArea)
			return;

		float columnX, columnY, columnWidth, columnHeight;
		// Center across the full loadout column, including the space beneath the toolbar.
		Widget column = m_wPreviewInteractionArea.GetParent();
		column.GetScreenPos(columnX, columnY);
		column.GetScreenSize(columnWidth, columnHeight);
		if (columnWidth <= 0)
			return;

		float layerX, layerY;
		m_wPlayerRender.GetParent().GetScreenPos(layerX, layerY);
		float centerX = GetGame().GetWorkspace().DPIUnscale(columnX + columnWidth * 0.5 - layerX);
		if (!float.AlmostEqual(FrameSlot.GetPosX(m_wPlayerRender), centerX))
			FrameSlot.SetPosX(m_wPlayerRender, centerX);
	}

    protected void LoadPreviewAttributes(IEntity entity)
    {
        if (!entity)
            return;

        SCR_CharacterInventoryStorageComponent storage = SCR_CharacterInventoryStorageComponent.Cast(entity.FindComponent(SCR_CharacterInventoryStorageComponent));
        if (!storage)
            return;

        auto collection = storage.GetAttributes();
        if (collection)
            m_PlayerRenderAttributes = PreviewRenderAttributes.Cast(collection.FindAttribute(SCR_CharacterInventoryPreviewAttributes));
    }

    protected void RefreshPlayerPreview()
    {
        if (!m_PreviewManager || !m_wPlayerRender || !m_PreviewEntity)
            return;

        m_PreviewManager.SetPreviewItem(m_wPlayerRender, m_PreviewEntity, m_PlayerRenderAttributes);
    }

}
