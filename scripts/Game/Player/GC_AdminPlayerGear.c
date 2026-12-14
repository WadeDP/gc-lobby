//! Only the authenticated requester's connection needs the selected character streamed in.
class GC_PlayerGearView
{
	int m_iRequest;
	int m_iPlayer;
	string m_sIdentity;
	IEntity m_Body;
	protected SCR_InventoryStorageManagerComponent m_Manager;
	protected ref array<RplComponent> m_aNodes = {};
	protected RplIdentity m_Connection;
	protected GC_LobbyPlayerController m_Requester;

	//------------------------------------------------------------------------------------------------
	IEntity ResolveBody()
	{
		GC_LobbyManager lobby = GC_LobbyManager.GetManager();
		PlayerManager players = GetGame().GetPlayerManager();
		if (!lobby || !players.IsPlayerConnected(m_iPlayer) || m_sIdentity.IsEmpty() || lobby.GetPlayerVoiceIdentity(m_iPlayer) != m_sIdentity)
			return null;
		return players.GetPlayerControlledEntity(m_iPlayer);
	}

	//------------------------------------------------------------------------------------------------
	void Pin(GC_LobbyPlayerController requester)
	{
		RplIdentity connection = requester.GetRplIdentity();
		if (!connection.IsValid() || connection == RplIdentity.Local())
			return;
		m_Requester = requester;
		m_Connection = connection;
		m_Manager = SCR_InventoryStorageManagerComponent.Cast(m_Body.FindComponent(SCR_InventoryStorageManagerComponent));
		m_Manager.m_OnItemAddedInvoker.Insert(OnInventoryChanged);
		m_Manager.m_OnItemRemovedInvoker.Insert(OnInventoryChanged);
		RefreshNodes();
	}

	//------------------------------------------------------------------------------------------------
	protected void OnInventoryChanged(IEntity item, BaseInventoryStorageComponent storage)
	{
		GetGame().GetCallqueue().Remove(RefreshNodes);
		GetGame().GetCallqueue().CallLater(RefreshNodes, 0);
	}

	//------------------------------------------------------------------------------------------------
	protected void RefreshNodes()
	{
		if (!Replication.IsServer() || !m_Manager || !m_Body || ResolveBody() != m_Body || !m_Requester
			|| m_Requester.GetRplIdentity() != m_Connection || !SCR_Global.IsAdmin(m_Requester.GetPlayerId()))
			return;
		// Clothing contents are independent nodes. Pinning only the character leaves pockets empty.
		array<IEntity> items = {};
		m_Manager.GetItems(items);
		items.Insert(m_Body);
		array<RplComponent> nodes = {};
		foreach (IEntity item : items)
		{
			RplComponent node = RplComponent.Cast(item.FindComponent(RplComponent));
			if (!node || nodes.Contains(node))
				continue;
			nodes.Insert(node);
			if (!m_aNodes.Contains(node))
				node.EnableStreamingConNode(m_Connection, false);
		}
		foreach (RplComponent previous : m_aNodes)
		{
			if (previous && !nodes.Contains(previous))
				previous.EnableStreamingConNode(m_Connection, true);
		}
		m_aNodes = nodes;
	}

	//------------------------------------------------------------------------------------------------
	void Release()
	{
		GetGame().GetCallqueue().Remove(RefreshNodes);
		if (m_Manager)
		{
			m_Manager.m_OnItemAddedInvoker.Remove(OnInventoryChanged);
			m_Manager.m_OnItemRemovedInvoker.Remove(OnInventoryChanged);
		}
		foreach (RplComponent node : m_aNodes)
		{
			if (node)
				node.EnableStreamingConNode(m_Connection, true);
		}
		m_aNodes.Clear();
		m_Manager = null;
		m_Requester = null;
	}
}

class GC_PlayerGearCallback : ScriptedInventoryOperationCallback
{
	GC_LobbyPlayerController m_Controller;
	int m_iActor;
	string m_sIdentity;
	string m_sContext;
	protected bool m_bFinished;

	//------------------------------------------------------------------------------------------------
	override void OnComplete()
	{
		Finish(true, "Inventory updated.");
	}

	//------------------------------------------------------------------------------------------------
	override void OnFailed()
	{
		Finish(false, "Inventory change failed.");
	}

	//------------------------------------------------------------------------------------------------
	protected void Finish(bool success, string message)
	{
		if (m_bFinished)
			return;
		m_bFinished = true;
		if (SCR_PlayerIdentityUtils.GetPlayerIdentityId(m_iActor) != m_sIdentity)
			m_iActor = 0;
		GC_AdminActionLogger.Log(m_iActor, "gear-edit", m_sContext, message);
		if (m_Controller && GC_LobbyManager.GetManager())
			m_Controller.GC_FinishGear(success, m_sContext, message, false);
	}
}
