//! No world actions, model or collision. Only the server can move the exact pending item.
class GC_RoleGearStorageComponentClass : SCR_UniversalInventoryStorageComponentClass
{
}

class GC_RoleGearStorageComponent : SCR_UniversalInventoryStorageComponent
{
	IEntity m_Transfer;

	//------------------------------------------------------------------------------------------------
	//! Private return storage. Only the role list can authorize retrieval.
	override bool ShouldHideInVicinity()
	{
		return true;
	}

	//------------------------------------------------------------------------------------------------
	override bool CanStoreItem(IEntity item, int slotID)
	{
		return item && item == m_Transfer && Replication.IsServer();
	}

	//------------------------------------------------------------------------------------------------
	override bool CanRemoveItem(IEntity item)
	{
		return item && item == m_Transfer && Replication.IsServer();
	}
}

//! Retain the real item and its children, including partial ammunition and custom attachments.
class GC_RoleGearLocker
{
	GC_LobbyManager m_Lobby;
	SCR_InventoryStorageManagerComponent m_Manager;
	GC_RoleGearStorageComponent m_Storage;
	ref map<ResourceName, int> m_mBase = new map<ResourceName, int>();
	protected ref array<IEntity> m_aPersonal = {};
	protected IEntity m_Transfer;
	protected IEntity m_Swap;
	protected ref map<typename, int> m_Magazines = new map<typename, int>();

	//------------------------------------------------------------------------------------------------
	void Bind(GC_LobbyManager lobby, SCR_InventoryStorageManagerComponent manager)
	{
		m_Lobby = lobby;
		m_Manager = manager;
		manager.m_GC_RoleLocker = this;
		array<IEntity> items = {};
		manager.GetItems(items);
		foreach (IEntity item : items)
		{
			if (!item || !GC_LobbyPlayerController.GC_GearEntityId(item).IsValid())
				continue;
			ResourceName name = SCR_ResourceNameUtils.GetPrefabName(item);
			GC_ItemCatalogueEntry entry = GC_ItemCatalogue.ReadResource(name);
			if (entry && entry.m_MagazineWell)
				m_Magazines.Set(entry.m_MagazineWell, m_Magazines.Get(entry.m_MagazineWell) + 1);
			if (!entry || !entry.m_bPortable)
				continue;
			m_aPersonal.Insert(item);
			m_mBase.Set(name, m_mBase.Get(name) + 1);
		}
	}

	//------------------------------------------------------------------------------------------------
	bool Active()
	{
		if (!m_Manager || !m_Lobby || GC_LobbyManager.GetManager() != m_Lobby || m_Manager.m_GC_RoleLocker != this)
			return false;
		IEntity body = m_Manager.GetOwner();
		PlayerManager players = GetGame().GetPlayerManager();
		int id = players.GetPlayerIdFromControlledEntity(body);
		if (id <= 0)
			return false;
		GC_LobbyPlayerController pc = GC_LobbyPlayerController.Cast(players.GetPlayerController(id));
		return pc && pc.GetControlledEntity() == body && m_Lobby.GC_RoleGearSeconds(pc) > 0 && SCR_AIDamageHandling.IsAlive(body);
	}

	//------------------------------------------------------------------------------------------------
	bool Open()
	{
		if (m_Storage)
			return true;
		EntitySpawnParams spawn = new EntitySpawnParams();
		spawn.TransformMode = ETransformMode.WORLD;
		spawn.Transform[3] = m_Manager.GetOwner().GetOrigin();
		IEntity entity = GetGame().SpawnEntityPrefab(Resource.Load("{6BF452EB00002E0F}Prefabs/Logic/GC_RoleGearLocker.et"), GetGame().GetWorld(), spawn);
		if (!entity)
			return false;
		m_Storage = GC_RoleGearStorageComponent.Cast(entity.FindComponent(GC_RoleGearStorageComponent));
		if (m_Storage)
			return true;
		SCR_EntityHelper.DeleteEntityAndChildren(entity);
		return false;
	}

	//------------------------------------------------------------------------------------------------
	//! Count the new prefab before insertion, including magazines inside preconfigured weapons.
	//! A return moves the same item to private storage and never frees an issue.
	bool CheckMagazines(IEntity item, int limit, map<typename, int> added)
	{
		if (item.FindComponent(BaseMagazineComponent))
		{
			GC_ItemCatalogueEntry entry = GC_ItemCatalogue.ReadResource(SCR_ResourceNameUtils.GetPrefabName(item));
			if (entry && entry.m_MagazineWell)
			{
				typename well = entry.m_MagazineWell;
				int count = added.Get(well) + 1;
				if (m_Magazines.Get(well) + count > limit)
					return false;
				added.Set(well, count);
			}
		}
		IEntity child = item.GetChildren();
		while (child)
		{
			if (!CheckMagazines(child, limit, added))
				return false;
			child = child.GetSibling();
		}
		return true;
	}

	//------------------------------------------------------------------------------------------------
	void Track(IEntity item, map<typename, int> added = null)
	{
		if (!item || m_aPersonal.Contains(item))
			return;
		m_aPersonal.Insert(item);
		if (added)
		{
			foreach (typename well, int count : added)
				m_Magazines.Set(well, m_Magazines.Get(well) + count);
		}
		ResourceName name = SCR_ResourceNameUtils.GetPrefabName(item);
		if (!m_mBase.Contains(name))
			m_mBase.Set(name, 0);
	}

	//------------------------------------------------------------------------------------------------
	bool Owns(IEntity item)
	{
		return item && m_aPersonal.Contains(item) && m_Manager && m_Manager.Contains(item);
	}

	//------------------------------------------------------------------------------------------------
	int Stored(ResourceName name, out IEntity available)
	{
		if (!m_Storage)
			return 0;
		int count;
		foreach (IEntity item : m_aPersonal)
		{
			if (!item || SCR_ResourceNameUtils.GetPrefabName(item) != name)
				continue;
			InventoryItemComponent inv = InventoryItemComponent.Cast(item.FindComponent(InventoryItemComponent));
			if (!inv || !inv.GetParentSlot() || inv.GetParentSlot().GetStorage() != m_Storage)
				continue;
			available = item;
			count++;
		}
		return count;
	}

	//------------------------------------------------------------------------------------------------
	void Authorize(IEntity item, IEntity other = null)
	{
		m_Transfer = item;
		m_Swap = other;
		if (m_Storage)
			m_Storage.m_Transfer = item;
	}

	//------------------------------------------------------------------------------------------------
	//! Send only used magazine families and returned loose magazines. The client
	//! already indexes the well for every row in its personal catalogue.
	void MagazineStock(int limit, array<string> wells, array<int> remaining, array<ResourceName> parked)
	{
		foreach (typename well, int count : m_Magazines)
		{
			wells.Insert(well.ToString());
			remaining.Insert(Math.Max(0, limit - count));
		}
		if (!m_Storage)
			return;
		foreach (IEntity item : m_aPersonal)
		{
			if (!item || !item.FindComponent(BaseMagazineComponent))
				continue;
			InventoryItemComponent inv = InventoryItemComponent.Cast(item.FindComponent(InventoryItemComponent));
			if (inv && inv.GetParentSlot() && inv.GetParentSlot().GetStorage() == m_Storage)
				parked.Insert(SCR_ResourceNameUtils.GetPrefabName(item));
		}
	}

	//------------------------------------------------------------------------------------------------
	bool Permits(IEntity item)
	{
		if ((item && (item == m_Transfer || item == m_Swap)) || !Active())
			return true;
#ifdef WORKBENCH
		return GC_PrefabAuthoringSession.IsEditingSelf(m_Manager.GetOwner());
#else
		return false;
#endif
	}

	//------------------------------------------------------------------------------------------------
	void Close()
	{
		if (m_Manager && m_Manager.m_GC_RoleLocker == this)
			m_Manager.m_GC_RoleLocker = null;
		if (m_Storage && m_Storage.GetOwner())
			SCR_EntityHelper.DeleteEntityAndChildren(m_Storage.GetOwner());
		m_aPersonal.Clear();
		m_Storage = null;
		m_Manager = null;
	}
}

//! Native cross-manager access normally allows passing medical supplies. Close that path during selection.
modded class SCR_InventoryStorageManagerComponent
{
	GC_RoleGearLocker m_GC_RoleLocker;

	//------------------------------------------------------------------------------------------------
	override protected bool HandleAccessValidation(InventoryStorageManagerComponent instigatorManager, IEntity item, EInventoryManagerOperation operation)
	{
		if (m_GC_RoleLocker && instigatorManager != this && m_GC_RoleLocker.Active())
			return false;
		return super.HandleAccessValidation(instigatorManager, item, operation);
	}
}

//! Native ground drops have no destination and bypass manager-to-manager validation.
//! Worn, pocket and weapon storage share these preflight events. Do not change native override switches.
modded class ScriptedBaseInventoryStorageComponent
{
	//------------------------------------------------------------------------------------------------
	protected bool GC_RoleTransferAllowed(IEntity item)
	{
		if (!Replication.IsServer() || !GC_LobbyManager.GetManager())
			return true;
		SCR_InventoryStorageManagerComponent manager = SCR_InventoryStorageManagerComponent.Cast(GetHierarchyManager());
		return !manager || !manager.m_GC_RoleLocker || manager.m_GC_RoleLocker.Permits(item);
	}

	//------------------------------------------------------------------------------------------------
	override bool CanRemoveItem(IEntity item)
	{
		return GC_RoleTransferAllowed(item) && super.CanRemoveItem(item);
	}

	//------------------------------------------------------------------------------------------------
	override bool CanStoreItem(IEntity item, int slotID)
	{
		return GC_RoleTransferAllowed(item) && super.CanStoreItem(item, slotID);
	}

	//------------------------------------------------------------------------------------------------
	override bool CanReplaceItem(IEntity nextItem, int slotID)
	{
		return GC_RoleTransferAllowed(nextItem) && super.CanReplaceItem(nextItem, slotID);
	}
}
