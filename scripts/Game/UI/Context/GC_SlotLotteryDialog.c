class GC_SlotLotteryDialog : SCR_ConfigurableDialogUi
{
	protected string m_sFactionKey;
	protected RplId m_GroupId;
	protected int m_iSlotId;
	protected SCR_SliderComponent m_Slider;
	protected GC_LobbyManager m_Manager;

	//------------------------------------------------------------------------------------------------
	static void OpenForTarget(string factionKey, RplId groupId, int slotId)
	{
		if (SCR_ConfigurableDialogUi.GetCurrentDialog())
			return;

		GC_SlotLotteryDialog dialog = new GC_SlotLotteryDialog();
		dialog.m_Manager = GC_LobbyManager.GetManager();
		dialog.m_sFactionKey = factionKey;
		dialog.m_GroupId = groupId;
		dialog.m_iSlotId = slotId;
		SCR_ConfigurableDialogUi.CreateFromPreset("{6C841ADDA1F50001}Configs/UI/GC_SlotLotteryDialog.conf", "lottery", dialog);
	}

	//------------------------------------------------------------------------------------------------
	override protected void OnMenuOpen(SCR_ConfigurableDialogUiPreset preset)
	{
		super.OnMenuOpen(preset);
		m_Slider = SCR_SliderComponent.Cast(m_wRoot.FindAnyWidget("DurationSlider").FindHandler(SCR_SliderComponent));
		m_Slider.SetSliderSettings(GC_SlotLottery.MIN_SECONDS, GC_SlotLottery.MAX_SECONDS, 1, "%1 s");
		m_Slider.SetValue(GC_SlotLottery.DEFAULT_SECONDS);
	}

	//------------------------------------------------------------------------------------------------
	override protected void OnConfirm()
	{
		if (m_bIsClosing)
			return;

		GC_LobbyPlayerController controller = GC_LobbyPlayerController.Cast(GetGame().GetPlayerController());
		if (controller && m_Manager && m_Manager == GC_LobbyManager.GetManager())
			controller.RequestStartSlotLottery(m_sFactionKey, m_GroupId, m_iSlotId, Math.Round(m_Slider.GetValue()));

		Close();
	}
}
