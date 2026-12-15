//! The native server admin list authorizes login; subsequent actions use native roles.
class GC_AutoAdmin
{
	//------------------------------------------------------------------------------------------------
	//! Called only after the engine has authenticated the joining player.
	static void OnPlayerAuditSuccess(GC_AdminSession owner, int playerId)
	{
		if (!Replication.IsServer() || !owner || GC_AdminSession.GetManager() != owner)
			return;

		if (playerId <= 0)
			return;

		BackendApi backend = GetGame().GetBackendApi();
		if (!backend)
		{
			GC_AdminActionLogger.Log(playerId, "auto-admin", "server-config game.admins", "rejected-unresolved-identity");
			return;
		}
		// The audited player ID is the input to the engine's configured-admin lookup.
		// The separate identity string can still be empty during this callback.
		if (!backend.IsListedServerAdmin(playerId))
		{
			GC_AdminActionLogger.Log(playerId, "auto-admin", "server-config game.admins", "not-listed");
			return;
		}
		PlayerManager players = GetGame().GetPlayerManager();
		if (players.HasPlayerRole(playerId, EPlayerRole.ADMINISTRATOR))
		{
			owner.GC_ObserveAdminLogin(playerId, "server-config");
			return;
		}

		string outcome = "rejected-native-role";
		if (players.GivePlayerRole(playerId, EPlayerRole.ADMINISTRATOR))
		{
			outcome = "native-role-granted";
			owner.GC_ObserveAdminLogin(playerId, "server-config");
		}
		GC_AdminActionLogger.Log(playerId, "auto-admin", "server-config game.admins", outcome);
	}
}
