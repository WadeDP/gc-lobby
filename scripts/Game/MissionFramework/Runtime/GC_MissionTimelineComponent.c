[ComponentEditorProps(category: "GC Lobby/Mission", description: "Base for a mission's local timeline. Add a concrete subclass and RplComponent to a named anchor.")]
class GC_MissionTimelineComponentClass : ScriptComponentClass
{
}

//! A server start is durable for late joiners. Only the mission's presentation runs locally.
class GC_MissionTimelineComponent : ScriptComponent
{
	[RplProp()]
	protected WorldTimestamp m_StartedAt;

	[RplProp(onRplName: "QueueRefresh")]
	protected int m_iRevision;

	protected int m_iPresented;
	protected int m_iWaits;
	protected GC_LobbyManager m_Manager;

	//------------------------------------------------------------------------------------------------
	//! Override in the mission addon. Seek silently past elapsed cues and retain the final pose.
	protected bool StartLocal(int elapsedMs)
	{
		return false;
	}

	//------------------------------------------------------------------------------------------------
	//! Release only the resources owned by this presentation. Safe after a partial start.
	protected void StopLocal()
	{
	}

	//------------------------------------------------------------------------------------------------
	bool StartTimeline(GC_LobbyManager manager)
	{
		IEntity owner = GetOwner();
		if (!Replication.IsServer() || !manager || manager != GC_LobbyManager.GetManager() || !manager.AreMissionInteractionsActive())
			return false;
		if (!owner || owner.GetWorld() != GetGame().GetWorld() || !owner.FindComponent(RplComponent) || Type() == GC_MissionTimelineComponent)
			return false;

		ChimeraWorld world = GetGame().GetWorld();
		m_StartedAt = world.GetServerTimestamp();
		m_iRevision++;
		Replication.BumpMe();
		if (!System.IsConsoleApp())
			Refresh();
		return true;
	}

	//------------------------------------------------------------------------------------------------
	override protected void OnPostInit(IEntity owner)
	{
		super.OnPostInit(owner);
		if (GetGame().InPlayMode() && !System.IsConsoleApp())
			QueueRefresh();
	}

	//------------------------------------------------------------------------------------------------
	//! Read both snapshot fields together after injection, including initial proxy creation.
	protected void QueueRefresh()
	{
		m_iWaits = 0;
		GetGame().GetCallqueue().Remove(Refresh);
		GetGame().GetCallqueue().Call(Refresh);
	}

	//------------------------------------------------------------------------------------------------
	protected void Refresh()
	{
		GC_LobbyManager manager = GC_LobbyManager.GetManager();
		if (!GetOwner() || GetOwner().GetWorld() != GetGame().GetWorld() || System.IsConsoleApp())
			return;

		// A streamed anchor can arrive before the lobby snapshot on a joining client.
		if (!manager)
		{
			Disconnect();
			if (m_iRevision && !Replication.IsServer() && m_iWaits < 40)
			{
				m_iWaits++;
				GetGame().GetCallqueue().CallLater(Refresh, 250);
			}
			return;
		}

		if (manager != m_Manager)
		{
			Disconnect();
			m_Manager = manager;
			m_Manager.m_OnLobbyPhaseChanged.Insert(OnPhase);
		}

		OnPhase(manager.GetLobbyPhase());
	}

	//------------------------------------------------------------------------------------------------
	protected void OnPhase(SCR_EGameModeState phase)
	{
		if (!m_Manager || m_Manager != GC_LobbyManager.GetManager() || phase != SCR_EGameModeState.GAME)
		{
			ReleasePresentation();
			return;
		}

		if (!m_iRevision || m_iPresented == m_iRevision)
			return;

		ReleasePresentation();
		ChimeraWorld world = GetGame().GetWorld();
		int elapsedMs = Math.Max(0, Math.Round(world.GetServerTimestamp().DiffMilliseconds(m_StartedAt)));
		if (StartLocal(elapsedMs))
			m_iPresented = m_iRevision;
		else
			StopLocal();
	}

	//------------------------------------------------------------------------------------------------
	protected void ReleasePresentation()
	{
		if (m_iPresented)
			StopLocal();
		m_iPresented = 0;
	}

	//------------------------------------------------------------------------------------------------
	protected void Disconnect()
	{
		if (m_Manager)
			m_Manager.m_OnLobbyPhaseChanged.Remove(OnPhase);
		m_Manager = null;
		ReleasePresentation();
	}

	//------------------------------------------------------------------------------------------------
	override void OnDelete(IEntity owner)
	{
		GetGame().GetCallqueue().Remove(Refresh);
		Disconnect();
		super.OnDelete(owner);
	}
}
