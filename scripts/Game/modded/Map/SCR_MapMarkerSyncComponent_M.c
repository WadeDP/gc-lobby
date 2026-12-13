modded class SCR_MapMarkerSyncComponent
{
	// The stock per-controller placement limit evicts the oldest ID first.
	void GC_RestoreOwnedMarker(int markerId)
	{
		if (!m_OwnedMarkers.Contains(markerId))
		{
			m_OwnedMarkers.Insert(markerId);
			m_OwnedMarkers.Sort();
		}
	}

	//------------------------------------------------------------------------------------------------
	// Stock Delete already forwards hovered markers, but its server RPC has
	// only an owner check or a mission-wide allow-everyone switch.
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	override protected void RPC_AskRemoveStaticMarker(int markerID)
	{
		SCR_MapMarkerManagerComponent manager = SCR_MapMarkerManagerComponent.GetInstance();
		if (!GC_LobbyGameMode.GetGameMode() || !manager || manager.GetOwner() != GC_LobbyGameMode.GetGameMode() || !m_bIsDeleteRestricted)
		{
			super.RPC_AskRemoveStaticMarker(markerID);
			return;
		}

		SCR_MapMarkerBase marker = manager.GetStaticMarkerByID(markerID);
		if (!marker)
			marker = manager.GetDisabledMarkerByID(markerID);

		PlayerController controller = PlayerController.Cast(GetOwner());
		int playerId;
		if (controller)
			playerId = controller.GetPlayerId();

		if (marker && playerId > 0 && marker.GetMarkerOwnerID() == playerId)
		{
			super.RPC_AskRemoveStaticMarker(markerID);
			return;
		}

		string target = string.Format("marker=%1", markerID);
		PlayerManager players = GetGame().GetPlayerManager();
		if (playerId <= 0 || !players.IsPlayerConnected(playerId) || players.GetPlayerController(playerId) != controller || !SCR_Global.IsAdmin(playerId))
		{
			GC_AdminActionLogger.Log(playerId, "marker-delete", target, "rejected: not logged in as admin");
			return;
		}

		if (!marker || markerID < 0 || marker.GetMarkerOwnerID() < 0 || !marker.CanBeRemovedByOwner()
			|| (marker.GetType() != SCR_EMapMarkerType.PLACED_CUSTOM && marker.GetType() != SCR_EMapMarkerType.PLACED_MILITARY))
		{
			GC_AdminActionLogger.Log(playerId, "marker-delete", target, "rejected: missing or protected");
			return;
		}

		int ownerId = marker.GetMarkerOwnerID();
		GC_MapPlans.RemoveSharedMarker(manager, marker);
		GC_AdminActionLogger.Log(playerId, "marker-delete", target, "deleted", ownerId);
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	override protected void RPC_AskAddStaticMarker(SCR_MapMarkerBase markerData)
	{
		// Check server phase before the stock handler assigns IDs, evicts an old
		// marker at the limit, or broadcasts a request queued before GAME.
		if (GC_LobbyPhase.ArePlayerMapMarkersLocked())
			return;

		if (GC_LobbyPhase.UsesBriefingLeaderMarkers())
		{
			PlayerController controller = PlayerController.Cast(GetOwner());
			if (!controller || !markerData || markerData.GetType() != SCR_EMapMarkerType.PLACED_CUSTOM
				|| !GC_LobbyPhase.CanPlacePlayerMapMarker(controller.GetPlayerId()))
				return;
		}

		super.RPC_AskAddStaticMarker(markerData);
	}
}
