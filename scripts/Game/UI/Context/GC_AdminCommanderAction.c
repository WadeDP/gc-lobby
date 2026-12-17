class GC_AdminCommanderAction : GC_ContextMenuAction
{
	protected FactionKey m_sKey;
	protected string m_sName;
	protected GC_Slot m_Slot;
	protected UUID m_Claim;

	//------------------------------------------------------------------------------------------------
	static void CollectChoices(out array<ref GC_ContextMenuAction> actions)
	{
		GC_LobbyManager manager = GC_LobbyManager.GetManager();
		foreach (Faction faction : manager.GetRegisteredFactions())
		{
			GC_AdminCommanderAction choice = new GC_AdminCommanderAction();
			choice.m_sKey = faction.GetFactionKey();
			choice.m_sName = GC_FactionWidgetComponent.GetLobbyFactionName(faction);
			choice.m_Slot = manager.GetFactionCommanderSlot(choice.m_sKey);
			if (choice.m_Slot)
				choice.m_Claim = choice.m_Slot.GetUUID();
			actions.Insert(choice);
		}
	}

	//------------------------------------------------------------------------------------------------
	bool OpensPicker(GC_ContextMenuContext context)
	{
		return m_sKey.IsEmpty() && context.GetTargetType() == GC_EContextTargetType.PLAYER;
	}

	//------------------------------------------------------------------------------------------------
	override string GetGroupLabel(GC_ContextMenuContext context)
	{
		if (m_sKey.IsEmpty())
			return "ADMIN";
		return string.Empty;
	}

	//------------------------------------------------------------------------------------------------
	override string GetLabel(GC_ContextMenuContext context)
	{
		if (m_sKey.IsEmpty())
			return "Make CO";
		return m_sName;
	}

	//------------------------------------------------------------------------------------------------
	override bool IsVisible(GC_ContextMenuContext context)
	{
		GC_LobbyManager manager = GC_LobbyManager.GetManager();
		return context && manager && manager.GetLobbyPhase() != SCR_EGameModeState.POSTGAME
			&& SCR_Global.IsAdmin(context.GetRequesterPlayerId())
			&& (context.GetTargetType() == GC_EContextTargetType.PLAYER || context.GetTargetType() == GC_EContextTargetType.SLOT);
	}

	//------------------------------------------------------------------------------------------------
	override bool CanExecute(GC_ContextMenuContext context)
	{
		if (!IsVisible(context))
			return false;

		GC_LobbyManager manager = GC_LobbyManager.GetManager();
		if (context.GetTargetType() == GC_EContextTargetType.SLOT)
		{
			GC_Slot slot = context.GetSlot();
			return slot && manager.GetSlot(slot.GetID()) == slot && GC_SlotButtonComponent.DisplayState(slot) != GC_SlotState.KIA
				&& slot.GetGroup() && slot.GetGroup().GetFaction();
		}

		if (context.GetPlayerIdentity().IsEmpty() || manager.GetPlayerVoiceIdentity(context.GetPlayerId()) != context.GetPlayerIdentity())
			return false;
		return OpensPicker(context) || (m_Slot && GC_SlotButtonComponent.DisplayState(m_Slot) != GC_SlotState.KIA && m_Slot.GetUUID() == m_Claim
			&& manager.GetFactionCommanderSlot(m_sKey) == m_Slot);
	}

	//------------------------------------------------------------------------------------------------
	override void Execute(GC_ContextMenuContext context)
	{
		GC_LobbyPlayerController controller = GC_LobbyPlayerController.Cast(GetGame().GetPlayerController());
		if (!controller || !CanExecute(context) || controller.GetPlayerId() != context.GetRequesterPlayerId() || OpensPicker(context))
			return;

		if (context.GetTargetType() == GC_EContextTargetType.SLOT)
		{
			GC_Slot slot = context.GetSlot();
			controller.RequestAdminCommander(slot.GetGroup().GetFaction().GetFactionKey(), slot.GetID(), string.Empty, 0, string.Empty);
			return;
		}
		controller.RequestAdminCommander(m_sKey, m_Slot.GetID(), m_Claim, context.GetPlayerId(), context.GetPlayerIdentity());
	}
}
