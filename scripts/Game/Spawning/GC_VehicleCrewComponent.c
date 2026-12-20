[ComponentEditorProps(category: "GC Lobby/Spawning", description: "Fills selected vehicle compartments with an authored AI crew during GC Lobby.")]
class GC_VehicleCrewComponentClass : ScriptComponentClass
{
}

class GC_VehicleCrewComponent : ScriptComponent
{
	[Attribute("0", UIWidgets.CheckBox, "Seat the AI crew as soon as the active lobby initializes, including before Match.")]
	protected bool m_bSpawnBeforeMatch;

	[Attribute("1", UIWidgets.CheckBox, "Include pilot compartments.")]
	protected bool m_bAllowPilot;

	[Attribute("1", UIWidgets.CheckBox, "Include turret compartments.")]
	protected bool m_bAllowTurret;

	[Attribute("1", UIWidgets.CheckBox, "Include cargo compartments.")]
	protected bool m_bAllowCargo;

	[Attribute("0", UIWidgets.CheckBox, "Keep AI gunners in their turret compartments.")]
	protected bool m_bKeepGunnersSeated;

	[Attribute("0", UIWidgets.CheckBox, "Keep the gunners together in a separate group without waypoint orders.")]
	protected bool m_bShareIdleGunnerGroup;

	[Attribute("0", UIWidgets.CheckBox, "Keep each gunner in its own idle group when the main crew receives waypoint orders.")]
	protected bool m_bSeparateOrderedGunners;

	[Attribute("0", UIWidgets.CheckBox, "Use each eligible compartment's default character instead of the authored crew list.")]
	protected bool m_bUseDefaultCrew;

	[Attribute("", UIWidgets.ResourceAssignArray, "Character prefabs in native compartment order.", params: "et")]
	protected ref array<ResourceName> m_aCharacters;

	[Attribute("", UIWidgets.Auto, "Existing AI waypoint names assigned to the main crew group in order.")]
	protected ref array<string> m_aCrewWaypoints;

	[Attribute("0", UIWidgets.SpinBox, "Seconds after boarding before assigning crew waypoints.", params: "0 86400")]
	protected float m_fCrewWaypointDelay;

	[Attribute("0", UIWidgets.CheckBox, "Assign this route only if the crew group has no existing waypoints.")]
	protected bool m_bAssignInitialCrewOrders;

	[Attribute("", UIWidgets.Object, "Optional ordered crew groups and seat filters. When set, these replace the single roster above.")]
	protected ref array<ref GC_SpawnCrewGroup> m_aCrewGroups;

	protected GC_LobbyManager m_Manager;

	override protected void OnPostInit(IEntity owner)
	{
		super.OnPostInit(owner);
		if (Replication.IsServer() && GetGame().InPlayMode())
			GetGame().GetCallqueue().CallLater(ConnectToLobby, 0);
	}

	protected void ConnectToLobby()
	{
		m_Manager = GC_LobbyManager.GetManager();
		if (!m_Manager || ((!m_aCrewGroups || m_aCrewGroups.IsEmpty())
			&& !m_bUseDefaultCrew && (!m_aCharacters || m_aCharacters.IsEmpty())))
			return;

		m_Manager.m_OnLobbyPhaseChanged.Insert(OnLobbyPhaseChanged);
		OnLobbyPhaseChanged(m_Manager.GetLobbyPhase());
	}

	protected void OnLobbyPhaseChanged(SCR_EGameModeState phase)
	{
		if (!IsCrewPhase(phase))
			return;

		m_Manager.m_OnLobbyPhaseChanged.Remove(OnLobbyPhaseChanged);
		GetGame().GetCallqueue().CallLater(SpawnCrew, 0);
	}

	protected void SpawnCrew()
	{
		IEntity owner = GetOwner();
		if (!owner || !CanRunCrew())
			return;

		GC_CrewJob job = new GC_CrewJob();
		job.m_bPlacedCrew = true;
		job.m_Component = this;
		if (m_aCrewGroups && !m_aCrewGroups.IsEmpty())
		{
			foreach (GC_SpawnCrewGroup crew : m_aCrewGroups)
			{
				if (!crew || !crew.IsValid() || !crew.Prepare())
					return;
			}
			job.Start(m_Manager, owner, m_aCrewGroups);
			return;
		}

		GC_SpawnCrewGroup single = new GC_SpawnCrewGroup();
		single.m_bDriver = m_bAllowPilot;
		single.m_bGunners = m_bAllowTurret;
		single.m_bPassengers = m_bAllowCargo;
		single.m_bKeepGunnersSeated = m_bKeepGunnersSeated;
		single.m_bShareIdleGunnerGroup = m_bShareIdleGunnerGroup;
		single.m_bSeparateOrderedGunners = m_bSeparateOrderedGunners;
		single.m_aWaypoints = m_aCrewWaypoints;
		single.m_fWaypointDelay = m_fCrewWaypointDelay;
		if (!m_bUseDefaultCrew)
			single.m_aCharacters = m_aCharacters;
		job.m_bSimple = true;
		array<ref GC_SpawnCrewGroup> groups = {single};
		job.Start(m_Manager, owner, groups);
	}

	void FinishCrew(GC_CrewJob job)
	{
		foreach (GC_InitialCrewOrders orders : job.GetInitialOrders())
		{
			GetGame().GetCallqueue().CallLater(AssignOrders, Math.Round(orders.m_fDelay * 1000),
				false, orders.m_Group, orders.m_aWaypoints, !job.m_bSimple || m_bAssignInitialCrewOrders, orders.m_bSkipUnavailable);
		}
	}

	protected bool IsCrewPhase(SCR_EGameModeState phase)
	{
		return phase == SCR_EGameModeState.GAME || (m_bSpawnBeforeMatch
			&& (phase == SCR_EGameModeState.PREGAME || phase == SCR_EGameModeState.SLOTTING || phase == SCR_EGameModeState.BRIEFING));
	}

	bool CanRunCrew()
	{
		return Replication.IsServer() && m_Manager && m_Manager == GC_LobbyManager.GetManager()
			&& IsCrewPhase(m_Manager.GetLobbyPhase());
	}

	protected void AssignOrders(AIGroup group, array<string> waypoints, bool initialOnly, bool skipUnavailable = false)
	{
		if (!group || !CanRunCrew())
			return;
		if (initialOnly)
		{
			array<AIWaypoint> existing = {};
			group.GetWaypoints(existing);
			if (!existing.IsEmpty())
				return;
		}
		GC_WaypointOrders.Apply(group, waypoints, false, skipUnavailable);
	}

	override void OnDelete(IEntity owner)
	{
		if (m_Manager)
			m_Manager.m_OnLobbyPhaseChanged.Remove(OnLobbyPhaseChanged);
		GetGame().GetCallqueue().Remove(ConnectToLobby);
		GetGame().GetCallqueue().Remove(SpawnCrew);
		GetGame().GetCallqueue().Remove(AssignOrders);
		super.OnDelete(owner);
	}
}
