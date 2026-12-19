//! Local presentation lasts at most one connection. Never gate a gameplay request on a tip.
modded class GC_LobbyPlayerController
{
	//! Include early offers in the owner's initial replication snapshot.
	[RplProp(condition: RplCondition.OwnerOnly, onRplName: "GC_TryWelcome")]
	protected bool m_bGC_WelcomeOffered;
	protected bool m_bGC_FirstVisit;
	protected bool m_bGC_ChoseFaction;
	protected bool m_bGC_RosterDismissed;
	protected static const ResourceName GC_WELCOME_LAYOUT = "{6BFA000200000001}UI/layouts/Lobby_Welcome.layout";
	protected static const string GC_DISCORD_HOST = "discord.globalconflicts.net";
	protected bool m_bGC_TutorialStarted;
	protected GC_LobbyManager m_GC_WelcomeManager;
	protected Widget m_wGC_Welcome;
	protected SCR_ButtonTextComponent m_GC_Continue;
	protected SCR_ButtonTextComponent m_GC_Skip;
	protected SCR_ButtonTextComponent m_GC_Discord;
	ref ScriptInvoker m_OnGC_FirstVisit = new ScriptInvoker();

	//------------------------------------------------------------------------------------------------
	void GC_OfferFirstVisit()
	{
		if (!Replication.IsServer() || !GC_LobbyGameMode.GetGameMode())
			return;
		m_bGC_WelcomeOffered = true;
		Replication.BumpMe();
		if (GetGame().GetPlayerController() == this)
			GC_TryWelcome();
	}

	//------------------------------------------------------------------------------------------------
	override protected void OnInit(IEntity owner)
	{
		super.OnInit(owner);
		if (GetGame().InPlayMode() && !Replication.IsServer())
			GC_TryWelcome();
	}

	//------------------------------------------------------------------------------------------------
	protected void GC_TryWelcome()
	{
		if (!m_bGC_WelcomeOffered || m_bGC_FirstVisit)
			return;

		auto queue = GetGame().GetCallqueue();
		queue.Remove(GC_TryWelcome);
		if (!GetGame().GetGameMode() || !GetGame().GetPlayerController() || ArmaReforgerLoadingAnim.IsOpen())
		{
			queue.CallLater(GC_TryWelcome, 250);
			return;
		}
		if (!GC_LobbyGameMode.GetGameMode() || GetGame().GetPlayerController() != this)
			return;

		WorkspaceWidget workspace = GetGame().GetWorkspace();
		if (workspace)
			m_wGC_Welcome = workspace.CreateWidgets(GC_WELCOME_LAYOUT, workspace);
		if (!m_wGC_Welcome)
		{
			queue.CallLater(GC_TryWelcome, 1000);
			return;
		}
		GC_BindWelcome();
		m_bGC_FirstVisit = true;
		m_OnGC_FirstVisit.Invoke();
	}

	//------------------------------------------------------------------------------------------------
	bool GC_ShowRosterTips()
	{
		return m_bGC_TutorialStarted && !m_bGC_RosterDismissed;
	}

	//------------------------------------------------------------------------------------------------
	bool GC_ChoseFaction()
	{
		return m_bGC_ChoseFaction;
	}

	//------------------------------------------------------------------------------------------------
	//! One connection owns the welcome. Changing the active menu cannot restart or dismiss it.
	bool GC_WelcomeCurrent()
	{
		return m_wGC_Welcome && !m_bGC_TutorialStarted && GetGame().GetPlayerController() == this && GC_LobbyGameMode.GetGameMode();
	}

	//------------------------------------------------------------------------------------------------
	protected void GC_BindWelcome()
	{
		m_GC_Continue = SCR_ButtonTextComponent.GetButtonText("WelcomeStart", m_wGC_Welcome);
		m_GC_Skip = SCR_ButtonTextComponent.GetButtonText("WelcomeSkip", m_wGC_Welcome);
		m_GC_Discord = SCR_ButtonTextComponent.GetButtonText("WelcomeDiscord", m_wGC_Welcome);
		m_GC_Continue.SetText("#GC-Welcome_Start");
		m_GC_Continue.m_OnClicked.Insert(GC_ContinueWelcome);
		TextWidget.Cast(m_wGC_Welcome.FindAnyWidget("DiscordAddress")).SetText(GC_DISCORD_HOST);
		m_GC_Discord.m_OnClicked.Insert(GC_OpenWelcomeDiscord);
	}

	//------------------------------------------------------------------------------------------------
	protected void GC_WelcomePhaseChanged(SCR_EGameModeState phase)
	{
		if (phase != SCR_EGameModeState.PREGAME || m_GC_WelcomeManager != GC_LobbyManager.GetManager()
			|| GetGame().GetPlayerController() != this)
			GC_CloseWelcome();
	}

	//------------------------------------------------------------------------------------------------
	protected void GC_ContinueWelcome(SCR_ButtonBaseComponent button)
	{
		if (!GC_WelcomeCurrent())
			return;
		m_bGC_TutorialStarted = true;
		m_GC_WelcomeManager = GC_LobbyManager.GetManager();
		if (m_GC_WelcomeManager && m_GC_WelcomeManager.GetLobbyPhase() == SCR_EGameModeState.PREGAME)
		{
			m_GC_WelcomeManager.m_OnLobbyPhaseChanged.Insert(GC_WelcomePhaseChanged);
			m_wGC_Welcome.FindAnyWidget("GuideWelcome").SetVisible(false);
			m_wGC_Welcome.FindAnyWidget("WelcomeShade").SetVisible(false);
			m_wGC_Welcome.FindAnyWidget("WelcomeWaiting").SetVisible(true);
			m_GC_Skip.m_OnClicked.Insert(GC_SkipWelcome);
			m_GC_Skip.GetRootWidget().SetVisible(true);
		}
		else
			GC_CloseWelcome();
		m_OnGC_FirstVisit.Invoke();
	}

	//------------------------------------------------------------------------------------------------
	protected void GC_SkipWelcome(SCR_ButtonBaseComponent button)
	{
		if (!GC_ShowRosterTips() || !m_wGC_Welcome || GetGame().GetPlayerController() != this
			|| !m_GC_WelcomeManager || m_GC_WelcomeManager != GC_LobbyManager.GetManager())
			return;
		GC_DismissRosterTips();
		GC_CloseWelcome();
		m_OnGC_FirstVisit.Invoke();
	}

	//------------------------------------------------------------------------------------------------
	protected void GC_OpenWelcomeDiscord(SCR_ButtonBaseComponent button)
	{
		if (!GC_WelcomeCurrent())
			return;
		PlatformService platform = GetGame().GetPlatformService();
		if (platform)
			platform.OpenBrowser("https://" + GC_DISCORD_HOST + "/");
	}

	//------------------------------------------------------------------------------------------------
	void GC_CloseWelcome()
	{
		GetGame().GetCallqueue().Remove(GC_TryWelcome);
		if (m_GC_WelcomeManager)
			m_GC_WelcomeManager.m_OnLobbyPhaseChanged.Remove(GC_WelcomePhaseChanged);
		m_GC_WelcomeManager = null;
		if (m_GC_Continue)
			m_GC_Continue.m_OnClicked.Remove(GC_ContinueWelcome);
		if (m_GC_Skip)
			m_GC_Skip.m_OnClicked.Remove(GC_SkipWelcome);
		if (m_GC_Discord)
			m_GC_Discord.m_OnClicked.Remove(GC_OpenWelcomeDiscord);
		if (m_wGC_Welcome)
			m_wGC_Welcome.RemoveFromHierarchy();
		m_wGC_Welcome = null;
		m_GC_Continue = null;
		m_GC_Skip = null;
		m_GC_Discord = null;
	}

	//------------------------------------------------------------------------------------------------
	void GC_NoticeFactionChoice()
	{
		m_bGC_ChoseFaction = true;
	}

	//------------------------------------------------------------------------------------------------
	void GC_DismissRosterTips()
	{
		m_bGC_RosterDismissed = true;
	}

}
