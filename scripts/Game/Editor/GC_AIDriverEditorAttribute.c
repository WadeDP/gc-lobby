[BaseContainerProps(), SCR_BaseEditorAttributeCustomTitle()]
class GC_AIDriverEditorAttribute : SCR_BaseEditorAttribute
{
	//------------------------------------------------------------------------------------------------
	override bool IsSerializable()
	{
		return false;
	}

	//------------------------------------------------------------------------------------------------
	override SCR_BaseEditorAttributeVar ReadVariable(Managed item, SCR_AttributesManagerEditorComponent manager)
	{
		GC_LobbyGameMode mode = GC_LobbyGameMode.GetGameMode();
		SCR_EditableEntityComponent editable = SCR_EditableEntityComponent.Cast(item);
		if (!mode || !editable)
			return null;

		Vehicle vehicle = Vehicle.Cast(editable.GetOwner());
		if (!mode.GC_SupportsAIDriver(vehicle))
			return null;

		return SCR_BaseEditorAttributeVar.CreateBool(mode.GC_IsAIDriverEnabled(vehicle));
	}

	//------------------------------------------------------------------------------------------------
	override void WriteVariable(Managed item, SCR_BaseEditorAttributeVar var, SCR_AttributesManagerEditorComponent manager, int playerID)
	{
		GC_LobbyGameMode mode = GC_LobbyGameMode.GetGameMode();
		if (!mode || !Replication.IsServer())
			return;

		// Only the server's editor owner identifies the requester.
		int requester;
		if (manager && manager.GetManager())
			requester = manager.GetManager().GetPlayerID();

		Vehicle vehicle;
		SCR_EditableEntityComponent editable = SCR_EditableEntityComponent.Cast(item);
		if (editable && var)
			vehicle = Vehicle.Cast(editable.GetOwner());

		mode.GC_SetAIDriverEnabled(requester, vehicle, var && var.GetBool());
	}
}
