//! Native menu lifetime, focus and input ownership for the full-screen tools.
class GC_AdminToolsMenu : ChimeraMenuBase
{
	protected ref GC_LobbyMenuChat m_MenuChat;

	//------------------------------------------------------------------------------------------------
	override void OnMenuOpen()
	{
		super.OnMenuOpen();
		m_MenuChat = new GC_LobbyMenuChat();
		m_MenuChat.Start(this);
		SCR_PlayerController controller = SCR_PlayerController.Cast(GetGame().GetPlayerController());
		if (controller)
			controller.GC_RequestAdminViewOpen(false);
		GetGame().GetInputManager().AddActionListener("MenuBack", EActionTrigger.DOWN, OnBack);
	}

	//------------------------------------------------------------------------------------------------
	//! The server may lose a role before the client receives a notification.
	override void OnMenuUpdate(float tDelta)
	{
		super.OnMenuUpdate(tDelta);
		if (!GC_AdminSession.HasAccess(GetGame().GetPlayerController()))
		{
			Close();
			return;
		}

		if (m_MenuChat)
			m_MenuChat.Update(tDelta);
	}

	//------------------------------------------------------------------------------------------------
	override void OnMenuFocusGained()
	{
		super.OnMenuFocusGained();
		if (m_MenuChat)
			m_MenuChat.Show();
		WidgetManager.SetCursor(0);
	}

	//------------------------------------------------------------------------------------------------
	override void OnMenuFocusLost()
	{
		if (m_MenuChat)
			m_MenuChat.Hide();
		super.OnMenuFocusLost();
	}

	//------------------------------------------------------------------------------------------------
	protected void OnBack()
	{
		if (IsFocused() && (!m_MenuChat || !m_MenuChat.IsOpen()))
			GetGame().GetCallqueue().CallLater(Close, 0);
	}

	//------------------------------------------------------------------------------------------------
	override void OnMenuClose()
	{
		if (m_MenuChat)
			m_MenuChat.Stop();
		m_MenuChat = null;
		GC_AdminToolsComponent panel = GC_AdminToolsComponent.Cast(GetRootWidget().FindHandler(GC_AdminToolsComponent));
		if (panel)
			panel.HidePlayerLists();
		GetGame().GetCallqueue().Remove(Close);
		GetGame().GetInputManager().RemoveActionListener("MenuBack", EActionTrigger.DOWN, OnBack);
		super.OnMenuClose();
	}
}
