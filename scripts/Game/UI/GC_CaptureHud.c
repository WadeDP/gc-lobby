//! Short-lived owner snapshots keep late joiners current without adding entries to message history.
modded class GC_LobbyPlayerController
{
	protected ref array<Widget> m_aGC_CaptureCards = {};
	protected float m_fGC_CaptureExpiry;
	protected bool m_bGC_CaptureSent;
	protected static const ResourceName CAPTURE_LAYOUT = "{7DA69912B01562D2}UI/layouts/Mission/Lobby_CaptureProgress.layout";

	//------------------------------------------------------------------------------------------------
	void GC_SendCaptureHud(array<string> titles, array<string> leftKeys, array<string> rightKeys, array<string> states, array<vector> bars, array<bool> dual)
	{
		if (!Replication.IsServer() || (!m_bGC_CaptureSent && titles.IsEmpty()))
			return;
		m_bGC_CaptureSent = !titles.IsEmpty();
		Rpc(GC_RpcDoCaptureHud, titles, leftKeys, rightKeys, states, bars, dual);
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Unreliable, RplRcver.Owner)]
	protected void GC_RpcDoCaptureHud(array<string> titles, array<string> leftKeys, array<string> rightKeys, array<string> states, array<vector> bars, array<bool> dual)
	{
		if (!GC_CanShowCaptureHud())
			return;
		if (titles.IsEmpty())
		{
			GC_CloseCaptureHud();
			return;
		}
		bool start = m_aGC_CaptureCards.IsEmpty();
		while (m_aGC_CaptureCards.Count() > titles.Count())
		{
			int last = m_aGC_CaptureCards.Count() - 1;
			m_aGC_CaptureCards[last].RemoveFromHierarchy();
			m_aGC_CaptureCards.Remove(last);
		}
		foreach (int i, string title : titles)
		{
			if (i == m_aGC_CaptureCards.Count())
			{
				Widget card = GetGame().GetWorkspace().CreateWidgets(CAPTURE_LAYOUT, GetGame().GetWorkspace());
				if (!card)
					break;
				m_aGC_CaptureCards.Insert(card);
			}
			GC_DrawCapture(m_aGC_CaptureCards[i], title, leftKeys[i], rightKeys[i], states[i], bars[i], dual[i]);
		}
		m_fGC_CaptureExpiry = GetGame().GetWorld().GetWorldTime() + 2500;
		if (start && !m_aGC_CaptureCards.IsEmpty())
		{
			GC_PositionCaptures();
			GetGame().GetCallqueue().CallLater(GC_PositionCaptures, 200, true);
		}
	}

	//------------------------------------------------------------------------------------------------
	protected void GC_DrawCapture(Widget card, string title, string leftKey, string rightKey, string state, vector bar, bool dual)
	{
		TextWidget.Cast(card.FindAnyWidget("Objective")).SetText(title);
		bool paused = state == "PAUSED";
		if (paused)
			state = "CONTESTED";
		TextWidget.Cast(card.FindAnyWidget("Status")).SetText(state);
		int direction = bar[2];
		ImageWidget arrow = ImageWidget.Cast(card.FindAnyWidget("Arrow"));
		arrow.SetVisible(direction != 0);
		arrow.SetRotation(-90 * direction);
		card.FindAnyWidget("PauseLeft").SetVisible(paused);
		card.FindAnyWidget("PauseRight").SetVisible(paused);

		TextWidget left = TextWidget.Cast(card.FindAnyWidget("LeftKey"));
		TextWidget right = TextWidget.Cast(card.FindAnyWidget("RightKey"));
		left.SetVisible(dual);
		right.SetVisible(dual);
		card.FindAnyWidget("Center").SetVisible(dual);
		Widget track = card.FindAnyWidget("Track");
		float origin = 14;
		float span = 380;
		if (dual)
		{
			left.SetText(leftKey);
			right.SetText(rightKey);
			origin = 204;
			span = 136;
			FrameSlot.SetPosX(track, origin - span);
			FrameSlot.SetSizeX(track, span * 2);
		}
		else
		{
			FrameSlot.SetPosX(track, origin);
			FrameSlot.SetSizeX(track, span);
		}
		GC_DrawCaptureFill(card, "Left", leftKey, origin, -span * bar[0], dual && bar[0] > 0);
		GC_DrawCaptureFill(card, "", rightKey, origin, span * bar[1], !dual || bar[1] > 0);
	}

	//------------------------------------------------------------------------------------------------
	protected void GC_DrawCaptureFill(Widget card, string prefix, string key, float origin, float offset, bool visible)
	{
		Widget fill = card.FindAnyWidget(prefix + "Fill");
		Widget head = card.FindAnyWidget(prefix + "Head");
		fill.SetVisible(visible);
		head.SetVisible(visible);
		if (!visible)
			return;
		Faction faction;
		if (!key.IsEmpty())
			faction = GetGame().GetFactionManager().GetFactionByKey(key);
		if (faction)
			fill.SetColor(faction.GetFactionColor());
		else
			fill.SetColor(Color.White);
		FrameSlot.SetPosX(fill, origin + Math.Min(0, offset));
		FrameSlot.SetSizeX(fill, Math.AbsFloat(offset));
		FrameSlot.SetPosX(head, origin - 2 + offset);
	}

	//------------------------------------------------------------------------------------------------
	protected bool GC_CanShowCaptureHud()
	{
		GC_LobbyGameMode mode = GC_LobbyGameMode.GetGameMode();
		return mode && mode.GetState() == SCR_EGameModeState.GAME && GetGame().GetPlayerController() == this;
	}

	//------------------------------------------------------------------------------------------------
	protected void GC_PositionCaptures()
	{
		if (!GC_CanShowCaptureHud() || GetGame().GetWorld().GetWorldTime() >= m_fGC_CaptureExpiry)
		{
			GC_CloseCaptureHud();
			return;
		}
		float top = GC_AdminMessagePopupComponent.GetNextMessageTop();
		if (GC_AnnouncementActive() || GC_SetupActive())
			top += 42;
		foreach (Widget card : m_aGC_CaptureCards)
		{
			FrameSlot.SetPos(card, 0, top);
			top += 66;
		}
	}

	//------------------------------------------------------------------------------------------------
	void GC_CloseCaptureHud()
	{
		GetGame().GetCallqueue().Remove(GC_PositionCaptures);
		foreach (Widget card : m_aGC_CaptureCards)
		{
			if (card)
				card.RemoveFromHierarchy();
		}
		m_aGC_CaptureCards.Clear();
	}
}
