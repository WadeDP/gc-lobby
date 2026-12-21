//! Live creation dispatch and local Workbench transfers. Preview entities never enter inventories.
class GC_CatalogueTransfer
{
	//------------------------------------------------------------------------------------------------
	//! Release an owned entity through the native removal path, preserving its contents on the ground.
	static bool Drop(IEntity item, IEntity owner, SCR_InventoryMenuUI menu)
	{
		if (!item || !GC_GearSession.IsWorkbench(owner))
			return false;
		SCR_InventoryStorageManagerComponent manager = SCR_InventoryStorageManagerComponent.Cast(owner.FindComponent(SCR_InventoryStorageManagerComponent));
		if (!manager || manager.IsInventoryLocked() || !manager.Contains(item))
			return false;
		InventoryItemComponent inventory = InventoryItemComponent.Cast(item.FindComponent(InventoryItemComponent));
		if (!inventory || !inventory.GetParentSlot())
			return false;
		BaseInventoryStorageComponent source = inventory.GetParentSlot().GetStorage();
		if (!manager.CanRemoveItemFromStorage(item, source))
			return false;
		GC_CatalogueTransferCallback callback = new GC_CatalogueTransferCallback();
		callback.m_Owner = owner;
		callback.m_Manager = manager;
		callback.m_pItem = item;
		callback.m_pMenu = menu;
		callback.m_bExistingItem = true;
		callback.m_bDeleting = true;
		bool accepted = manager.TryRemoveItemFromInventory(item, source, callback);
		if (!accepted)
			callback.InternalFailed();
		return accepted;
	}

	//------------------------------------------------------------------------------------------------
	//! Search only the inspected weapon and its mounted accessories. Never displace an item on a shortcut.
	protected static InventoryStorageSlot FindOpenWeaponSlot(SCR_InventoryStorageManagerComponent manager, IEntity weapon,
		ResourceName prefab, IEntity moving = null, InventoryStorageSlot preferred = null)
	{
		if (!weapon || !manager.Contains(weapon))
			return null;

		array<BaseInventoryStorageComponent> storages = {};
		manager.GetStorages(storages);
		InventoryStorageSlot available;
		foreach (BaseInventoryStorageComponent storage : storages)
		{
			IEntity parent = storage.GetOwner();
			while (parent && parent != weapon)
			{
				InventoryItemComponent inventory = InventoryItemComponent.Cast(parent.FindComponent(InventoryItemComponent));
				if (!inventory || !inventory.GetParentSlot())
					break;
				parent = inventory.GetParentSlot().GetStorage().GetOwner();
			}
			if (parent != weapon)
				continue;
			for (int i; i < storage.GetSlotsCount(); i++)
			{
				InventoryStorageSlot slot = storage.GetSlot(i);
				if (!slot || slot.GetAttachedEntity() || (available && slot != preferred))
					continue;
				if (moving)
				{
					if (!manager.CanMoveItemToStorage(moving, storage, i))
						continue;
				}
				else if (!manager.CanInsertResourceInStorage(prefab, storage, i))
					continue;
				if (!preferred || slot == preferred)
					return slot;
				available = slot;
			}
		}
		return available;
	}

	//------------------------------------------------------------------------------------------------
	static bool MoveAvailable(IEntity item, IEntity owner, SCR_InventoryMenuUI menu, IEntity weapon)
	{
		if (!item || !GC_GearSession.IsActive(owner))
			return false;
		SCR_InventoryStorageManagerComponent manager = menu.GetInventoryStorageManager();
		if (!manager || manager.IsInventoryLocked() || !manager.Contains(item))
			return false;
		InventoryStorageSlot slot = FindOpenWeaponSlot(manager, weapon, string.Empty, item);
		BaseInventoryStorageComponent target;
		int id = -1;
		if (slot)
		{
			target = slot.GetStorage();
			id = slot.GetID();
		}
		else
			target = manager.FindStorageForItem(item, EStoragePurpose.PURPOSE_DEPOSIT);
		if (!target)
			return false;
		if (GC_GearSession.IsWorkbench(owner))
			return MoveTo(item, owner, menu, target, id);
		GC_LobbyPlayerController controller = GC_LobbyPlayerController.Cast(GetGame().GetPlayerController());
		if (!controller)
			return false;
		if (GC_RoleGearView.Active(owner))
			return controller.GC_MoveRoleGear(item, target, id, true);
		return controller.GC_EditPlayerGear(item, target, id);
	}

	//------------------------------------------------------------------------------------------------
	static bool MoveTo(IEntity item, IEntity owner, SCR_InventoryMenuUI menu, BaseInventoryStorageComponent target, int slotID = -1)
	{
		if (!item || !target || !GC_GearSession.IsWorkbench(owner))
			return false;
		SCR_InventoryStorageManagerComponent manager = SCR_InventoryStorageManagerComponent.Cast(owner.FindComponent(SCR_InventoryStorageManagerComponent));
		if (!manager || manager.IsInventoryLocked() || !manager.Contains(item))
			return false;
		array<BaseInventoryStorageComponent> storages = {};
		manager.GetStorages(storages);
		if (!storages.Contains(target) || slotID < -1 || slotID >= target.GetSlotsCount())
			return false;
		IEntity other;
		if (slotID >= 0)
			other = target.GetSlot(slotID).GetAttachedEntity();
		if (other == item)
			return true;
		if (other)
		{
			if (!manager.Contains(other) || !manager.CanSwapItemStorages(item, other))
				return false;
		}
		else if (!manager.CanMoveItemToStorage(item, target, slotID))
			return false;
		GC_CatalogueTransferCallback callback = new GC_CatalogueTransferCallback();
		callback.m_Owner = owner;
		callback.m_Manager = manager;
		callback.m_pItem = item;
		callback.m_pMenu = menu;
		callback.m_bExistingItem = true;
		manager.SetInventoryLocked(true);
		bool accepted;
		if (other)
			accepted = manager.TrySwapItemStorages(item, other, callback);
		else
			accepted = manager.TryMoveItemToStorage(item, target, slotID, callback);
		if (!accepted)
			callback.InternalFailed();
		return accepted;
	}

	//------------------------------------------------------------------------------------------------
	//! Resolve a free mount or a pocket before dispatching exactly one transfer.
	static bool InsertWeapon(GC_ItemCatalogueEntry entry, IEntity owner, SCR_InventoryMenuUI menu, IEntity weapon, InventoryStorageSlot preferred)
	{
		if (!entry || !GC_GearSession.IsActive(owner))
			return false;
		SCR_InventoryStorageManagerComponent manager = menu.GetInventoryStorageManager();
		if (!manager || manager.IsInventoryLocked())
			return false;
		InventoryStorageSlot slot = FindOpenWeaponSlot(manager, weapon, entry.m_sPrefab, null, preferred);
		// Automatic with a slot is a preference. A drag sends an exact target instead.
		if (slot)
			return Insert(entry, owner, menu, slot.GetStorage(), slot.GetID(), true);

		BaseInventoryStorageComponent pocket = manager.FindStorageForResource(entry.m_sPrefab, EStoragePurpose.PURPOSE_DEPOSIT);
		return pocket && Insert(entry, owner, menu, pocket, -1, false);
	}

	//------------------------------------------------------------------------------------------------
	static bool Delete(IEntity item, IEntity owner, SCR_InventoryMenuUI menu)
	{
		if (!item || item == owner || !GC_GearSession.IsWorkbench(owner))
			return false;
		SCR_InventoryStorageManagerComponent manager = SCR_InventoryStorageManagerComponent.Cast(owner.FindComponent(SCR_InventoryStorageManagerComponent));
		if (!manager || manager.IsInventoryLocked() || !manager.Contains(item))
			return false;
		InventoryItemComponent inventory = InventoryItemComponent.Cast(item.FindComponent(InventoryItemComponent));
		if (!inventory || !inventory.GetParentSlot())
			return false;
		array<BaseInventoryStorageComponent> ownedStorages = {};
		manager.GetStorages(ownedStorages);
		if (!ownedStorages.Contains(inventory.GetParentSlot().GetStorage()))
			return false;
		GC_CatalogueTransferCallback callback = new GC_CatalogueTransferCallback();
		callback.m_Owner = owner;
		callback.m_Manager = manager;
		callback.m_pItem = item;
		callback.m_pMenu = menu;
		callback.m_bDeleting = true;
		manager.SetInventoryLocked(true);
		bool accepted = manager.TryDeleteItem(item, callback);
		if (!accepted)
			callback.InternalFailed();
		return accepted;
	}

	//------------------------------------------------------------------------------------------------
	static bool FindSlot(GC_ItemCatalogueEntry entry, SCR_InventoryStorageManagerComponent manager, IEntity preview, out BaseInventoryStorageComponent target, out int slotID, bool allowReplace = true)
	{
		array<EStoragePurpose> purposes = {EStoragePurpose.PURPOSE_LOADOUT_PROXY, EStoragePurpose.PURPOSE_WEAPON_PROXY, EStoragePurpose.PURPOSE_GADGET_PROXY, EStoragePurpose.PURPOSE_EQUIPMENT_ATTACHMENT};
		foreach (EStoragePurpose purpose : purposes)
		{
			array<BaseInventoryStorageComponent> storages = {};
			manager.GetStorages(storages, purpose);
			// Prefer an empty compatible equipment slot before replacing equipped gear.
			for (int replace = 0; replace < 2; replace++)
			{
				if (replace == 1 && !allowReplace)
					break;
				foreach (BaseInventoryStorageComponent storage : storages)
				{
					for (int i; i < storage.GetSlotsCount(); i++)
					{
						bool occupied = storage.GetSlot(i).GetAttachedEntity() != null;
						if (occupied != (replace == 1))
							continue;
						if ((!occupied && manager.CanInsertResourceInStorage(entry.m_sPrefab, storage, i)) || (occupied && manager.CanReplaceItem(preview, storage, i)))
						{
							target = storage;
							slotID = i;
							return true;
						}
					}
				}
			}
		}
		target = manager.FindStorageForResource(entry.m_sPrefab, EStoragePurpose.PURPOSE_DEPOSIT);
		slotID = -1;
		return target != null;
	}

	//------------------------------------------------------------------------------------------------
	static bool Insert(GC_ItemCatalogueEntry entry, IEntity owner, SCR_InventoryMenuUI menu, BaseInventoryStorageComponent target = null, int slotID = -1, bool automatic = true)
	{
		if (entry && entry.m_bPortable && GC_RoleGearView.Active(owner))
		{
			GC_LobbyPlayerController player = GC_LobbyPlayerController.Cast(GetGame().GetPlayerController());
			return player && player.GC_RequestRoleGearItem(entry.m_sPrefab, target, slotID, automatic);
		}
		if (entry && entry.m_bPortable && GC_GearSession.IsAdmin(owner))
		{
			GC_LobbyPlayerController controller = GC_LobbyPlayerController.Cast(GetGame().GetPlayerController());
			if (!controller)
				return false;
			return controller.GC_RequestGearItem(entry.m_sPrefab, target, slotID, automatic);
		}
		if (!entry || !entry.m_bPortable || !GC_GearSession.IsWorkbench(owner))
			return false;
		SCR_InventoryStorageManagerComponent manager = SCR_InventoryStorageManagerComponent.Cast(owner.FindComponent(SCR_InventoryStorageManagerComponent));
		if (!manager || manager.IsInventoryLocked())
			return false;
		ChimeraWorld world = GetGame().GetWorld();
		IEntity preview = world.GetItemPreviewManager().ResolvePreviewEntityForPrefab(entry.m_sPrefab);
		if (!preview)
			return false;
		if (automatic && !target && !FindSlot(entry, manager, preview, target, slotID))
			return false;
		array<BaseInventoryStorageComponent> ownedStorages = {};
		manager.GetStorages(ownedStorages);
		if (!target || !ownedStorages.Contains(target) || slotID < -1 || slotID >= target.GetSlotsCount())
			return false;
		// A clothing node can own several pockets; use the same lookup as the native arsenal.
		if (slotID == -1)
		{
			target = manager.FindActualStorageForItemResource(entry.m_sPrefab, target);
			if (!target)
				return false;
		}
		bool replace = slotID >= 0 && target.GetSlot(slotID).GetAttachedEntity() != null;
		if (replace)
		{
			if (!manager.CanReplaceItem(preview, target, slotID))
				return false;
		}
		else if (!manager.CanInsertResourceInStorage(entry.m_sPrefab, target, slotID))
			return false;

		// Spawn only after the destination is validated; the callback removes a failed insertion.
		EntitySpawnParams spawn = new EntitySpawnParams();
		spawn.Transform[3] = owner.GetOrigin();
		IEntity item = GetGame().SpawnEntityPrefab(Resource.Load(entry.m_sPrefab), world, spawn);
		if (!item)
			return false;
		// New GUIDs can lack a replication identity in an already running Workbench
		// session. Reject before locking: native insertion never completes for them.
		RplComponent replication = RplComponent.Cast(item.FindComponent(RplComponent));
		if (replication && !replication.Id().IsValid())
		{
			SCR_EntityHelper.DeleteEntityAndChildren(item);
			return false;
		}
		GC_CatalogueTransferCallback callback = new GC_CatalogueTransferCallback();
		callback.m_Owner = owner;
		callback.m_Manager = manager;
		callback.m_pItem = item;
		callback.m_pMenu = menu;
		manager.SetInventoryLocked(true);
		bool accepted;
		if (replace)
			accepted = manager.TryReplaceItem(item, target, slotID, callback);
		else
			accepted = manager.TryInsertItemInStorage(item, target, slotID, callback);
		if (!accepted)
			callback.InternalFailed();
		return accepted;
	}
}

class GC_CatalogueTransferCallback : SCR_InvCallBack
{
	IEntity m_Owner;
	SCR_InventoryStorageManagerComponent m_Manager;
	bool m_bDeleting;
	bool m_bExistingItem;
	protected bool m_bFinished;

	//------------------------------------------------------------------------------------------------
	override protected void OnFailed()
	{
		if (m_bFinished)
			return;
		m_bFinished = true;
		if (m_Manager)
			m_Manager.SetInventoryLocked(false);
		if (!m_bDeleting && !m_bExistingItem && m_pItem)
		{
			InventoryItemComponent item = InventoryItemComponent.Cast(m_pItem.FindComponent(InventoryItemComponent));
			if (!item || !item.GetParentSlot())
				SCR_EntityHelper.DeleteEntityAndChildren(m_pItem);
		}
		if (GC_GearSession.IsWorkbench(m_Owner) && m_pMenu)
			m_pMenu.GC_CatalogueTransferResult(false, m_bDeleting);
	}

	//------------------------------------------------------------------------------------------------
	override protected void OnComplete()
	{
		if (m_bFinished)
			return;
		m_bFinished = true;
		if (m_Manager)
			m_Manager.SetInventoryLocked(false);
		if (!GC_GearSession.IsWorkbench(m_Owner) || !m_pMenu)
			return;
		m_pMenu.GC_PrepareCatalogueRefresh();
		super.OnComplete();
		m_pMenu.GC_CatalogueTransferResult(true, m_bDeleting);
	}
}
