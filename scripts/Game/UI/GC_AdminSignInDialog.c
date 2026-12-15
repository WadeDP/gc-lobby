//! Uses the game's #login command. This dialog never grants an admin role.
class GC_AdminSignInDialog : SCR_EditboxDialogUi
{
	protected GC_AdminSession m_Manager;
	protected bool m_bPending;

	//------------------------------------------------------------------------------------------------
	//! Same native command path as the standard chat, without chat UI history.
	static bool SendLogin(PlayerController controller, string password)
	{
		SCR_ChatComponent chat = SCR_ChatComponent.Cast(controller.FindComponent(SCR_ChatComponent));
		ScriptedChatEntity chatEntity = ScriptedChatEntity.Cast(GetGame().GetChat());
		if (!chat || !chatEntity || !chatEntity.GetDefaultChannel())
			return false;

		int channel = chatEntity.GetChannelId(chatEntity.GetDefaultChannel());
		if (channel < 0)
			return false;
		chat.SendMessage("#login " + password, channel);
		return true;
	}

	//------------------------------------------------------------------------------------------------
	override protected void OnMenuOpen(SCR_ConfigurableDialogUiPreset preset)
	{
		super.OnMenuOpen(preset);
		SetTitle("Sign in");
		SetMessage("Admin password");
		SetWarningMessage("");
		FindButton("confirm").SetLabel("Sign in");
		m_Manager = GC_AdminSession.GetManager();
		if (m_Manager)
			m_Manager.m_OnPlayerRoleChanged.Insert(OnRoleChanged);
		m_OnCloseStart.Insert(OnClosing);
	}

	//------------------------------------------------------------------------------------------------
	override protected void OnConfirm()
	{
		if (m_bPending || m_bIsClosing || !m_Manager || m_Manager != GC_AdminSession.GetManager())
			return;

		PlayerController controller = GetGame().GetPlayerController();
		if (!controller)
			return;
		if (SCR_Global.IsAdmin(controller.GetPlayerId()))
		{
			Close();
			return;
		}

		string password = m_Editbox.GetValue();
		if (password.Contains("\n") || password.Contains("\r"))
		{
			SetWarningMessage("Enter the admin password on one line.");
			return;
		}
		if (!SendLogin(controller, password))
		{
			SetWarningMessage("Sign-in is unavailable. Rejoin the server and try again.");
			return;
		}

		m_bPending = true;
		FindButton("confirm").SetEnabled(false);
		SetWarningMessage("");
		SetMessage("Signing in...");
		m_Editbox.SetValue("");
		password = string.Empty;
		GetGame().GetCallqueue().CallLater(OnSignInTimeout, 10000);
		GetGame().GetCallqueue().CallLater(OnRoleChanged, 250, true, controller.GetPlayerId());
		OnRoleChanged(controller.GetPlayerId());
	}

	//------------------------------------------------------------------------------------------------
	protected void OnRoleChanged(int playerId)
	{
		PlayerController controller = GetGame().GetPlayerController();
		if (!m_bPending || m_bIsClosing || !controller || controller.GetPlayerId() != playerId)
			return;
		if (m_Manager == GC_AdminSession.GetManager() && SCR_Global.IsAdmin(playerId))
			Close();
	}

	//------------------------------------------------------------------------------------------------
	protected void OnSignInTimeout()
	{
		if (m_bIsClosing)
			return;
		GetGame().GetCallqueue().Remove(OnRoleChanged);
		m_bPending = false;
		SetMessage("Admin password");
		FindButton("confirm").SetEnabled(true);
		SetWarningMessage("Sign-in was not confirmed. Check your password and try again.");
	}

	//------------------------------------------------------------------------------------------------
	protected void OnClosing()
	{
		GetGame().GetCallqueue().Remove(OnSignInTimeout);
		GetGame().GetCallqueue().Remove(OnRoleChanged);
		m_bPending = false;
		if (m_Editbox)
			m_Editbox.SetValue("");
		if (m_Manager)
			m_Manager.m_OnPlayerRoleChanged.Remove(OnRoleChanged);
		m_Manager = null;
	}
}
