class GC_HeaderButtonComponent : SCR_ButtonTextComponent
{
    [Attribute("0", UIWidgets.EditBox, "State index owned by this header button")]
    protected int m_iHeaderState;

    protected bool m_bHeaderSelected;
	protected bool m_bCurrentPhase;
    protected bool m_bHeaderHovered;
    protected bool m_bHeaderLocked;
    protected bool m_bHeaderPermissionLocked;

    int GetHeaderState()
    {
        return m_iHeaderState;
    }

    override void HandlerAttached(Widget w)
    {
        super.HandlerAttached(w);

        if (SCR_Global.IsEditMode())
            return;

        // The base widget component plays these automatically from its serialized attributes.
        // Clear them so sound playback remains under the header permission check below.
        SetHoverSound(string.Empty);
        SetClickedSound(string.Empty);

        // Workbench can attach the layout before a local player controller exists.
        // GC_HeaderComponent applies the real permission state once the controller is ready.
        SetHeaderEnabled(false);

        // The header owns selection. Do not let the base button toggle itself.
        SetToggleable(false);
        UpdateHeaderVisuals();
    }

    void SetHeaderLocked(bool locked)
    {
        m_bHeaderLocked = locked;
        if (locked)
            m_bHeaderHovered = false;

        UpdateHeaderVisuals();
    }

    protected bool IsHeaderInteractionLocked()
    {
        return m_bHeaderLocked || m_bHeaderPermissionLocked;
    }

    override bool OnClick(Widget w, int x, int y, int button)
    {
        if (IsHeaderInteractionLocked())
        {
            return true;
        }

        PlaySound(SCR_SoundEvent.CLICK);
        return super.OnClick(w, x, y, button);
    }

    override bool OnMouseEnter(Widget w, int x, int y)
    {
        if (IsHeaderInteractionLocked())
            return true;

        SetHeaderHovered(true);
        PlaySound(SCR_SoundEvent.SOUND_FE_BUTTON_HOVER);
        return super.OnMouseEnter(w, x, y);
    }

    override bool OnMouseLeave(Widget w, Widget enterW, int x, int y)
    {
        SetHeaderHovered(false);

        if (IsHeaderInteractionLocked())
            return true;

        return super.OnMouseLeave(w, enterW, x, y);
    }

    override bool OnFocus(Widget w, int x, int y)
    {
        if (IsHeaderInteractionLocked())
            return true;

        PlaySound(SCR_SoundEvent.SOUND_FE_BUTTON_HOVER);
        return super.OnFocus(w, x, y);
    }

	//------------------------------------------------------------------------------------------------
	void SetHeaderSelection(bool selected, bool currentPhase)
	{
		m_bHeaderSelected = selected;
		m_bCurrentPhase = currentPhase;
		UpdateHeaderVisuals();
	}

    void SetHeaderHovered(bool hovered)
    {
        m_bHeaderHovered = hovered;
        UpdateHeaderVisuals();
    }

    void SetHeaderEnabled(bool enabled)
    {
        if (!m_wRoot)
            return;

        m_bHeaderPermissionLocked = !enabled;
        if (!enabled)
            m_bHeaderHovered = false;

		UpdateHeaderVisuals();
    }

    protected void UpdateHeaderVisuals()
    {
        if (!m_wRoot)
            return;

		Color color = GC_LobbyPalette.Text();
		if (m_bCurrentPhase && m_bHeaderHovered)
			color = GC_LobbyPalette.Blue(255);

        ImageWidget image = ImageWidget.Cast(m_wRoot.FindAnyWidget("Image0"));
        if (image)
            image.SetColor(color);

        TextWidget text = TextWidget.Cast(m_wRoot.FindAnyWidget("Text"));
        if (text)
            text.SetColor(color);

		Widget phaseFill = m_wRoot.FindAnyWidget("LineHighlight");
		if (phaseFill)
		{
			if (m_bCurrentPhase)
			{
				phaseFill.SetColor(GC_LobbyPalette.Selection(255));
				if (m_bHeaderHovered)
					phaseFill.SetOpacity(1);
				else
					phaseFill.SetOpacity(0.45);
			}
			else
			{
				phaseFill.SetColor(color);
				if (m_bHeaderHovered)
					phaseFill.SetOpacity(0.12);
				else
					phaseFill.SetOpacity(0);
			}
		}

		Widget menuUnderline = m_wRoot.FindAnyWidget("LineHighlight2");
		if (menuUnderline)
		{
			menuUnderline.SetColor(color);
			if (m_bHeaderSelected)
				menuUnderline.SetOpacity(1);
			else
				menuUnderline.SetOpacity(0);
		}

        Widget border = m_wRoot.FindAnyWidget("Border");
        if (border)
        {
            if (m_bHeaderSelected)
                border.SetOpacity(1);
            else
                border.SetOpacity(0);
        }
    }
}
