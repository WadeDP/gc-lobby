//! Use the panel's actual message prefab without adding suggestions to chat history.
modded class SCR_ChatMessageLineComponent
{
	void GC_SetSuggestion(string text, bool selected, SCR_ChatMessageStyle channel)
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
		m_Widgets.m_wMessageText.SetText(text);
		m_Widgets.m_wMessageText.SetColor(tint);
		m_Widgets.m_wTypeImage.SetVisible(true);
		m_Widgets.m_wTypeImage.SetColor(tint);
		if (channel)
			m_Widgets.m_wTypeImage.LoadImageFromSet(0, channel.m_IconImageset, channel.m_sIconName);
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
	bool NeedsCommands()
	{
		return m_mLabels.IsEmpty();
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
			if (!name.StartsWith(prefix))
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
			if (!label.IsEmpty())
				caption += "    " + label;

			line.GC_SetSuggestion(caption, m_iFirst + i == m_iSelected, m_mChannels.Get(name));
		}
	}
}

//! The native change event has no completion UI and the native arrow listener cycles channels.
//! Intercept it only for a matching draft in the focused GC chat editor.
modded class SCR_ChatPanel
{
	protected ref GC_ChatCompletion m_GC_Completion;

	//------------------------------------------------------------------------------------------------
	protected void GC_CollectCommands()
	{
		SCR_ChatPanelManager.GetInstance().GC_CollectChatCommands(m_GC_Completion);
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
		if (!draft.StartsWith("/") || draft.Contains(" "))
		{
			if (m_GC_Completion && !m_GC_Completion.NeedsCommands())
				m_GC_Completion.Clear();

			return;
		}

		if (!m_GC_Completion)
			m_GC_Completion = new GC_ChatCompletion();

		if (m_GC_Completion.NeedsCommands())
			GC_CollectCommands();

		m_GC_Completion.Filter(GetCommand(draft), m_Widgets.m_EditOverlay, m_sChatMessageLineLayout);
	}

	//------------------------------------------------------------------------------------------------
	protected bool GC_CanComplete()
	{
		return m_GC_Completion && m_GC_Completion.HasMatches() && IsOpen() && GC_LobbyManager.GetManager()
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

		m_Widgets.m_MessageEditBox.SetText("/" + m_GC_Completion.Selected());
		m_GC_Completion.Clear();
	}

	//------------------------------------------------------------------------------------------------
	override void Internal_Close()
	{
		if (m_GC_Completion)
			m_GC_Completion.Clear();

		super.Internal_Close();
	}
}
