//! Native modal controls; the owning controller serializes separately authorized insertions.
class GC_GearQuantityDialog : SCR_EditboxDialogUi
{
	protected ResourceName m_sPrefab;
	protected string m_sItemName;
	protected int m_iRevision;
	protected bool m_bCrate;
	protected bool m_bAllPlayers;
	protected int m_iView;
	protected bool m_bSynchronizing;
	protected SCR_SliderComponent m_Slider;
#ifdef WORKBENCH
	GC_RoleGearEditor m_Editor;
	bool m_bLimitChanged;
#endif

	//------------------------------------------------------------------------------------------------
	void Configure(GC_ItemCatalogueEntry entry)
	{
		m_sPrefab = entry.m_sPrefab;
		m_sItemName = entry.m_sName;
		m_iRevision = GC_GearSession.GetRevision();
		m_bCrate = GC_GearSession.s_bCrate;
		m_bAllPlayers = GC_GearSession.s_bAllPlayers;
		m_iView = GC_LobbyPlayerController.Cast(GetGame().GetPlayerController()).GC_GetGearView();
	}

	//------------------------------------------------------------------------------------------------
	override protected void OnMenuOpen(SCR_ConfigurableDialogUiPreset preset)
	{
		super.OnMenuOpen(preset);
		SetTitle(string.Format(WidgetManager.Translate("#GC-Gear_AddItem"), m_sItemName));
		string destination = WidgetManager.Translate("#GC-Gear_Inventory");
		if (m_bAllPlayers)
			destination = WidgetManager.Translate("#GC-Gear_AllEach");
		if (m_bCrate)
			destination = WidgetManager.Translate("#GC-Gear_Crate");
		if (m_iView > 0)
			destination = GetGame().GetPlayerManager().GetPlayerName(GC_LobbyPlayerController.Cast(GetGame().GetPlayerController()).GC_GetGearTarget());
		SetMessage(string.Format(WidgetManager.Translate("#GC-Gear_Destination"), destination));
		SetWarningMessage(string.Empty);
		m_Editbox.SetValue("1");
		m_Slider = SCR_SliderComponent.Cast(m_wRoot.FindAnyWidget("AmountSlider").FindHandler(SCR_SliderComponent));
		m_Slider.SetSliderSettings(1, 100, 1);
		m_Slider.SetValue(1);
#ifdef WORKBENCH
		if (m_Editor)
		{
			int limit = Math.Max(1, m_Editor.m_mItems.Get(m_sPrefab));
			SetTitle(m_sItemName);
			SetMessage(WidgetManager.Translate("#GC-RoleGear_PerPlayer"));
			FindButton("confirm").SetLabel(WidgetManager.Translate("#GC-RoleGear_SetLimit"));
			TextWidget.Cast(m_wRoot.FindAnyWidget("AmountRange")).SetText(WidgetManager.Translate("#GC-RoleGear_Range"));
			m_Slider.SetSliderSettings(0, 100, 1);
			m_Slider.SetValue(limit);
			m_Editbox.SetValue(limit.ToString());
		}
#endif
		m_Slider.m_OnChanged.Insert(OnSliderChanged);
		m_OnTextChange.Insert(OnAmountChanged);
		m_OnCloseStart.Insert(OnClosing);
	}

	//------------------------------------------------------------------------------------------------
	//! Parse without truncating decimals, accepting junk suffixes or overflowing a signed int.
	static bool ParseAmount(string text, out int amount)
	{
		amount = 0;
		if (text.IsEmpty())
			return false;
		for (int i; i < text.Length(); i++)
		{
			int digit = "0123456789".IndexOf(text.Substring(i, 1));
			if (digit < 0 || amount > 214748364 || (amount == 214748364 && digit > 7))
				return false;
			amount = amount * 10 + digit;
		}
		return amount > 0;
	}

	//------------------------------------------------------------------------------------------------
	protected void OnAmountChanged(string text)
	{
		if (m_bSynchronizing)
			return;
		int amount;
		bool valid = ParseAmount(text, amount);
#ifdef WORKBENCH
		if (m_Editor)
			valid = (valid && amount <= 100) || text == "0";
#endif
		FindButton("confirm").SetEnabled(valid);
		if (!valid)
		{
#ifdef WORKBENCH
			if (m_Editor)
			{
				SetWarningMessage("#GC-RoleGear_Range");
				return;
			}
#endif
			SetWarningMessage("#GC-Gear_InvalidAmount");
			return;
		}
		SetWarningMessage(string.Empty);
		m_bSynchronizing = true;
		m_Slider.SetValue(Math.Min(amount, 100));
		m_bSynchronizing = false;
	}

	//------------------------------------------------------------------------------------------------
	protected void OnSliderChanged(SCR_SliderComponent slider, float value)
	{
		if (m_bSynchronizing)
			return;
		int amount = Math.Round(value);
		m_bSynchronizing = true;
		m_Editbox.SetValue(amount.ToString());
		m_bSynchronizing = false;
		FindButton("confirm").SetEnabled(true);
		SetWarningMessage(string.Empty);
	}

	//------------------------------------------------------------------------------------------------
	override protected void OnConfirm()
	{
		if (m_bIsClosing)
			return;
		GC_LobbyPlayerController controller = GC_LobbyPlayerController.Cast(GetGame().GetPlayerController());
		int amount;
#ifdef WORKBENCH
		if (m_Editor)
		{
			string value = m_Editbox.GetValue();
			if ((ParseAmount(value, amount) || value == "0") && m_Editor.SetLimit(m_sPrefab, amount))
			{
				m_bLimitChanged = true;
				Close();
			}
			return;
		}
#endif
		if (!controller || !ParseAmount(m_Editbox.GetValue(), amount))
			return;
		if (!GC_GearSession.IsAdmin(controller.GetControlledEntity()) || m_iRevision != GC_GearSession.GetRevision()
			|| m_bAllPlayers != GC_GearSession.s_bAllPlayers || m_bCrate != GC_GearSession.s_bCrate || m_iView != controller.GC_GetGearView())
		{
			Close();
			return;
		}
		if (!controller.GC_RequestGearAmount(m_sPrefab, amount))
		{
			SetWarningMessage("#GC-Gear_Busy");
			return;
		}
		Close();
	}

	//------------------------------------------------------------------------------------------------
	override void OnMenuUpdate(float tDelta)
	{
#ifdef WORKBENCH
		if (m_Editor && GC_RoleGearEditor.Available())
			return;
#endif
		PlayerController controller = GetGame().GetPlayerController();
		if (!m_bIsClosing && (!controller || !GC_GearSession.IsAdmin(controller.GetControlledEntity()) || m_iRevision != GC_GearSession.GetRevision()))
			Close();
	}

	//------------------------------------------------------------------------------------------------
	protected void OnClosing()
	{
		if (m_Slider)
			m_Slider.m_OnChanged.Remove(OnSliderChanged);
		m_OnTextChange.Remove(OnAmountChanged);
		m_OnCloseStart.Remove(OnClosing);
	}
}
