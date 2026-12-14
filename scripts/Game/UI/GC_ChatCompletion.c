//! Use the panel's actual message prefab without adding suggestions to chat history.
modded class SCR_ChatMessageLineComponent
{
	void GC_SetSuggestion(string text, bool selected, SCR_ChatMessageStyle channel, bool player)
	{
		Color tint = Color.White;
		if (selected)
		{
			tint = Color.FromRGBA(255, 210, 95, 255);
			text += "    [Tab]";
		}

		m_Widgets.m_wBackgroundImage.SetVisible(true);
		m_Widgets.m_wBackgroundImage.SetColor(Color.FromRGBA(0, 0, 0, 220));
		m_Widgets.m_wBadge.SetVisible(true);
		m_Widgets.m_wBadge.SetColor(tint);
		m_Widgets.m_wMessageText.SetFlags(WidgetFlags.NO_LOCALIZATION);
		m_Widgets.m_wMessageText.SetText(text);
		m_Widgets.m_wMessageText.SetColor(tint);
		m_Widgets.m_wTypeImage.SetVisible(true);
		m_Widgets.m_wTypeImage.SetColor(tint);
		if (channel)
			m_Widgets.m_wTypeImage.LoadImageFromSet(0, channel.m_IconImageset, channel.m_sIconName);
		else if (player)
			m_Widgets.m_wTypeImage.LoadImageFromSet(0, "{2EFEA2AF1F38E7F0}UI/Textures/Icons/icons_wrapperUI-64.imageset", "player");
		else
			m_Widgets.m_wTypeImage.LoadImageFromSet(0, "{2EFEA2AF1F38E7F0}UI/Textures/Icons/icons_wrapperUI-64.imageset", "gameMechanics");
	}
}

//! One snapshot per slash token. Keep a bounded pool of rows for the lifetime of the panel.
class GC_ChatCompletion
{
	protected ref array<string> m_aNames = {};
	protected ref map<string, ref SCR_ChatMessageStyle> m_mChannels = new map<string, ref SCR_ChatMessageStyle>();
	protected ref map<string, string> m_mLabels = new map<string, string>();
	protected ref array<string> m_aMatches = {};
	protected ref array<Widget> m_aRows = {};
	protected Widget m_wList;
	protected Widget m_wHiddenHints;
	protected ResourceName m_sRowLayout;
	protected string m_sBeforePlayer;
	protected ref map<string, string> m_mPlayerIdentities = new map<string, string>();
	protected int m_iSelected;
	protected int m_iFirst;
	protected static const int PAGE_SIZE = 5;

	//------------------------------------------------------------------------------------------------
	void Add(string name, string label = "", SCR_ChatMessageStyle channel = null)
	{
		if (name.IsEmpty() || name.Contains(" ") || m_mLabels.Contains(name))
			return;

		m_aNames.Insert(name);
		m_mLabels.Insert(name, label);
		if (channel)
			m_mChannels.Insert(name, channel);
	}

	//------------------------------------------------------------------------------------------------
	bool HasMatches()
	{
		return !m_aMatches.IsEmpty();
	}

	//------------------------------------------------------------------------------------------------
	string Selected()
	{
		return m_aMatches[m_iSelected];
	}

	//------------------------------------------------------------------------------------------------
	void Clear()
	{
		m_sBeforePlayer = string.Empty;
		m_mPlayerIdentities.Clear();
		m_aNames.Clear();
		m_mChannels.Clear();
		m_mLabels.Clear();
		m_aMatches.Clear();
		Hide();
	}

	//------------------------------------------------------------------------------------------------
	protected void Hide()
	{
		if (m_wList)
			m_wList.SetVisible(false);

		if (m_wHiddenHints)
		{
			m_wHiddenHints.SetVisible(true);
			m_wHiddenHints = null;
		}
	}

	//------------------------------------------------------------------------------------------------
	bool IsPlayerList()
	{
		return !m_sBeforePlayer.IsEmpty();
	}

	//------------------------------------------------------------------------------------------------
	//! Take a roster snapshot once on entering a player argument, never while typing the body.
	void CollectPlayers(string before)
	{
		if (before == m_sBeforePlayer)
			return;

		Clear();
		m_sBeforePlayer = before;
		GC_LobbyManager manager = GC_LobbyManager.GetManager();
		PlayerManager players = GetGame().GetPlayerManager();
		array<int> ids = {};
		players.GetPlayers(ids);
		foreach (int id : ids)
		{
			string name = players.GetPlayerName(id);
			string key = name;
			key.ToLower();
			if (key.IsEmpty())
				continue;

			if (m_mLabels.Contains(key))
			{
				m_mLabels.Set(key, string.Empty);
				continue;
			}

			m_mLabels.Insert(key, name);
			m_mPlayerIdentities.Insert(key, manager.GetPlayerVoiceIdentity(id));
			m_aNames.Insert(key);
		}

		m_aNames.Sort();
	}

	//------------------------------------------------------------------------------------------------
	string SelectedIdentity()
	{
		return m_mPlayerIdentities.Get(Selected());
	}

	//------------------------------------------------------------------------------------------------
	string CompletedText()
	{
		if (IsPlayerList())
			return m_sBeforePlayer + GC_ChatArguments.Quote(m_mLabels.Get(Selected())) + " ";

		string command = Selected();
		if (GC_ChatArguments.PlayerSlot(command) > 0)
			return "/" + command + " ";

		return "/" + command;
	}

	//------------------------------------------------------------------------------------------------
	bool NeedsCommands()
	{
		return !IsPlayerList() && m_mLabels.IsEmpty();
	}

	//------------------------------------------------------------------------------------------------
	void Filter(string prefix, Widget parent, ResourceName rowLayout)
	{
		string previous;
		if (HasMatches())
			previous = Selected();

		m_aMatches.Clear();
		m_iSelected = 0;
		m_iFirst = 0;
		foreach (string name : m_aNames)
		{
			if (!name.StartsWith(prefix) || (IsPlayerList() && (m_mLabels.Get(name).IsEmpty() || m_mPlayerIdentities.Get(name).IsEmpty())))
				continue;

			if (previous == name)
				m_iSelected = m_aMatches.Count();

			m_aMatches.Insert(name);
		}

		if (!HasMatches())
		{
			Hide();
			return;
		}

		if (!m_wList)
		{
			m_sRowLayout = rowLayout;
			m_wList = GetGame().GetWorkspace().CreateWidgets("{759C2D38BB821136}UI/layouts/Lobby_ChatCommands.layout", parent);
		}

		if (!m_wList)
		{
			Clear();
			return;
		}

		// The native channel-switch hint would describe the wrong arrow action here.
		Widget hints = parent.FindAnyWidget("Hints");
		if (hints && hints.IsVisible())
		{
			m_wHiddenHints = hints;
			hints.SetVisible(false);
		}

		m_wList.SetVisible(true);
		Draw();
	}

	//------------------------------------------------------------------------------------------------
	void Move(int step)
	{
		int count = m_aMatches.Count();
		m_iSelected = (m_iSelected + step + count) % count;
		Draw();
	}

	//------------------------------------------------------------------------------------------------
	protected void Draw()
	{
		int visible = Math.Min(PAGE_SIZE, m_aMatches.Count());
		m_iFirst = Math.ClampInt(m_iFirst, m_iSelected - visible + 1, m_iSelected);
		while (m_aRows.Count() < visible)
		{
			Widget row = GetGame().GetWorkspace().CreateWidgets(m_sRowLayout, m_wList);
			if (!row)
			{
				Clear();
				return;
			}

			m_aRows.Insert(row);
		}

		foreach (int i, Widget item : m_aRows)
		{
			item.SetVisible(i < visible);
			if (i >= visible)
				continue;

			string name = m_aMatches[m_iFirst + i];
			SCR_ChatMessageLineComponent line = SCR_ChatMessageLineComponent.Cast(item.FindHandler(SCR_ChatMessageLineComponent));
			if (!line)
			{
				Clear();
				return;
			}

			string caption = "/" + name;
			string label = m_mLabels.Get(name);
			if (IsPlayerList())
				caption = label;
			else if (!label.IsEmpty())
				caption += "    " + label;

			line.GC_SetSuggestion(caption, m_iFirst + i == m_iSelected, m_mChannels.Get(name), IsPlayerList());
		}
	}
}

//! The native change event has no completion UI and the native arrow listener cycles channels.
//! Intercept it only for a matching draft in the focused GC chat editor.
modded class SCR_ChatPanel
{
	protected ref GC_ChatCompletion m_GC_Completion;
	protected string m_sGC_RecipientPrefix;
	protected string m_sGC_RecipientIdentity;
	protected bool m_bGC_PrivateMessages;

	//------------------------------------------------------------------------------------------------
	//! Channel selection is local. The server independently authorizes every request.
	bool GC_CanUsePrivateMessages()
	{
		return IsOpen() && GC_LobbyAdminChatChannel.Cast(m_ActiveChannel) && SCR_Global.IsAdmin();
	}

	//------------------------------------------------------------------------------------------------
	//! Keep the selected account while editing the body, even if its display name is reused.
	string GC_SelectedRecipient()
	{
		return m_sGC_RecipientIdentity;
	}

	//------------------------------------------------------------------------------------------------
	protected void GC_ClearRecipient()
	{
		m_sGC_RecipientPrefix = string.Empty;
		m_sGC_RecipientIdentity = string.Empty;
	}

	//------------------------------------------------------------------------------------------------
	protected void GC_CollectCommands()
	{
		SCR_ChatPanelManager.GetInstance().GC_CollectChatCommands(m_GC_Completion, m_bGC_PrivateMessages);
		SCR_ChatComponent chat = GetChatComponent();
		if (!chat || !m_ChatEntity)
			return;

		for (int i = 0; i < m_ChatEntity.GetChannelsCount(); i++)
		{
			BaseChatChannel channel = m_ChatEntity.GetChannel(i);
			if (!chat.GetChannelState(i) || !channel || !channel.IsAvailable(chat))
				continue;

			SCR_ChatMessageStyle style = GetChannelStyle(channel);
			if (style && style.m_sPrefix.Length() == 1 && "0123456789".Contains(style.m_sPrefix))
				m_GC_Completion.Add(style.m_sPrefix, WidgetManager.Translate(style.m_sName), style);
		}
	}

	//------------------------------------------------------------------------------------------------
	override protected void Callback_OnEditBoxChange()
	{
		super.Callback_OnEditBoxChange();
		if (!IsOpen() || !GC_LobbyManager.GetManager())
			return;

		string draft = m_Widgets.m_MessageEditBox.GetText();
		if (!m_sGC_RecipientPrefix.IsEmpty() && !draft.StartsWith(m_sGC_RecipientPrefix))
			GC_ClearRecipient();

		string before;
		string prefix;
		string command = GetCommand(draft);
		bool allowPM = draft.StartsWith("/") && GC_CanUsePrivateMessages();
		if (m_bGC_PrivateMessages != allowPM)
		{
			m_bGC_PrivateMessages = allowPM;
			if (m_GC_Completion)
				m_GC_Completion.Clear();
		}

		if (!draft.StartsWith("/") || (command == GC_ChatArguments.PM && !allowPM)
			|| (draft.Contains(" ") && !GC_ChatArguments.PlayerPrefix(draft, command, before, prefix)))
		{
			if (m_GC_Completion && !m_GC_Completion.NeedsCommands())
				m_GC_Completion.Clear();

			return;
		}

		if (!m_GC_Completion)
			m_GC_Completion = new GC_ChatCompletion();

		if (!before.IsEmpty())
			m_GC_Completion.CollectPlayers(before);
		else
		{
			if (m_GC_Completion.IsPlayerList())
				m_GC_Completion.Clear();

			if (m_GC_Completion.NeedsCommands())
				GC_CollectCommands();

			prefix = command;
		}

		m_GC_Completion.Filter(prefix, m_Widgets.m_EditOverlay, m_sChatMessageLineLayout);
	}

	//------------------------------------------------------------------------------------------------
	protected bool GC_CanComplete()
	{
		return m_GC_Completion && m_GC_Completion.HasMatches() && IsOpen() && GC_LobbyManager.GetManager()
			&& m_bGC_PrivateMessages == GC_CanUsePrivateMessages()
			&& GetGame().GetWorkspace().GetFocusedWidget() == m_Widgets.m_MessageEditBox;
	}

	//------------------------------------------------------------------------------------------------
	override protected void Callback_OnSwitchChannelAction(float value, EActionTrigger reason)
	{
		if (!GC_CanComplete())
		{
			super.Callback_OnSwitchChannelAction(value, reason);
			return;
		}

		if (value > 0)
			m_GC_Completion.Move(-1);
		else if (value < 0)
			m_GC_Completion.Move(1);
	}

	//------------------------------------------------------------------------------------------------
	protected void GC_UpdateCompletion()
	{
		if (!GC_CanComplete())
		{
			m_GC_Completion.Clear();
			return;
		}

		InputManager input = GetGame().GetInputManager();
		// This context carries ChatContext's actions as well as Tab during text entry.
		input.ActivateContext("GC_ChatSuggestions", 1);
		if (input.GetActionValue("GC_CompleteChatCommand") > 0)
			GC_CompleteCommand();
	}

	//------------------------------------------------------------------------------------------------
	protected void GC_CompleteCommand()
	{
		if (!GC_CanComplete())
			return;

		string completed = m_GC_Completion.CompletedText();
		if (m_GC_Completion.IsPlayerList())
		{
			m_sGC_RecipientPrefix = completed;
			m_sGC_RecipientIdentity = m_GC_Completion.SelectedIdentity();
		}

		m_Widgets.m_MessageEditBox.SetText(completed);
		m_GC_Completion.Clear();
		if (completed.EndsWith(" "))
			Callback_OnEditBoxChange();
	}

	//------------------------------------------------------------------------------------------------
	override void Internal_Close()
	{
		GC_ClearRecipient();
		if (m_GC_Completion)
			m_GC_Completion.Clear();

		super.Internal_Close();
	}
}
