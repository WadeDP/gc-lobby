//! The player HUD listens for slot inputs independently of character control flags.
class GC_LobbyWeaponSwitchingUI : SCR_WeaponSwitchingBaseUI
{
	protected bool IsSpectatorBody()
	{
		IEntity body = SCR_PlayerController.GetLocalControlledEntity();
		return body && body.FindComponent(GC_LobbySpectatorBodyComponent) && GC_LobbyManager.GetManager();
	}

	//------------------------------------------------------------------------------------------------
	override void OpenQuickSlots()
	{
		if (!IsSpectatorBody())
			super.OpenQuickSlots();
	}

	//------------------------------------------------------------------------------------------------
	override protected void Action_SwitchSlot(float value = 0.0, EActionTrigger reason = 0)
	{
		if (!IsSpectatorBody())
			super.Action_SwitchSlot(value, reason);
	}

	//------------------------------------------------------------------------------------------------
	override protected void Action_QuickSlotsBar(float value = 0.0, EActionTrigger reason = 0)
	{
		if (!IsSpectatorBody())
			super.Action_QuickSlotsBar(value, reason);
	}

	//------------------------------------------------------------------------------------------------
	override protected void Action_QuickSlotsRadial(float value = 0.0, EActionTrigger reason = 0)
	{
		if (!IsSpectatorBody())
			super.Action_QuickSlotsRadial(value, reason);
	}

	//------------------------------------------------------------------------------------------------
	//! Discard the old character's selection before closing. Native close commits the selected item.
	void CancelForSpectator()
	{
		GetGame().GetCallqueue().Remove(ShowCommand);
		GetGame().GetCallqueue().Remove(ShowQuickSlots);
		if (s_wQuickSlotStorage)
		{
			if (s_QuickSlotStorage)
				s_wQuickSlotStorage.RemoveHandler(s_QuickSlotStorage);
			s_wQuickSlotStorage.RemoveFromHierarchy();
			s_wQuickSlotStorage = null;
		}
		s_QuickSlotStorage = null;
		s_bRadial = false;
		if (s_bOpened)
			super.CloseQuickSlots();
		Show(false, 0);
	}
}
