//! Role gear is a separate owner RPC. It never opens admin gear or accepts a target player or crate.
modded class GC_LobbyPlayerController
{
	protected int m_iGC_RoleGearRequest;
	protected ref GC_RoleGearView m_GC_RoleGearView;
	protected RplId m_GC_RoleGearBody = RplId.Invalid();

	//------------------------------------------------------------------------------------------------
	void GC_BindRoleGearLock(RplId body)
	{
		if (!Replication.IsServer() || m_GC_RoleGearBody == body)
			return;
		m_GC_RoleGearBody = body;
		Rpc(GC_RpcDoRoleGearLock, body);
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Owner)]
	protected void GC_RpcDoRoleGearLock(RplId body)
	{
		if (GC_LobbyManager.GetManager() && GetGame().GetPlayerController() == this)
			m_GC_RoleGearBody = body;
	}

	//------------------------------------------------------------------------------------------------
	bool GC_PickingRoleGear()
	{
		if (!m_GC_RoleGearBody.IsValid())
			return false;
		GC_LobbyManager lobby = GC_LobbyManager.GetManager();
		if (!lobby || lobby.GC_RoleGearSeconds(this) <= 0)
			return false;
		return GC_GearEntityId(GetControlledEntity()) == m_GC_RoleGearBody;
	}

	//------------------------------------------------------------------------------------------------
	GC_RoleGearView GC_GetRoleGearView()
	{
		return m_GC_RoleGearView;
	}

	//------------------------------------------------------------------------------------------------
	void GC_QueryRoleGear(IEntity body)
	{
		if (!body || GetControlledEntity() != body || GetGame().GetPlayerController() != this)
			return;
		m_GC_RoleGearView = new GC_RoleGearView();
		m_GC_RoleGearView.m_Body = body;
		m_GC_RoleGearView.m_Lobby = GC_LobbyManager.GetManager();
		m_iGC_RoleGearRequest++;
		Rpc(GC_RpcAskRoleGear, m_iGC_RoleGearRequest, GC_GearEntityId(body));
	}

	//------------------------------------------------------------------------------------------------
	void GC_ClearRoleGear()
	{
		m_GC_RoleGearView = null;
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void GC_RpcAskRoleGear(int request, RplId body)
	{
		GC_LobbyManager lobby = GC_LobbyManager.GetManager();
		if (!lobby)
			return;
		GC_RoleGearOffer offer = lobby.GC_ResolveRoleGear(this, body);
		// Spawn before advertising returns. A move in the same frame as spawning
		// the locker can reach the client before the destination storage exists.
		if (!offer || !offer.m_Locker.Open())
			return;
		RplId lockerId = GC_GearEntityId(offer.m_Locker.m_Storage.GetOwner());
		if (!lockerId.IsValid())
			return;
		array<ResourceName> items = {};
		array<int> remaining = {};
		array<int> personal = {};
		foreach (ResourceName prefab, int limit : offer.m_mLimits)
		{
			// No extra issue allowance. Only show copies physically returned to the locker.
			if (limit == 0)
				personal.Insert(items.Count());
			items.Insert(prefab);
			remaining.Insert(lobby.GC_GearRemaining(offer, prefab));
		}
		GC_SendMagazineStock(request, offer);
		Rpc(GC_RpcDoRoleGear, request, body, lockerId, offer.m_iSlot, lobby.GetScenarioParameterRevision(), items, remaining, personal);
	}

	//------------------------------------------------------------------------------------------------
	protected void GC_SendMagazineStock(int request, GC_RoleGearOffer offer)
	{
		if (offer.m_iMagazineWellLimit <= 0 || !offer.m_Locker)
			return;
		array<string> wells = {};
		array<int> remaining = {};
		array<ResourceName> parked = {};
		offer.m_Locker.MagazineStock(offer.m_iMagazineWellLimit, wells, remaining, parked);
		Rpc(GC_RpcDoMagazineStock, request, wells, remaining, parked);
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Owner)]
	protected void GC_RpcDoMagazineStock(int request, array<string> wells, array<int> remaining, array<ResourceName> parked)
	{
		GC_RoleGearView view = m_GC_RoleGearView;
		if (!view || request != m_iGC_RoleGearRequest || GetGame().GetPlayerController() != this || !view.IsCurrent(this))
			return;
		view.m_WellRemaining.Clear();
		view.m_Parked.Clear();
		foreach (int index, string name : wells)
			view.m_WellRemaining.Set(name.ToType(), remaining[index]);
		foreach (ResourceName prefab : parked)
			view.m_Parked.Set(prefab, view.m_Parked.Get(prefab) + 1);
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Owner)]
	protected void GC_RpcDoRoleGear(int request, RplId body, RplId lockerId, int slot, int revision, array<ResourceName> items, array<int> remaining, array<int> personal)
	{
		GC_RoleGearView view = m_GC_RoleGearView;
		if (request != m_iGC_RoleGearRequest || GetGame().GetPlayerController() != this || !view || !view.IsCurrent(this)
			|| GC_GearEntityId(view.m_Body) != body || !items || !remaining
			|| items.Count() != remaining.Count())
			return;
		view.m_LockerId = lockerId;
		view.m_iSlot = slot;
		view.m_iRevision = revision;
		view.m_bOpen = true;
		foreach (int index, ResourceName item : items)
			view.m_mRemaining.Set(item, remaining[index]);
		foreach (int position : personal)
			view.m_ReturnOnly.Insert(items[position]);
	}

	//------------------------------------------------------------------------------------------------
	bool GC_RequestRoleGearItem(ResourceName item, BaseInventoryStorageComponent target, int slot, bool automatic)
	{
		GC_RoleGearView view = GC_RoleGearView.Active(GetControlledEntity());
		if (!view || view.m_bPending || view.m_mRemaining.Get(item) <= 0)
			return false;
		RplId storage = RplId.Invalid();
		if (target)
			storage = Replication.FindItemId(target);
		if (!automatic && !storage.IsValid())
			return false;
		view.m_bPending = true;
		SCR_InventoryMenuUI menu = SCR_InventoryMenuUI.GetInventoryMenu();
		if (menu)
			menu.GC_GearMessage("#GC-RoleGear_Pending");
		Rpc(GC_RpcAskRoleItem, m_iGC_RoleGearRequest, GC_GearEntityId(view.m_Body), view.m_iSlot, view.m_iRevision, item, storage, slot, automatic);
		return true;
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void GC_RpcAskRoleItem(int request, RplId bodyId, int role, int revision, ResourceName item, RplId storage, int slot, bool automatic)
	{
		GC_LobbyManager lobby = GC_LobbyManager.GetManager();
		GC_RoleGearOffer offer;
		if (lobby && !m_bGC_GearServerBusy && revision == lobby.GetScenarioParameterRevision())
			offer = lobby.GC_ResolveRoleGear(this, bodyId);

		if (!offer || offer.m_iSlot != role || !offer.m_mLimits.Contains(item))
		{
			Rpc(GC_RpcDoRoleItem, request, item, -1, false, "#GC-RoleGear_Unavailable");
			return;
		}
		SCR_InventoryStorageManagerComponent manager = SCR_InventoryStorageManagerComponent.Cast(GetControlledEntity().FindComponent(SCR_InventoryStorageManagerComponent));
		int remaining = lobby.GC_GearRemaining(offer, item);
		if (remaining == 0)
		{
			Rpc(GC_RpcDoRoleItem, request, item, 0, false, "#GC-RoleGear_Locked");
			return;
		}
		if (!manager || manager.IsInventoryLocked())
		{
			Rpc(GC_RpcDoRoleItem, request, item, remaining, false, "#GC-Gear_Busy");
			return;
		}
		GC_ItemCatalogueEntry entry = GC_ItemCatalogue.ReadResource(item);
		IEntity created;
		bool stored = offer.m_Locker.Stored(item, created) > 0;
		if (!entry || !entry.m_bPortable || (!stored && !lobby.GC_ReserveGear(offer, item)))
		{
			Rpc(GC_RpcDoRoleItem, request, item, -1, false, "#GC-RoleGear_ItemUnavailable");
			return;
		}

		m_bGC_GearServerBusy = true;
		GC_RoleGearCallback callback = new GC_RoleGearCallback();
		callback.m_Controller = this;
		callback.m_Lobby = lobby;
		callback.m_Offer = offer;
		callback.m_iRequest = request;
		callback.m_iRevision = revision;
		callback.m_sPrefab = item;
		callback.m_bNew = !stored;
		callback.m_Body = GetControlledEntity();
		BaseInventoryStorageComponent target;
		bool replace;
		// Spare ammunition and grenades belong in pockets. A proxy slot would replace the last issue.
		bool deposit = entry.m_sCategory == "Grenades" || entry.m_sCategory == "Magazines" || entry.m_sCategory == "Equipment";
		string failure = GC_GearPlacement.Prepare(manager, entry, storage, automatic, deposit, false, target, slot, created, replace, offer.m_Locker);
		if (!failure.IsEmpty())
		{
			callback.Finish(false, failure);
			return;
		}
		callback.m_Item = created;
		if (!stored && offer.m_iMagazineWellLimit > 0)
		{
			callback.m_Magazines = new map<typename, int>();
			if (!offer.m_Locker.CheckMagazines(created, offer.m_iMagazineWellLimit, callback.m_Magazines))
			{
				callback.Finish(false, "#GC-RoleGear_Locked");
				return;
			}
		}
		bool accepted;
		if (stored)
			accepted = manager.TryMoveItemToStorage(created, target, slot, callback);
		else
			accepted = manager.TryInsertItemInStorage(created, target, slot, callback);
		if (!accepted)
			callback.OnFailed();
	}

	//------------------------------------------------------------------------------------------------
	//! No client-supplied inventory, refund count or destination outside the player's storages.
	bool GC_MoveRoleGear(IEntity item, BaseInventoryStorageComponent target = null, int slot = -1, bool shortcut = false)
	{
		GC_RoleGearView view = GC_RoleGearView.Active(GetControlledEntity());
		RplId id = GC_GearEntityId(item);
		if (!view || view.m_bPending || !id.IsValid())
			return false;
		RplId destination = RplId.Invalid();
		// The offer can arrive before the replicated storage. Leave the item
		// in place and allow a retry without setting the pending flag.
		if (!target && !GC_GearEntity(view.m_LockerId))
			return false;
		if (target)
		{
			destination = Replication.FindItemId(target);
			if (!destination.IsValid())
				return false;
		}
		view.m_bPending = true;
		Rpc(GC_RpcAskRoleMove, m_iGC_RoleGearRequest, GC_GearEntityId(view.m_Body), view.m_iSlot, view.m_iRevision, id, destination, slot, shortcut);
		return true;
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void GC_RpcAskRoleMove(int request, RplId body, int role, int revision, RplId id, RplId destination, int slot, bool shortcut)
	{
		GC_LobbyManager lobby = GC_LobbyManager.GetManager();
		GC_RoleGearOffer offer;
		if (lobby && !m_bGC_GearServerBusy && revision == lobby.GetScenarioParameterRevision())
			offer = lobby.GC_ResolveRoleGear(this, body);
		IEntity item = GC_GearEntity(id);
		if (!offer || offer.m_iSlot != role || !offer.m_Locker.Owns(item) || offer.m_Locker.m_Manager.IsInventoryLocked())
		{
			Rpc(GC_RpcDoRoleItem, request, ResourceName.Empty, -1, false, "#GC-RoleGear_Protected");
			return;
		}
		GC_RoleGearLocker locker = offer.m_Locker;
		SCR_InventoryStorageManagerComponent manager = locker.m_Manager;
		ResourceName prefab = SCR_ResourceNameUtils.GetPrefabName(item);
		BaseInventoryStorageComponent target;
		IEntity swap;
		bool returning = !destination.IsValid();
		if (returning)
		{
			if (slot == -1 && offer.m_mLimits.Contains(prefab))
				target = locker.m_Storage;
		}
		else
		{
			target = BaseInventoryStorageComponent.Cast(Replication.FindItem(destination));
			array<BaseInventoryStorageComponent> personal = {};
			manager.GetStorages(personal);
			if (!target || !personal.Contains(target) || slot < -1 || slot >= target.GetSlotsCount())
				target = null;
			else if (slot >= 0)
			{
				swap = target.GetSlot(slot).GetAttachedEntity();
				// A delayed shortcut must not swap out a newly mounted item.
				if (shortcut && swap)
				{
					target = manager.FindStorageForItem(item, EStoragePurpose.PURPOSE_DEPOSIT);
					slot = -1;
					swap = null;
				}
			}
		}
		if (!target || (swap && (swap == item || !locker.Owns(swap))))
		{
			Rpc(GC_RpcDoRoleItem, request, prefab, -1, false, "#GC-RoleGear_Protected");
			return;
		}

		GC_RoleGearCallback callback = new GC_RoleGearCallback();
		callback.m_Controller = this;
		callback.m_Lobby = lobby;
		callback.m_Offer = offer;
		callback.m_iRequest = request;
		callback.m_iRevision = revision;
		callback.m_sPrefab = prefab;
		callback.m_Body = GetControlledEntity();
		callback.m_Item = item;
		callback.m_bReturn = returning;
		m_bGC_GearServerBusy = true;
		locker.Authorize(item, swap);
		bool accepted;
		if (swap && manager.CanSwapItemStorages(item, swap))
			accepted = manager.TrySwapItemStorages(item, swap, callback);
		else if (!swap && manager.CanMoveItemToStorage(item, target, slot))
			accepted = manager.TryMoveItemToStorage(item, target, slot, callback);
		if (!accepted)
			callback.OnFailed();
	}

	//------------------------------------------------------------------------------------------------
	void GC_FinishRoleItem(GC_RoleGearCallback callback, bool success, string message)
	{
		m_bGC_GearServerBusy = false;
		if (callback.m_Lobby != GC_LobbyManager.GetManager() || !callback.m_Lobby || !callback.m_Body
			|| callback.m_Body != GetControlledEntity() || GetGame().GetPlayerManager().GetPlayerController(GetPlayerId()) != this)
			return;
		int remaining = callback.m_Lobby.GC_GearRemaining(callback.m_Offer, callback.m_sPrefab);
		if (success)
			GC_SendMagazineStock(callback.m_iRequest, callback.m_Offer);
		Rpc(GC_RpcDoRoleItem, callback.m_iRequest, callback.m_sPrefab, remaining, success, message);
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Owner)]
	protected void GC_RpcDoRoleItem(int request, ResourceName item, int remaining, bool success, string message)
	{
		GC_RoleGearView view = m_GC_RoleGearView;
		if (!view || request != m_iGC_RoleGearRequest || GetGame().GetPlayerController() != this || !view.IsCurrent(this))
			return;
		view.m_bPending = false;
		if (remaining >= 0)
			view.m_mRemaining.Set(item, remaining);
		SCR_InventoryMenuUI menu = SCR_InventoryMenuUI.GetInventoryMenu();
		if (menu && view.m_bOpen)
		{
			menu.GC_CatalogueTransferResult(success);
			menu.GC_GearMessage(message);
		}
	}
}

class GC_RoleGearCallback : ScriptedInventoryOperationCallback
{
	GC_LobbyPlayerController m_Controller;
	GC_LobbyManager m_Lobby;
	ref GC_RoleGearOffer m_Offer;
	IEntity m_Body;
	IEntity m_Item;
	ResourceName m_sPrefab;
	bool m_bNew;
	ref map<typename, int> m_Magazines;
	bool m_bReturn;
	int m_iRequest;
	int m_iRevision;
	protected bool m_bFinished;

	//------------------------------------------------------------------------------------------------
	void Finish(bool success, string message)
	{
		if (m_bFinished)
			return;
		m_bFinished = true;
		if (m_Offer.m_Locker)
		{
			m_Offer.m_Locker.Authorize(null);
			if (success && m_bNew)
				m_Offer.m_Locker.Track(m_Item, m_Magazines);
		}
		if (!success && m_bNew)
		{
			if (m_Item)
				SCR_EntityHelper.DeleteEntityAndChildren(m_Item);
			if (m_Lobby)
				m_Lobby.GC_RefundGear(m_Offer.Key(m_sPrefab));
		}
		if (m_Controller)
			m_Controller.GC_FinishRoleItem(this, success, message);
	}

	//------------------------------------------------------------------------------------------------
	override void OnComplete()
	{
		GC_RoleGearOffer current;
		if (m_Controller && m_Body && m_Lobby && GC_LobbyManager.GetManager() == m_Lobby && m_iRevision == m_Lobby.GetScenarioParameterRevision())
			current = m_Lobby.GC_ResolveRoleGear(m_Controller, GC_LobbyPlayerController.GC_GearEntityId(m_Body));
		if (!current || current.m_Locker != m_Offer.m_Locker || current.m_sIdentity != m_Offer.m_sIdentity
			|| current.m_iSlot != m_Offer.m_iSlot || !current.m_mLimits.Contains(m_sPrefab))
		{
			Finish(false, "#GC-RoleGear_Unavailable");
			return;
		}
		if (m_bReturn)
			Finish(true, "#GC-RoleGear_Returned");
		else
			Finish(true, "#GC-Catalogue_Added");
	}

	//------------------------------------------------------------------------------------------------
	override void OnFailed()
	{
		Finish(false, "Item does not fit");
	}
}
