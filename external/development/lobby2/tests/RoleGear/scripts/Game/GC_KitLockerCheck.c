#ifdef WORKBENCH
modded class GC_LobbyManager
{
	protected IEntity m_KitLast;

	//------------------------------------------------------------------------------------------------
	string KitLocker(int action, string match)
	{
		GC_LobbyPlayerController pc = GC_LobbyPlayerController.Cast(GetGame().GetPlayerController());
		if (!pc || !pc.GetControlledEntity() || !Replication.IsServer() || RplSession.Mode() != RplMode.None)
			return "offline Play only";
		IEntity body = pc.GetControlledEntity();
		SCR_InventoryStorageManagerComponent manager = SCR_InventoryStorageManagerComponent.Cast(body.FindComponent(SCR_InventoryStorageManagerComponent));
		if (!manager)
			return "no inventory";
		GC_RoleGearLocker locker = manager.m_GC_RoleLocker;
		array<IEntity> items = {};
		manager.GetItems(items);
		int removable;
		int n;
		string unchecked;
		IEntity found;
		foreach (IEntity item : items)
		{
			ResourceName name = SCR_ResourceNameUtils.GetPrefabName(item);
			if (name.Contains(match))
			{
				n++;
				found = item;
			}
			InventoryItemComponent inv = InventoryItemComponent.Cast(item.FindComponent(InventoryItemComponent));
			if (inv && inv.GetParentSlot() && manager.CanRemoveItemFromStorage(item, inv.GetParentSlot().GetStorage()))
			{
				removable++;
				if (removable < 4)
					unchecked += FilePath.StripPath(name) + " ";
			}
		}
		string info = string.Format("total=%1 match=%2 removable=%3 %4", items.Count(), n, removable, unchecked);
		if (found)
			info += " id=" + GC_LobbyPlayerController.GC_GearEntityId(found).ToString();
		if (!locker)
			return info + " no locker";
		bool active = locker.Active();
		info += string.Format(" bound=%1 base=%2", active, locker.m_mBase.Count());
		if (!active)
			return info;
		GC_RoleGearOffer offer = GC_ResolveRoleGear(pc, GC_LobbyPlayerController.GC_GearEntityId(body));
		if (!offer)
			return info + " no offer";
		ResourceName chosen;
		foreach (ResourceName key, int limit : offer.m_mLimits)
		{
			if (!key.Contains(match))
				continue;
			chosen = key;
			IEntity parked;
			int stored = locker.Stored(key, parked);
			info += string.Format(" %1 start=%2 stored=%3 left=%4", FilePath.StripPath(key), locker.m_mBase.Get(key), stored, GC_GearRemaining(offer, key));
			if (parked)
				info += " saved=" + GC_LobbyPlayerController.GC_GearEntityId(parked).ToString();
		}
		if (action == 1 && found)
		{
			m_KitLast = found;
			info += " return=" + pc.GC_MoveRoleGear(found).ToString();
		}
		if (action == 2 && found)
		{
			InventoryItemComponent inv = InventoryItemComponent.Cast(found.FindComponent(InventoryItemComponent));
			info += " drop=" + manager.TryRemoveItemFromStorage(found, inv.GetParentSlot().GetStorage()).ToString();
		}
		if (action == 3 && !chosen.IsEmpty())
			info += " take=" + pc.GC_RequestRoleGearItem(chosen, null, -1, true).ToString();
		if (action == 4 && found && locker.m_Storage)
			info += " foreign=" + pc.GC_MoveRoleGear(found, locker.m_Storage).ToString();
		if (action == 5 && m_KitLast)
			info += " replay=" + pc.GC_MoveRoleGear(m_KitLast).ToString();
		return info;
	}
}
#endif
