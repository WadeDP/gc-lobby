//! Keep native input, history, transport and commands. GC Lobby eligibility is rechecked as the active phase or player state changes.
modded class SCR_ChatPanel
{
	protected ref SCR_ChatMessageStyle m_GC_AdminChannelStyle;
	protected ref SCR_ChatMessageStyle m_GC_SpectatorChannelStyle;

	// Only GC menu opens choose a default. Leave channel switching and gameplay chat native.
	void GC_SelectMenuChannel()
	{
		GC_LobbyPlayerController player = GC_LobbyPlayerController.Cast(GetGame().GetPlayerController());
		if (!player || !m_ChatEntity || !GC_LobbyManager.GetManager())
			return;

		SCR_ChatComponent chat = GetChatComponent();
		if (!chat)
			return;

		BaseChatChannel preferred = m_ChatEntity.GetDefaultChannel();
		if (player.GC_WelcomeCurrent() || player.GC_ShowRosterTips())
		{
			for (int i = 0; i < m_ChatEntity.GetChannelsCount(); i++)
			{
				BaseChatChannel channel = m_ChatEntity.GetChannel(i);
				if (GC_LobbyAdminChatChannel.Cast(channel))
				{
					preferred = channel;
					break;
				}
			}
		}

		if (preferred && preferred.IsAvailable(chat))
			SetActiveChannel(preferred);
	}

	//------------------------------------------------------------------------------------------------
	override void Internal_Open()
	{
		// Lobby menus can attach before the local player controller is published.
		// Initialize on the user's first open, once native chat ownership exists.
		if (GC_LobbyManager.GetManager() && !m_ActiveChannel && m_ChatEntity && GetChatComponent())
		{
			BaseChatChannel defaultChannel = m_ChatEntity.GetDefaultChannel();
			if (defaultChannel)
				SetActiveChannel(defaultChannel);
		}
		super.Internal_Open();
	}

	//------------------------------------------------------------------------------------------------
	override void OnUpdateChat(float timeSlice)
	{
		if (IsOpen() && m_ActiveChannel && GC_LobbyManager.GetManager())
		{
			SCR_ChatComponent chat = GetChatComponent();
			if (chat && !m_ActiveChannel.IsAvailable(chat))
				CycleChannels(true);
		}
		super.OnUpdateChat(timeSlice);
		if (m_GC_Completion && m_GC_Completion.HasMatches())
			GC_UpdateCompletion();
	}

	//------------------------------------------------------------------------------------------------
	bool GC_NeedsMenuUpdate()
	{
		return IsOpen() || m_bAlwaysVisible || GetFadeInOutAnimator().GetState() != SCR_FadeInOutAnimator.STATE_FADING_DONE;
	}

	//------------------------------------------------------------------------------------------------
	override protected SCR_ChatMessageStyle GetChannelStyle(BaseChatChannel channel)
	{
		if (!channel || !GC_LobbyManager.GetManager())
			return super.GetChannelStyle(channel);

		switch (channel.Type())
		{
			case GC_LobbyGlobalChatChannel:
				return m_GlobalChannelStyle;
			case GC_LobbyFactionChatChannel:
				return m_FactionChannelStyle;
			case GC_LobbyGroupChatChannel:
				return m_GroupChannelStyle;
			case GC_LobbyVehicleChatChannel:
				return m_VehicleChannelStyle;
			case GC_LobbyLocalChatChannel:
				return m_LocalChannelStyle;
			case GC_LobbyAdminChatChannel:
				if (!m_GC_AdminChannelStyle)
					m_GC_AdminChannelStyle = GC_CreateChannelStyle("Admin", "6", "gameMaster", 0.86, 0.7, 0.37);
				return m_GC_AdminChannelStyle;
			case GC_LobbySpectatorChatChannel:
				if (!m_GC_SpectatorChannelStyle)
					m_GC_SpectatorChannelStyle = GC_CreateChannelStyle("Spectator", "7", "death", 0.57, 0.76, 0.83);
				return m_GC_SpectatorChannelStyle;
		}

		return super.GetChannelStyle(channel);
	}

	//------------------------------------------------------------------------------------------------
	protected SCR_ChatMessageStyle GC_CreateChannelStyle(string name, string prefix, string iconName, float red, float green, float blue)
	{
		SCR_ChatMessageStyle style = new SCR_ChatMessageStyle();
		style.m_Color = new Color(red, green, blue, 1);
		style.m_sName = name;
		name.ToLower();
		style.m_sNameLower = name;
		style.m_sPrefix = prefix;
		style.m_bColoredBadge = true;
		style.m_bColoredIcon = true;
		style.m_bColoredPlayerName = true;
		style.m_IconImageset = "{2EFEA2AF1F38E7F0}UI/Textures/Icons/icons_wrapperUI-64.imageset";
		style.m_sIconName = iconName;
		return style;
	}
}

//! Native gameplay and menu chat share this row renderer. Unlike the selector,
//! it hardcodes the chat atlas and exposes no per-message icon invoker.
modded class SCR_ChatMessageLineComponent
{
	protected Widget m_wGC_AdminLine;
	protected TextWidget m_wGC_AdminSender;
	protected TextWidget m_wGC_AdminBody;

	//------------------------------------------------------------------------------------------------
	//! Native history reuses each line for other channels and empty slots.
	protected void GC_ResetAdminLine()
	{
		if (!m_wGC_AdminLine || !m_wGC_AdminLine.IsVisible())
			return;

		m_wGC_AdminLine.SetVisible(false);
		m_Widgets.m_wMessageText.GetParent().SetVisible(true);
	}

	//------------------------------------------------------------------------------------------------
	override void SetEmptyMessage()
	{
		GC_ResetAdminLine();
		super.SetEmptyMessage();
	}

	//------------------------------------------------------------------------------------------------
	//! Native chat has one plain text widget. Keep user content literal in both fields.
	protected void GC_ShowAdminLine(SCR_ChatMessageGeneral message, Color channelColor)
	{
		m_Widgets.m_wMessageText.SetColor(channelColor);
		if (!m_wGC_AdminLine)
		{
			m_wGC_AdminLine = GetGame().GetWorkspace().CreateWidgets("{6AC1DC8D3F502148}UI/layouts/Lobby_AdminChatLine.layout", m_Widgets.m_wMessageText.GetParent().GetParent());
			if (!m_wGC_AdminLine)
				return;

			m_wGC_AdminSender = TextWidget.Cast(m_wGC_AdminLine.FindAnyWidget("Sender"));
			m_wGC_AdminBody = TextWidget.Cast(m_wGC_AdminLine.FindAnyWidget("Body"));
			m_wGC_AdminSender.SetFlags(WidgetFlags.NO_LOCALIZATION);
			m_wGC_AdminBody.SetFlags(WidgetFlags.NO_LOCALIZATION);
		}

		Color senderColor = channelColor;
		if (GC_DiscordAdminChatMessage.Cast(message) || (message.m_iSenderId > 0 && SCR_Global.IsAdmin(message.m_iSenderId)))
			senderColor = GC_LobbyPalette.AdminName();

		m_wGC_AdminSender.SetColor(senderColor);
		m_wGC_AdminSender.SetText(message.m_sSenderName + ":");
		m_wGC_AdminBody.SetColor(channelColor);
		m_wGC_AdminBody.SetText(message.m_sMessage);
		m_Widgets.m_wMessageText.GetParent().SetVisible(false);
		m_wGC_AdminLine.SetVisible(true);
	}

	//------------------------------------------------------------------------------------------------
	override void SetMessage(notnull SCR_ChatMessage msg, notnull SCR_ChatMessageStyle style)
	{
		GC_ResetAdminLine();
		GC_LobbyNoticeChatMessage notice = GC_LobbyNoticeChatMessage.Cast(msg);
		if (notice && GC_LobbyManager.GetManager())
		{
			super.SetMessage(msg, style);
			Color gold = Color.FromRGBA(255, 210, 95, 255);
			m_Widgets.m_wBadge.SetColor(gold);
			m_Widgets.m_wTypeImage.LoadImageFromSet(0, "{2EFEA2AF1F38E7F0}UI/Textures/Icons/icons_wrapperUI-64.imageset", notice.m_sIcon);
			m_Widgets.m_wTypeImage.SetColor(gold);
			m_Widgets.m_wMessageText.SetColor(gold);
			return;
		}

		if (GC_DiscordChatMessage.Cast(msg) && GC_LobbyManager.GetManager())
		{
			super.SetMessage(msg, style);
			m_Widgets.m_wBadge.SetColor(Color.FromRGBA(88, 101, 242, 255));
			m_Widgets.m_wTypeImage.LoadImageTexture(0, "{7DE52C14A13D1069}UI/Textures/MainMenu/Icons/Discord_textured_144_UI.edds");
			m_Widgets.m_wTypeImage.SetColor(Color.White);
			m_Widgets.m_wTypeImage.SetVisible(true);
			return;
		}

		SCR_ChatMessageGeneral general = SCR_ChatMessageGeneral.Cast(msg);
		if (!general || !GC_LobbyAdminChatChannel.Cast(general.m_Channel) || !GC_LobbyManager.GetManager())
		{
			super.SetMessage(msg, style);
			return;
		}

		ResourceName previousImageset = CHAT_IMAGESET;
		CHAT_IMAGESET = style.m_IconImageset;
		super.SetMessage(msg, style);
		CHAT_IMAGESET = previousImageset;
		if (GC_NewPlayerNotice.Cast(general))
		{
			m_Widgets.m_wTypeImage.LoadImageFromSet(0, style.m_IconImageset, "exclamationCircle");
			m_Widgets.m_wMessageText.SetColor(style.m_Color);
			m_Widgets.m_wMessageText.SetText(general.m_sMessage);
			return;
		}

		GC_ShowAdminLine(general, style.m_Color);
	}
}
