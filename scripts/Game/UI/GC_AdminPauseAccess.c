//! Adds one row through the native pause events without changing stock rows or editor permissions.
class GC_AdminPauseAccess
{
	protected static const ResourceName PAUSE_ACCESS_BUTTON_LAYOUT = "{A934F7BC18E24510}UI/layouts/Admin/Lobby_PauseAdminButton.layout";
	protected PauseMenuUI m_PauseMenu;
	protected Widget m_wPauseAdminButton;
	protected SCR_ButtonTextComponent m_PauseAdminButton;
	protected ref GC_AdminSignInDialog m_AdminSignInDialog;

	protected GC_AdminSession m_Session;

	//------------------------------------------------------------------------------------------------
	void Start(GC_AdminSession session)
	{
		m_Session = session;
		PauseMenuUI.m_OnPauseMenuOpened.Insert(OnPauseMenuOpened);
		PauseMenuUI.m_OnPauseMenuClosed.Insert(OnPauseMenuClosed);
	}

	//------------------------------------------------------------------------------------------------
	void Stop()
	{
		PauseMenuUI.m_OnPauseMenuOpened.Remove(OnPauseMenuOpened);
		PauseMenuUI.m_OnPauseMenuClosed.Remove(OnPauseMenuClosed);
		OnPauseMenuClosed();
		GetGame().GetCallqueue().Remove(OpenTools);
		m_Session = null;
	}

	//------------------------------------------------------------------------------------------------
	protected void OnPauseMenuOpened()
	{
		OnPauseMenuClosed();
		if (GC_AdminSession.GetManager() != m_Session || !GetGame().GetPlayerController())
			return;
		m_PauseMenu = PauseMenuUI.Cast(GetGame().GetMenuManager().GetTopMenu());
		if (!m_PauseMenu)
			return;
		Widget root = m_PauseMenu.GetRootWidget();
		Widget buttonParent = root.FindAnyWidget("ButtonRow");
		if (!buttonParent || root.FindAnyWidget("PauseAdminTools"))
			return;
		Widget anchor = root.FindAnyWidget("EditorUnlimitedClose");
		if (!anchor)
			anchor = root.FindAnyWidget("Continue");
		int order;
		if (anchor)
			order = anchor.GetZOrder() + 1;
		m_wPauseAdminButton = CreatePauseRow(buttonParent, "PauseAdminTools", "Admin Tools", "admin", order);
		m_PauseAdminButton = SCR_ButtonTextComponent.Cast(m_wPauseAdminButton.FindHandler(SCR_ButtonTextComponent));
		m_PauseAdminButton.m_OnClicked.Insert(OnPauseAdminToolsClicked);
	}

	//------------------------------------------------------------------------------------------------
	protected void OnPauseMenuClosed()
	{
		CloseAdminSignIn();
		if (m_PauseAdminButton)
			m_PauseAdminButton.m_OnClicked.Remove(OnPauseAdminToolsClicked);
		if (m_wPauseAdminButton)
			m_wPauseAdminButton.RemoveFromHierarchy();
		m_PauseAdminButton = null;
		m_wPauseAdminButton = null;
		m_PauseMenu = null;
	}

	//------------------------------------------------------------------------------------------------
	static Widget CreatePauseRow(Widget parent, string name, string label, string icon, int order)
	{
		Widget row = GetGame().GetWorkspace().CreateWidgets(PAUSE_ACCESS_BUTTON_LAYOUT, parent);
		row.SetName(name);
		row.SetZOrder(order);
		SCR_ButtonTextComponent button = SCR_ButtonTextComponent.Cast(row.FindHandler(SCR_ButtonTextComponent));
		button.SetText(label);
		ImageWidget image = ImageWidget.Cast(row.FindAnyWidget("Image0"));
		image.LoadImageFromSet(0, "{3262679C50EF4F01}UI/Textures/Icons/icons_wrapperUI.imageset", icon);
		return row;
	}

	//------------------------------------------------------------------------------------------------
	protected void OnPauseAdminToolsClicked()
	{
		if (!m_PauseMenu || m_Session != GC_AdminSession.GetManager() || !GetGame().GetPlayerController())
			return;

		if (GC_AdminSession.HasAccess(GetGame().GetPlayerController()))
		{
			m_PauseMenu.Close();
			GetGame().GetCallqueue().CallLater(OpenTools, 0, false, GetGame().GetPlayerController());
			return;
		}

		CloseAdminSignIn();
		m_AdminSignInDialog = new GC_AdminSignInDialog();
		SCR_ConfigurableDialogUi.CreateFromPreset("{471EFCF445C3E9C6}Configs/ServerBrowser/JoiningDialogs.conf", "PASSWORD_REQUIRED", m_AdminSignInDialog);
		m_AdminSignInDialog.m_OnClose.Insert(OnAdminSignInClosed);
	}

	//------------------------------------------------------------------------------------------------
	protected void OnAdminSignInClosed()
	{
		if (!m_AdminSignInDialog)
			return;
		m_AdminSignInDialog.m_OnClose.Remove(OnAdminSignInClosed);
		m_AdminSignInDialog = null;
	}

	//------------------------------------------------------------------------------------------------
	protected void CloseAdminSignIn()
	{
		if (!m_AdminSignInDialog)
			return;

		m_AdminSignInDialog.m_OnClose.Remove(OnAdminSignInClosed);
		m_AdminSignInDialog.Close();
		m_AdminSignInDialog = null;
	}

	//------------------------------------------------------------------------------------------------
	protected void OpenTools(PlayerController controller)
	{
		if (m_Session && m_Session == GC_AdminSession.GetManager() && controller == GetGame().GetPlayerController())
			GC_AdminToolsComponent.Open();
	}
}
