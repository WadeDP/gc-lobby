//! Snap the moving tick in screen space so its two edges never round independently.
class GC_CaptureTickAnimation : WidgetAnimationPosition
{
	//------------------------------------------------------------------------------------------------
	static void Place(Widget tick, float x)
	{
		WorkspaceWidget workspace = GetGame().GetWorkspace();
		float parentX, parentY;
		tick.GetParent().GetScreenPos(parentX, parentY);
		// Stay clear of both integer and half-pixel boundaries after the DPI round trip.
		float center = Math.Round(parentX + workspace.DPIScale(x)) + 0.25;
		FrameSlot.SetPosX(tick, workspace.DPIUnscale(center - parentX));
	}

	//------------------------------------------------------------------------------------------------
	protected override void Animate(bool finished)
	{
		if (m_wWidget && m_wWidget.GetParent())
			Place(m_wWidget, Math.Lerp(m_fValueDefault[0], m_fValueTarget[0], m_fValue));
	}
}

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
			GC_RemoveCaptureCard(m_aGC_CaptureCards[last]);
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
		TextWidget objective = TextWidget.Cast(card.FindAnyWidget("Objective"));
		bool sameObjective = objective.GetText() == title;
		objective.SetText(title);
		bool paused = state == "PAUSED" || state == "CONTESTED";
		if (paused && dual)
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
		Widget center = card.FindAnyWidget("Center");
		bool labeled = !rightKey.IsEmpty();
		string leftLabel = leftKey;
		string rightLabel = rightKey;
		if (!dual && labeled)
		{
			leftLabel = rightKey;
			int percent = Math.Floor(bar[1] * 100);
			rightLabel = percent.ToString() + "%";
		}

		// Reused cards and changes of scale must start at the authoritative position.
		bool animate = sameObjective && !paused && center.IsVisible() == dual
			&& left.GetText() == leftLabel && (!dual || right.GetText() == rightLabel);
		left.SetVisible(labeled);
		right.SetVisible(labeled);
		center.SetVisible(dual);
		left.SetText(leftLabel);
		right.SetText(rightLabel);

		float start = 14;
		if (labeled)
			start = 68;
		float span = 204 - start;
		Widget track = card.FindAnyWidget("Track");
		FrameSlot.SetPosX(track, start);
		FrameSlot.SetSizeX(track, 2 * span);
		if (dual)
			start = 204;
		else
			span *= 2;
		GC_DrawCaptureFill(card, "Left", leftKey, 204, span * bar[0], false, animate);
		GC_DrawCaptureFill(card, "", rightKey, start, span * bar[1], !dual, animate);
	}

	//------------------------------------------------------------------------------------------------
	protected void GC_DrawCaptureFill(Widget card, string prefix, string key, float origin, float width, bool solo, bool animate)
	{
		Widget fill = card.FindAnyWidget(prefix + "Fill");
		Widget head = card.FindAnyWidget(prefix + "Head");
		AnimateWidget.StopAllAnimations(fill);
		AnimateWidget.StopAllAnimations(head);
		// Finish the last step back to neutral before hiding the outgoing tick.
		bool moving = animate && FrameSlot.GetSizeX(fill) != width;
		bool visible = solo || width > 0 || moving;
		fill.SetVisible(visible);
		head.SetVisible(visible);
		if (!visible)
		{
			FrameSlot.SetSizeX(fill, 0);
			FrameSlot.SetPosX(head, origin);
			return;
		}
		Faction faction;
		if (!key.IsEmpty())
			faction = GetGame().GetFactionManager().GetFactionByKey(key);
		if (faction)
			fill.SetColor(faction.GetFactionColor());
		else
			fill.SetColor(Color.White);

		// Keep an even pixel width around the tick's centered anchor.
		WorkspaceWidget workspace = GetGame().GetWorkspace();
		FrameSlot.SetSizeX(head, workspace.DPIUnscale(2 * Math.Max(1, Math.Round(workspace.DPIScale(2)))));
		FrameSlot.SetPosX(fill, origin);
		float edge = origin + width;
		if (prefix == "Left")
			edge = origin - width;

		// Linear, one-second tweens between confirmed samples. Only the fill resizes.
		if (moving)
		{
			float size[2] = {width, FrameSlot.GetSizeY(fill)};
			float position[2] = {edge, FrameSlot.GetPosY(head)};
			if (AnimateWidget.Size(fill, size, 1) && AnimateWidget.AddAnimation(new GC_CaptureTickAnimation(head, 1, position)))
				return;
		}
		FrameSlot.SetSizeX(fill, width);
		GC_CaptureTickAnimation.Place(head, edge);
	}

	//------------------------------------------------------------------------------------------------
	protected void GC_RemoveCaptureCard(Widget card)
	{
		if (!card)
			return;
		AnimateWidget.StopAllAnimations(card.FindAnyWidget("LeftFill"));
		AnimateWidget.StopAllAnimations(card.FindAnyWidget("LeftHead"));
		AnimateWidget.StopAllAnimations(card.FindAnyWidget("Fill"));
		AnimateWidget.StopAllAnimations(card.FindAnyWidget("Head"));
		card.RemoveFromHierarchy();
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
			GC_RemoveCaptureCard(card);
		m_aGC_CaptureCards.Clear();
	}
}
