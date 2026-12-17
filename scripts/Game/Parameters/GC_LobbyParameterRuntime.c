//! Parameter deadlines share the existing replicated phase clock. Respawns use
//! the mission-operation ticket owner and its authoritative slot spawn path.
modded class GC_LobbyManager
{
	//! Server only, once per changed input after the entire batch commits.
	ref ScriptInvoker<GC_LobbyParameterDefinition, GC_LobbyParameterValue, GC_LobbyParameterValue, int> m_OnParameterCommitted = new ScriptInvoker<GC_LobbyParameterDefinition, GC_LobbyParameterValue, GC_LobbyParameterValue, int>();
	protected bool m_bGC_ParameterWarningSent;
	protected bool m_bGC_ParameterLockSent;
	protected SCR_EGameModeState m_eGC_ParameterPhase = -1;
	protected ref map<string, int> m_mGC_LastParameterWave = new map<string, int>();

	//------------------------------------------------------------------------------------------------
	//! Read a detached value from mission actions and conditions.
	GC_LobbyParameterValue GC_ReadParameter(FactionKey factionKey, string key)
	{
		if (factionKey.IsEmpty())
			return null;
		return GC_CopyParameter(factionKey, key, false);
	}

	//------------------------------------------------------------------------------------------------
	GC_LobbyParameterValue GC_ReadAdminParameter(string key)
	{
		return GC_CopyParameter("", key, true);
	}

	//------------------------------------------------------------------------------------------------
	protected GC_LobbyParameterValue GC_CopyParameter(FactionKey factionKey, string key, bool adminOnly)
	{
		if (!Replication.IsServer() || m_bShutdown || GetManager() != this || key.IsEmpty() || !EnsureParameterCatalog())
			return null;

		foreach (int index, GC_LobbyParameterDefinition definition : m_ParameterCatalog.GetDefinitions())
		{
			if (definition.IsAdminOnly() != adminOnly || definition.GetOwnerFactionKey() != factionKey || definition.GetParameterKey() != key)
				continue;
			GC_LobbyParameterValue copy = new GC_LobbyParameterValue();
			copy.CopyFrom(m_ParameterCatalog.FindValue(index));
			return copy;
		}
		return null;
	}

	//------------------------------------------------------------------------------------------------
	override void OnGameStateChanged(SCR_EGameModeState state)
	{
		super.OnGameStateChanged(state);
		if (Replication.IsServer())
			GC_OnParameterPhaseChanged(state);
	}

	//------------------------------------------------------------------------------------------------
	override bool TryApplyScenarioParameters(int playerId, int baseRevision, array<ref GC_LobbyParameterValue> values)
	{
		array<ref GC_LobbyParameterValue> previousValues = {};
		if (Replication.IsServer() && GetManager() == this && !m_bShutdown && EnsureParameterCatalog())
		{
			foreach (GC_LobbyParameterValue previous : m_ParameterCatalog.GetValues())
				previousValues.Insert(previous);
		}
		if (!super.TryApplyScenarioParameters(playerId, baseRevision, values))
			return false;
		GC_ApplyParameterBudgetChanges(previousValues);
		array<string> events = {};
		foreach (GC_LobbyParameterValue oldValue : previousValues)
		{
			int index = oldValue.GetDefinitionIndex();
			GC_LobbyParameterValue current = m_ParameterCatalog.FindValue(index);
			if (GC_LobbyParameterCatalog.AreValuesEqual(oldValue, current))
				continue;

			GC_LobbyParameterDefinition definition = m_ParameterCatalog.FindDefinition(index);
			GC_LobbyParameterValue copy = new GC_LobbyParameterValue();
			copy.CopyFrom(current);
			m_OnParameterCommitted.Invoke(definition, oldValue, copy, playerId);
			if (definition.m_OnChangeScript && GC_HasFrameworkSource(m_MissionRuleEngine))
			{
				bool result;
				GC_RunFrameworkScript(m_MissionRuleEngine, definition.m_OnChangeScript, result);
			}
			if (!definition.m_sOnChangeEvent.IsEmpty() && !events.Contains(definition.m_sOnChangeEvent))
				events.Insert(definition.m_sOnChangeEvent);
		}
		foreach (string eventName : events)
		{
			if (!GC_HasFrameworkSource(m_MissionRuleEngine))
				break;

			// Use the same queued Check now operation as an authored event action.
			GC_EventControlAction check = new GC_EventControlAction();
			check.m_sEventName = eventName;
			check.m_iOperation = 3;
			m_MissionRuleEngine.QueueFrameworkAction(check.BuildAction());
		}
		return true;
	}

	//------------------------------------------------------------------------------------------------
	override protected void Shutdown()
	{
		GetGame().GetCallqueue().Remove(GC_TickParameters);
		super.Shutdown();
	}

	//------------------------------------------------------------------------------------------------
	protected void GC_AnnounceParameters(string message)
	{
		if (!Replication.IsServer() || GetManager() != this || m_bShutdown)
			return;

		// Include the affected COs even when the notice announces that editing just closed.
		set<int> commanders = new set<int>();
		foreach (GC_LobbyParameterDefinition definition : m_ParameterCatalog.GetDefinitions())
		{
			if (definition.IsAdminOnly())
				continue;

			int commanderId = GetFactionCommanderPlayerId(definition.GetOwnerFactionKey());
			if (commanderId > 0)
				commanders.Insert(commanderId);
		}

		PlayerManager players = GetGame().GetPlayerManager();
		array<int> connected = {};
		players.GetPlayers(connected);
		foreach (int playerId : connected)
		{
			GC_LobbyPlayerController controller = GC_LobbyPlayerController.Cast(players.GetPlayerController(playerId));
			if (controller && (commanders.Contains(playerId) || GC_AdminSession.HasAccess(controller)))
				controller.GC_SendParameterNotice(message);
		}
	}

	//------------------------------------------------------------------------------------------------
	protected void GC_OnParameterPhaseChanged(SCR_EGameModeState phase)
	{
		if (m_eGC_ParameterPhase == phase)
			return;
		m_eGC_ParameterPhase = phase;
		GetGame().GetCallqueue().Remove(GC_TickParameters);
		if (!EnsureParameterCatalog() || !m_ParameterCatalog.HasFactionDefinitions())
			return;
		if (phase == SCR_EGameModeState.BRIEFING)
		{
			m_bGC_ParameterWarningSent = false;
			m_bGC_ParameterLockSent = false;
			GC_AnnounceParameters(string.Format("COs have %1 seconds to set their side's parameters.", GC_GetParameterLockRemaining()));
			GetGame().GetCallqueue().CallLater(GC_TickParameters, 1000, true);
		}
		else if (phase == SCR_EGameModeState.GAME)
		{
			if (!m_bGC_ParameterLockSent)
				GC_AnnounceParameters("Parameters locked. Only admins can make changes.");
			m_bGC_ParameterLockSent = true;
			if (!EnsureParameterCatalog())
				return;
			foreach (GC_LobbyParameterValue value : m_ParameterCatalog.GetValues())
			{
				GC_LobbyParameterDefinition definition = m_ParameterCatalog.FindDefinition(value.GetDefinitionIndex());
				if (definition.GetEffect() == GC_ELobbyParameterEffect.RESPAWN_BUDGET)
					GC_SetFactionRespawnTickets(definition.GetOwnerFactionKey(), value.GetIntValue());
			}
			m_mGC_LastParameterWave.Clear();
			GetGame().GetCallqueue().CallLater(GC_TickParameters, 1000, true);
		}
	}

	//------------------------------------------------------------------------------------------------
	protected void GC_TickParameters()
	{
		if (!Replication.IsServer() || GetManager() != this || m_bShutdown)
		{
			GetGame().GetCallqueue().Remove(GC_TickParameters);
			return;
		}
		if (GetLobbyPhase() == SCR_EGameModeState.BRIEFING)
		{
			int remaining = GC_GetParameterLockRemaining();
			if (remaining > 0 && remaining <= 30 && !m_bGC_ParameterWarningSent)
			{
				m_bGC_ParameterWarningSent = true;
				GC_AnnounceParameters(string.Format("Parameters lock in %1 seconds. Apply your changes now.", remaining));
			}
			if (remaining == 0 && !m_bGC_ParameterLockSent)
			{
				m_bGC_ParameterLockSent = true;
				GC_AnnounceParameters("Parameters locked. Only admins can make changes.");
				GetGame().GetCallqueue().Remove(GC_TickParameters);
			}
			return;
		}
		if (GetLobbyPhase() != SCR_EGameModeState.GAME || !m_ParameterCatalog)
			return;
		int elapsed = GetPhaseElapsedSeconds();
		foreach (GC_LobbyParameterValue value : m_ParameterCatalog.GetValues())
		{
			GC_LobbyParameterDefinition definition = m_ParameterCatalog.FindDefinition(value.GetDefinitionIndex());
			if (definition.GetEffect() != GC_ELobbyParameterEffect.RESPAWN_INTERVAL || value.GetIntValue() <= 0)
				continue;
			string factionKey = definition.GetOwnerFactionKey();
			int previous = m_mGC_LastParameterWave.Get(factionKey);
			if (elapsed - previous < value.GetIntValue() * 60)
				continue;
			if (GC_QueueFactionRespawns(factionKey))
				m_mGC_LastParameterWave.Set(factionKey, elapsed);
		}
	}

	//------------------------------------------------------------------------------------------------
	//! During play, apply the configured budget delta to current tickets.
	//! Reductions clamp at zero; later increases grant their full delta.
	protected void GC_ApplyParameterBudgetChanges(array<ref GC_LobbyParameterValue> values)
	{
		if (GetLobbyPhase() != SCR_EGameModeState.GAME)
			return;
		foreach (GC_LobbyParameterValue value : values)
		{
			GC_LobbyParameterDefinition definition = m_ParameterCatalog.FindDefinition(value.GetDefinitionIndex());
			GC_LobbyParameterValue current = m_ParameterCatalog.FindValue(value.GetDefinitionIndex());
			if (definition.GetEffect() != GC_ELobbyParameterEffect.RESPAWN_BUDGET || !current)
				continue;
			int difference = current.GetIntValue() - value.GetIntValue();
			if (difference == 0)
				continue;
			string factionKey = definition.GetOwnerFactionKey();
			int remaining = GC_GetFactionRespawnTickets(factionKey);
			if (difference > 0)
				remaining = Math.Min(remaining, int.MAX - difference);
			GC_SetFactionRespawnTickets(factionKey, Math.Max(0, remaining + difference));
		}
	}
}

modded class GC_LobbyPlayerController
{
	void GC_SendParameterNotice(string message)
	{
		if (Replication.IsServer() && GC_LobbyManager.GetManager())
			Rpc(RpcDo_GC_ParameterNotice, message);
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Owner)]
	protected void RpcDo_GC_ParameterNotice(string message)
	{
		if (GetGame().GetPlayerController() != this || !GC_LobbyManager.GetManager())
			return;

		SCR_ChatPanelManager chat = SCR_ChatPanelManager.GetInstance();
		if (chat)
			chat.GC_ShowLobbyNotice("PARAMETERS", message, "settings");
	}
}
