//! Standalone fixture. No automatic execution or permission overrides.
class GC_TestParameterBool : GC_LobbyBoolParameterDefinition
{
	void GC_TestParameterBool(string key, string owner = "", bool adminOnly = true)
	{
		m_sParameterKey = key;
		m_sOwnerFactionKey = owner;
		m_bAdminOnly = adminOnly;
	}
}

class GC_TestAdminBudget : GC_LobbyIntegerParameterDefinition
{
	void GC_TestAdminBudget()
	{
		m_bAdminOnly = true;
		m_sParameterKey = "tickets";
		m_iStep = 1;
		m_iMaximum = 100;
		m_eEffect = GC_ELobbyParameterEffect.RESPAWN_BUDGET;
	}
}

modded class GC_LobbyManager
{
	//------------------------------------------------------------------------------------------------
	protected bool GC_TestValidPair(GC_LobbyParameterDefinition first, GC_LobbyParameterDefinition second = null)
	{
		GC_LobbyParameterCatalog catalog = new GC_LobbyParameterCatalog();
		catalog.GetDefinitions().Insert(first);
		if (second)
			catalog.GetDefinitions().Insert(second);
		return catalog.Initialize();
	}

	//------------------------------------------------------------------------------------------------
	string GC_TestAdminCatalog()
	{
		GC_TestParameterBool mission = new GC_TestParameterBool("night");
		GC_TestParameterBool west = new GC_TestParameterBool("night", "US", false);
		GC_TestParameterBool east = new GC_TestParameterBool("night", "USSR", false);
		if (!GC_TestValidPair(west, east))
			return "FAIL: faction compatibility (requires US and USSR)";
		if (GC_TestValidPair(mission, west) || GC_TestValidPair(west, mission) || GC_TestValidPair(mission, mission))
			return "FAIL: global key collision";
		if (GC_TestValidPair(new GC_TestParameterBool("")) || GC_TestValidPair(new GC_TestParameterBool("night", "US"))
			|| GC_TestValidPair(new GC_TestAdminBudget()))
			return "FAIL: scope validation";

		GC_LobbyParameterCatalog catalog = new GC_LobbyParameterCatalog();
		catalog.GetDefinitions().Insert(mission);
		if (!catalog.Initialize() || catalog.HasFactionDefinitions())
			return "FAIL: admin-only catalog";
		GC_LobbyParameterValue value = new GC_LobbyParameterValue();
		value.SetBool(0, true);
		array<ref GC_LobbyParameterValue> values = {value};
		if (!catalog.ApplyValues(values))
			return "FAIL: commit";
		array<ref GC_LobbyParameterValue> shared = catalog.ValuesForViewer(null, false);
		array<ref GC_LobbyParameterValue> admin = catalog.ValuesForViewer(null, true);
		array<ref GC_LobbyParameterValue> side = catalog.ValuesForViewer(GetGame().GetFactionManager().GetFactionByKey("US"), false);
		if (shared[0].GetBoolValue() || side[0].GetBoolValue() || !admin[0].GetBoolValue())
			return "FAIL: snapshot privacy";
		if (!catalog.ApplySnapshot(1, shared) || catalog.FindValue(0).GetBoolValue() || catalog.ApplySnapshot(0, admin))
			return "FAIL: logout refresh or stale snapshot";
		return "PASS";
	}

	//------------------------------------------------------------------------------------------------
	//! Run only in a disposable mission with the two documented boolean inputs.
	string GC_TestAdminApply(int playerId, bool expectSuccess)
	{
		GC_LobbyParameterValue rule = GC_ReadAdminParameter("night");
		GC_LobbyParameterValue side = GC_ReadParameter("US", "reserve");
		if (!rule || !side || GC_ReadParameter("", "night") || GC_ReadAdminParameter("reserve"))
			return "FAIL: fixture or read scope";
		int revision = GetScenarioParameterRevision();
		bool initial = rule.GetBoolValue();
		rule.SetBool(rule.GetDefinitionIndex(), !initial);
		side.SetBool(side.GetDefinitionIndex(), !side.GetBoolValue());
		array<ref GC_LobbyParameterValue> mixed = {side, rule};
		array<ref GC_LobbyParameterValue> changes = {rule};
		if (TryApplyScenarioParameters(playerId, revision, mixed) || TryApplyScenarioParameters(playerId, revision - 1, changes)
			|| GetScenarioParameterRevision() != revision || GC_ReadAdminParameter("night").GetBoolValue() != initial
			|| GC_ReadParameter("US", "reserve").GetBoolValue() == side.GetBoolValue())
			return "FAIL: mixed, stale or detached copy";
		if (TryApplyScenarioParameters(playerId, revision, changes) != expectSuccess)
			return "FAIL: authorization";
		if (expectSuccess)
			revision++;
		if (GetScenarioParameterRevision() != revision || (GC_ReadAdminParameter("night").GetBoolValue() != initial) != expectSuccess)
			return "FAIL: authoritative result";
		return "PASS";
	}
}
