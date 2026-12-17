//! Owner-only display data. The server builds an independent offer on every item request.
class GC_RoleGearView
{
	IEntity m_Body;
	RplId m_LockerId = RplId.Invalid();
	GC_LobbyManager m_Lobby;
	int m_iSlot = -1;
	int m_iRevision = -1;
	bool m_bPending;
	bool m_bOpen;
	ref set<ResourceName> m_ReturnOnly = new set<ResourceName>();
	ref map<ResourceName, int> m_mRemaining = new map<ResourceName, int>();

	//------------------------------------------------------------------------------------------------
	ref map<typename, int> m_WellRemaining = new map<typename, int>();
	ref map<ResourceName, int> m_Parked = new map<ResourceName, int>();

	int Available(GC_ItemCatalogueEntry entry)
	{
		int allowance = m_mRemaining.Get(entry.m_sPrefab);
		int left;
		if (entry.m_MagazineWell && m_WellRemaining.Find(entry.m_MagazineWell, left))
			return Math.Min(allowance, left + m_Parked.Get(entry.m_sPrefab));
		return allowance;
	}

	//------------------------------------------------------------------------------------------------
	bool IsCurrent(GC_LobbyPlayerController pc)
	{
		return pc && m_Body && pc.GetControlledEntity() == m_Body && m_Lobby && GC_LobbyManager.GetManager() == m_Lobby
			&& m_Lobby.GC_RoleGearSeconds(pc) > 0 && SCR_AIDamageHandling.IsAlive(m_Body);
	}

	//------------------------------------------------------------------------------------------------
	static GC_RoleGearView Active(IEntity owner)
	{
		GC_LobbyPlayerController pc = GC_LobbyPlayerController.Cast(GetGame().GetPlayerController());
		if (!owner || !pc)
			return null;
		GC_RoleGearView view = pc.GC_GetRoleGearView();
		if (!view || !view.m_bOpen || owner != view.m_Body || !view.IsCurrent(pc))
			return null;
		return view;
	}
}
