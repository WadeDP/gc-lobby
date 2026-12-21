//! Called only after the owning server handler authorizes an item and recipient.
class GC_GearPlacement
{
	//------------------------------------------------------------------------------------------------
	static string Prepare(SCR_InventoryStorageManagerComponent manager, GC_ItemCatalogueEntry entry, RplId storageId,
		bool automatic, bool depositOnly, bool toCrate, inout BaseInventoryStorageComponent target, inout int slot, inout IEntity item, out bool replace,
		GC_RoleGearLocker locker = null)
	{
		IEntity owner = manager.GetOwner();
		ResourceName prefab = entry.m_sPrefab;
		// A shortcut can suggest a weapon slot. Recheck it on authority before placing the item.
		bool preferred = automatic && !toCrate && slot >= 0;
		if (!toCrate && (!automatic || preferred))
		{
			target = BaseInventoryStorageComponent.Cast(Replication.FindItem(storageId));
			array<BaseInventoryStorageComponent> ownedStorages = {};
			manager.GetStorages(ownedStorages);
			if (!target || !ownedStorages.Contains(target))
			{
				if (!preferred)
					return "That slot is no longer available.";
				target = null;
			}
		}
		// A real authority-owned item supplies native compatibility checks, including replacements.
		bool stored = item != null;
		if (!stored)
		{
			EntitySpawnParams spawn = new EntitySpawnParams();
			spawn.TransformMode = ETransformMode.WORLD;
			spawn.Transform[3] = owner.GetOrigin();
			item = GetGame().SpawnEntityPrefab(Resource.Load(prefab), GetGame().GetWorld(), spawn);
			if (!item)
				return "Item could not be created.";
		}
		if (locker)
			locker.Authorize(item);
		bool valid = true;
		RplComponent replication = RplComponent.Cast(item.FindComponent(RplComponent));
		if (replication && !replication.Id().IsValid())
		{
			if (!stored)
				SCR_EntityHelper.DeleteEntityAndChildren(item);
			return "Item is not available in this session.";
		}
		if (preferred)
		{
			if (target && slot < target.GetSlotsCount() && !target.GetSlot(slot).GetAttachedEntity()
				&& manager.CanInsertResourceInStorage(prefab, target, slot))
				automatic = false;
			else
				depositOnly = true;
		}
		if (automatic && depositOnly)
		{
			target = manager.FindStorageForItem(item, EStoragePurpose.PURPOSE_DEPOSIT);
			slot = -1;
			valid = target != null;
		}
		else if (automatic)
			valid = GC_CatalogueTransfer.FindSlot(entry, manager, item, target, slot, locker == null);
		// Resolve pockets only within the validated destination, never another garment.
		if (valid && target && slot == -1 && !toCrate)
			target = manager.FindActualStorageForItemResource(prefab, target);
		valid = valid && target && slot >= -1 && slot < target.GetSlotsCount();
		replace = valid && slot >= 0 && target.GetSlot(slot).GetAttachedEntity();
		if (replace && locker)
		{
			if (!stored)
				SCR_EntityHelper.DeleteEntityAndChildren(item);
			return "#GC-RoleGear_Occupied";
		}
		SCR_CharacterInventoryStorageComponent clothing = SCR_CharacterInventoryStorageComponent.Cast(target);
		if (replace && clothing && clothing.GC_IsClothingLocked(target.GetSlot(slot).GetAttachedEntity()))
		{
			SCR_EntityHelper.DeleteEntityAndChildren(item);
			return "Allow clothing changes in Forced Clothing first.";
		}
		if (valid && replace)
			valid = manager.CanReplaceItem(item, target, slot);
		else if (valid && stored)
			valid = manager.CanMoveItemToStorage(item, target, slot);
		else if (valid)
			valid = manager.CanInsertItemInStorage(item, target, slot);
		if (!valid)
		{
			if (!stored)
				SCR_EntityHelper.DeleteEntityAndChildren(item);
			return "Item does not fit.";
		}
		return string.Empty;
	}
}
