//! Short-lived owner snapshots keep late joiners current without adding entries to message history.
modded class GC_LobbyPlayerController
{
	protected ref array<Widget> m_aGC_CaptureCards = {};
	protected float m_fGC_CaptureExpiry;
	protected static const ResourceName CAPTURE_LAYOUT = "{7DA69912B01562D2}UI/layouts/Mission/Lobby_CaptureProgress.layout";

	//------------------------------------------------------------------------------------------------
	void GC_SendCaptureHud(array<string> titles, array<string> keys, array<string> states, array<float> positions, array<int> directions)
	{
		if (Replication.IsServer())
			Rpc(GC_RpcDoCaptureHud, titles, keys, states, positions, directions);
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Unreliable, RplRcver.Owner)]
	protected void GC_RpcDoCaptureHud(array<string> titles, array<string> keys, array<string> states, array<float> positions, array<int> directions)
	{
		if (!GC_CanShowCaptureHud())
			return;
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
			GC_DrawCapture(m_aGC_CaptureCards[i], title, keys[i], states[i], positions[i], directions[i]);
		}
		m_fGC_CaptureExpiry = GetGame().GetWorld().GetWorldTime() + 2500;
		if (start && !m_aGC_CaptureCards.IsEmpty())
		{
			GC_PositionCaptures();
			GetGame().GetCallqueue().CallLater(GC_PositionCaptures, 200, true);
		}
	}

	//------------------------------------------------------------------------------------------------
	protected void GC_DrawCapture(Widget card, string title, string key, string state, float position, int direction)
	{
		TextWidget.Cast(card.FindAnyWidget("Objective")).SetText(title);
		bool paused = state == "PAUSED";
		if (paused)
			state = "CONTESTED";
		TextWidget.Cast(card.FindAnyWidget("Status")).SetText(state);
		ImageWidget arrow = ImageWidget.Cast(card.FindAnyWidget("Arrow"));
		arrow.SetVisible(direction != 0);
		arrow.SetRotation(-90 * direction);
		card.FindAnyWidget("PauseLeft").SetVisible(paused);
		card.FindAnyWidget("PauseRight").SetVisible(paused);

		Faction faction;
		if (!key.IsEmpty())
			faction = GetGame().GetFactionManager().GetFactionByKey(key);
		Widget fill = card.FindAnyWidget("Fill");
		if (faction)
			fill.SetColor(faction.GetFactionColor());
		else
			fill.SetColor(Color.White);
		float offset = position * 190;
		FrameSlot.SetPosX(fill, 204 + Math.Min(0, offset));
		FrameSlot.SetSizeX(fill, Math.AbsFloat(offset));
		FrameSlot.SetPosX(card.FindAnyWidget("Head"), 202 + offset);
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
