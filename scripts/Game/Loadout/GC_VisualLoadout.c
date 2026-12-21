//! Local access to the arsenal's storage filter. No global loadout overrides.
class GC_VisualLoadout : SCR_PlayerArsenalLoadout
{
	static bool Capture(IEntity entity, out string loadout, out string failure)
	{
		loadout = string.Empty;
		failure = "invalid-entity";
		if (!entity || entity.IsDeleted())
			return false;

		if (!ARSENALLOADOUT_COMPONENTS_TO_CHECK)
			SCR_ArsenalManagerComponent.GetArsenalLoadoutComponentsToCheck(ARSENALLOADOUT_COMPONENTS_TO_CHECK);
		failure = "storage-unavailable";
		if (!ARSENALLOADOUT_COMPONENTS_TO_CHECK || !SlotsReady(entity, failure))
			return false;

		failure = "serialization";
		JsonSaveContext context = new JsonSaveContext();
		if (!SCR_PlayerArsenalLoadout.ReadLoadoutString(entity, context))
			return false;

		string encoded = context.SaveToString();
		if (!context.IsValid() || encoded.IsEmpty())
			return false;

		loadout = encoded;
		failure = string.Empty;
		return true;
	}

	//------------------------------------------------------------------------------------------------
	//! The arsenal writer dereferences every owned item's parent slot, including
	//! nested attachments. A transfer can expose an owned item without a slot.
	protected static bool SlotsReady(IEntity owner, inout string failure)
	{
		set<BaseInventoryStorageComponent> storages = new set<BaseInventoryStorageComponent>();
		FindStorageComponents(owner, storages);
		array<InventoryItemComponent> items = {};
		foreach (BaseInventoryStorageComponent storage : storages)
		{
			if (!storage || !ShouldSaveStorage(storage))
				continue;

			items.Clear();
			storage.GetOwnedItems(items, false);
			foreach (InventoryItemComponent item : items)
			{
				if (!item || !item.GetOwner() || item.GetOwner().IsDeleted())
					return false;

				if (!item.GetParentSlot())
				{
					failure = "missing-parent-slot item=" + SCR_ResourceNameUtils.GetPrefabName(item.GetOwner());
					return false;
				}

				if (!SlotsReady(item.GetOwner(), failure))
					return false;
			}
		}

		return true;
	}
}
