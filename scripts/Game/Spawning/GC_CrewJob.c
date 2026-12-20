//! Per-vehicle progress. Shared authored definitions are never used as cursors.
class GC_CrewJob : GC_SpawnAttempt
{
	GC_VehicleCrewComponent m_Component;
	bool m_bSimple;
	bool m_bYield;
	int m_iCharacter;
	int m_iStation;
	AIGroup m_Group;
	AIGroup m_IdleGroup;

	protected IEntity m_Vehicle;
	protected SCR_DamageManagerComponent m_Damage;
	protected ref array<ref GC_RuleAction> m_aFollowUpOrders = {};
	protected ref array<BaseCompartmentSlot> m_aSeats = {};
	protected ref array<ref GC_SpawnCrewGroup> m_aRoster = {};
	protected int m_iCrewGroup;
	protected int m_iStarted;

	bool Start(GC_LobbyManager manager, IEntity vehicle, array<ref GC_SpawnCrewGroup> roster)
	{
		SCR_BaseCompartmentManagerComponent compartments = SCR_BaseCompartmentManagerComponent.Cast(vehicle.FindComponent(SCR_BaseCompartmentManagerComponent));
		if (!compartments || (roster && roster.Count() > 16))
			return false;
		compartments.GetCompartments(m_aSeats);
		if (m_aSeats.IsEmpty() || m_aSeats.Count() > 128)
			return false;
		m_Vehicle = vehicle;
		m_Damage = SCR_DamageManagerComponent.Cast(vehicle.FindComponent(SCR_DamageManagerComponent));
		if (roster && !roster.IsEmpty())
		{
			foreach (GC_SpawnCrewGroup crew : roster)
				m_aRoster.Insert(crew);
		}
		else
			m_aRoster.Insert(new GC_SpawnCrewGroup());
		m_iStarted = System.GetTickCount();
		return manager.GC_QueueCrew(this);
	}

	//------------------------------------------------------------------------------------------------
	//! False keeps this job at the head so a later vehicle can join its named groups.
	bool Advance(GC_LobbyManager manager)
	{
		if (!m_Vehicle || (m_bPlacedCrew && (!m_Component || !m_Component.CanRunCrew()))
			|| (!m_bPlacedCrew && !manager.GC_HasFrameworkSource(m_RuleSource)))
			return Cancel();

		// A destroyed vehicle is now battlefield debris. Never replace its casualties.
		if (m_Damage && m_Damage.IsDestroyed())
			return true;

		m_bYield = false;
		while (m_iCrewGroup < m_aRoster.Count())
		{
			if (!m_aRoster[m_iCrewGroup].Fill(m_aSeats, this))
			{
				PrintFormat("GC | Mission Framework | Crew boarding failed: %1", Describe(), level: LogLevel.WARNING);
				return Cancel();
			}
			if (m_bYield)
				return false;
			m_iCrewGroup++;
			m_iStation = 0;
			m_Group = null;
			m_IdleGroup = null;
		}
		if (m_bPlacedCrew)
			m_Component.FinishCrew(this);
		else if (!HasCrew() || !Commit())
			return Cancel();
		foreach (GC_RuleAction action : m_aFollowUpOrders)
		{
			AIGroup group = AIGroup.Cast(m_Vehicle.GetWorld().FindEntityByName(action.m_sTextOrName));
			GC_WaypointOrders.Apply(group, action.m_aFlagNames, action.m_bFlagAnswer);
		}
		return true;
	}

	//------------------------------------------------------------------------------------------------
	//! A subsequent action in the same event can address a crew before its first seat exists.
	bool DeferOrders(GC_RuleAction action, GC_MissionRuleEngine source)
	{
		if (source != m_RuleSource || !m_Vehicle)
			return false;
		foreach (GC_SpawnCrewGroup crew : m_aRoster)
		{
			if (crew.m_sGroupName == action.m_sTextOrName && !crew.m_bNameShadowedByAnchor)
			{
				m_aFollowUpOrders.Insert(action);
				return true;
			}
		}
		return false;
	}

	//------------------------------------------------------------------------------------------------
	bool Cancel()
	{
		Rollback();
		if (m_Vehicle && !m_bPlacedCrew)
			SCR_EntityHelper.DeleteEntityAndChildren(m_Vehicle);
		return true;
	}

	//------------------------------------------------------------------------------------------------
	string Describe()
	{
		string name = "<removed>";
		if (m_Vehicle)
			name = m_Vehicle.GetName();
		return string.Format("vehicle=%1 group=%2 occupants=%3 elapsedMs=%4", name, m_iCrewGroup, m_aCrew.Count(), System.GetTickCount() - m_iStarted);
	}
}

modded class GC_LobbyManager
{
	protected ref array<ref GC_CrewJob> m_aGC_CrewJobs = {};
	protected int m_iGC_NextCrewWarning;
	protected ref set<ResourceName> m_GC_CrewResources = new set<ResourceName>();
	protected ref array<ref Resource> m_aGC_WarmCrew = {};

	//------------------------------------------------------------------------------------------------
	//! Bound both retained resources and work per staging update. Never instantiate live AI here.
	void GC_PrepareCrews(array<ref GC_CompiledMissionRule> rules)
	{
		if (!GC_HasFrameworkSource(m_MissionRuleEngine) || GC_LobbyPhase.IsAtOrAfter(GetLobbyPhase(), SCR_EGameModeState.GAME))
			return;
		GC_CollectCrews(rules);
		if (!m_GC_CrewResources.IsEmpty())
			GetGame().GetCallqueue().CallLater(GC_WarmCrew, 100, false);
	}

	protected void GC_CollectCrews(array<ref GC_CompiledMissionRule> rules)
	{
		foreach (GC_CompiledMissionRule rule : rules)
		{
			if (!rule)
				continue;
			if (rule.m_aChoices)
				GC_CollectCrews(rule.m_aChoices);
			if (!rule.m_aThen)
				continue;
			foreach (GC_RuleAction action : rule.m_aThen)
			{
				GC_CrewedVehicleSpawn vehicle = GC_CrewedVehicleSpawn.Cast(action.m_Spawn);
				if (!vehicle || !vehicle.m_aCrewGroups)
					continue;
				foreach (GC_SpawnCrewGroup group : vehicle.m_aCrewGroups)
				{
					if (group.m_aStations && !group.m_aStations.IsEmpty())
					{
						foreach (GC_SpawnCrewStation station : group.m_aStations)
							GC_CollectStation(station);
					}
					else
						GC_CollectStation(group);
				}
			}
		}
	}

	protected void GC_CollectStation(GC_SpawnCrewStation station)
	{
		if (!station.m_aCharacters)
			return;
		foreach (ResourceName name : station.m_aCharacters)
		{
			if (m_GC_CrewResources.Count() >= 64)
				return;
			if (!name.IsEmpty())
				m_GC_CrewResources.Insert(name);
		}
	}

	protected void GC_WarmCrew()
	{
		if (this != GetManager() || !GC_HasFrameworkSource(m_MissionRuleEngine) || GC_LobbyPhase.IsAtOrAfter(GetLobbyPhase(), SCR_EGameModeState.GAME))
			return;
		int index = m_aGC_WarmCrew.Count();
		if (index >= m_GC_CrewResources.Count())
			return;
		m_aGC_WarmCrew.Insert(Resource.Load(m_GC_CrewResources[index]));
		if (index + 1 < m_GC_CrewResources.Count())
			GetGame().GetCallqueue().CallLater(GC_WarmCrew, 100, false);
	}

	bool GC_DeferCrewOrders(GC_MissionRuleEngine source, GC_RuleAction action)
	{
		foreach (GC_CrewJob job : m_aGC_CrewJobs)
		{
			if (job.DeferOrders(action, source))
				return true;
		}
		return false;
	}

	//------------------------------------------------------------------------------------------------
	bool GC_QueueCrew(GC_CrewJob job)
	{
		if (!Replication.IsServer() || this != GetManager() || !GC_LobbyGameMode.GetGameMode() || m_aGC_CrewJobs.Count() >= 4096)
			return false;
		m_aGC_CrewJobs.Insert(job);
		if (m_aGC_CrewJobs.Count() == 1)
			GetGame().GetCallqueue().CallLater(GC_AdvanceCrew, 1, false);
		return true;
	}

	//------------------------------------------------------------------------------------------------
	protected void GC_AdvanceCrew()
	{
		if (m_aGC_CrewJobs.IsEmpty())
			return;
		if (!Replication.IsServer() || this != GetManager() || !GC_LobbyGameMode.GetGameMode()
			|| GC_LobbyPhase.IsAtOrAfter(GetLobbyPhase(), SCR_EGameModeState.POSTGAME))
		{
			GC_StopCrew();
			return;
		}
		GC_CrewJob job = m_aGC_CrewJobs[0];
		int start = System.GetTickCount();
		bool done = job.Advance(this);
		int cost = System.GetTickCount() - start;
		if (cost >= 30 && start >= m_iGC_NextCrewWarning)
		{
			m_iGC_NextCrewWarning = start + 5000;
			PrintFormat("GC | Mission Framework | slow crew step ms=%1 pending=%2 %3", cost, m_aGC_CrewJobs.Count(), job.Describe(), level: LogLevel.WARNING);
		}
		if (done && !m_aGC_CrewJobs.IsEmpty())
			m_aGC_CrewJobs.RemoveItemOrdered(job);
		if (!m_aGC_CrewJobs.IsEmpty())
			GetGame().GetCallqueue().CallLater(GC_AdvanceCrew, 16, false);
	}

	//------------------------------------------------------------------------------------------------
	void GC_StopCrew()
	{
		GetGame().GetCallqueue().Remove(GC_AdvanceCrew);
		GetGame().GetCallqueue().Remove(GC_WarmCrew);
		m_aGC_WarmCrew.Clear();
		m_GC_CrewResources.Clear();
		foreach (GC_CrewJob job : m_aGC_CrewJobs)
			job.Cancel();
		m_aGC_CrewJobs.Clear();
	}
}
