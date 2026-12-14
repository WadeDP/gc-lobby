//! Voice and replication use the controlled body, not just the local camera.
modded class GC_LobbyPlayerController
{
	protected float m_fGC_NextBodyFollowRequest;

	//------------------------------------------------------------------------------------------------
	void GC_StartSpectatorBodyFollow()
	{
		GC_StopSpectatorBodyFollow();
		GetGame().GetCallqueue().CallLater(GC_UpdateSpectatorBodyPosition, 250, true);
	}

	//------------------------------------------------------------------------------------------------
	void GC_StopSpectatorBodyFollow()
	{
		GetGame().GetCallqueue().Remove(GC_UpdateSpectatorBodyPosition);
		GC_LobbyPlayerController.Cast(this).GC_CancelSpectatorPlayerJump();
	}

	//------------------------------------------------------------------------------------------------
	protected void GC_UpdateSpectatorBodyPosition()
	{
		IEntity body = GetControlledEntity();
		if (!GC_LobbyPlayerController.Cast(this).GC_CanJumpSpectatorCamera() || !body || !body.FindComponent(GC_LobbySpectatorBodyComponent))
			return;
		int teammate;
		if (GC_LobbyManager.GetManager().SpectatesTeammatesOnly())
			teammate = GC_LobbyPlayerController.Cast(this).GC_UpdateTeammateCamera();
		vector position = m_SpectatorCamera.GetOrigin();
		if (teammate > 0 && m_SpectatorCamera.GetTarget())
			position = m_SpectatorCamera.GetTarget().GetOrigin() + "0 1.6 0";
		// During streaming the camera stays at the casualty. Ask the server to
		// bring the listener to the requested teammate even if the camera is still.
		bool streaming = teammate > 0 && !m_SpectatorCamera.GetTarget();
		if (!streaming && vector.DistanceSq(body.GetOrigin(), position) <= 4)
			return;
		Rpc(GC_RpcAskSpectatorBodyPosition, Replication.FindItemId(body), position, teammate);
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Unreliable, RplRcver.Server)]
	protected void GC_RpcAskSpectatorBodyPosition(RplId bodyId, vector position, int teammate)
	{
		GC_LobbyManager manager = GC_LobbyManager.GetManager();
		IEntity body = GetControlledEntity();
		if (!Replication.IsServer() || !manager || GetLobbyPlayerState() != GC_ELobbyPlayerState.SPECTATOR
			|| !body || Replication.FindItemId(body) != bodyId)
			return;
		GC_LobbySpectatorBodyComponent spectator = GC_LobbySpectatorBodyComponent.Cast(body.FindComponent(GC_LobbySpectatorBodyComponent));
		if (!spectator)
			return;
		SCR_EGameModeState phase = manager.GetLobbyPhase();
		if (phase != SCR_EGameModeState.GAME && phase != SCR_EGameModeState.BRIEFING)
			return;
		if (manager.SpectatesTeammatesOnly())
		{
			if (teammate > 0)
			{
				IEntity target = manager.GetSpectatorTarget(GetPlayerId(), teammate);
				if (!target)
					return;
				position = target.GetOrigin() + "0 1.6 0";
			}
			else
				position = GetSpectatorBodyPosition(manager);
		}
		if (!SCR_Global.IsPositionWithinTerrainBounds(position))
			return;
		float now = GetGame().GetWorld().GetWorldTime();
		if (now < m_fGC_NextBodyFollowRequest)
			return;
		m_fGC_NextBodyFollowRequest = now + 100;
		if (GC_ReserveSpectatorPosition(manager, spectator, position))
			Rpc(GC_RpcDoSpectatorBodyPosition, bodyId, position);
	}

	//------------------------------------------------------------------------------------------------
	//! Keep briefing radio and input isolation on the invisible body. Moving it
	//! brings the owner camera and streaming area to the actual staged character.
	void GC_StageBriefingView(GC_LobbyManager manager)
	{
		IEntity body = GetControlledEntity();
		if (!Replication.IsServer() || !manager || manager != GC_LobbyManager.GetManager()
			|| manager.GetLobbyPhase() != SCR_EGameModeState.BRIEFING || !body)
			return;
		GC_LobbySpectatorBodyComponent spectator = GC_LobbySpectatorBodyComponent.Cast(body.FindComponent(GC_LobbySpectatorBodyComponent));
		if (!spectator)
			return;

		GC_Slot slot = manager.GetSlotByPlayerId(GetPlayerId());
		int slotId = -1;
		vector position = manager.GetOwner().GetOrigin() + Vector(GetPlayerId(), 0, 0);
		if (slot)
		{
			if (!slot.GetEntity() || slot.IsKIA())
				return;
			slotId = slot.GetID();
			position = slot.GetEntity().GetOrigin();
		}
		if (vector.DistanceSq(body.GetOrigin(), position) <= 0.01 || !GC_ReserveSpectatorPosition(manager, spectator, position))
			return;
		Rpc(GC_RpcDoBriefingView, Replication.FindItemId(body), slotId, position);
	}

	//------------------------------------------------------------------------------------------------
	protected bool GC_ReserveSpectatorPosition(GC_LobbyManager manager, GC_LobbySpectatorBodyComponent spectator, inout vector position)
	{
		IEntity body = spectator.GetOwner();
		// Keep the camera exact. Spread only the invisible listeners within
		// the existing two-metre follow tolerance when cameras coincide.
		vector centre = position;
		int attempt;
		while (!manager.IsSpectatorPositionFree(position, body) || !SCR_Global.IsPositionWithinTerrainBounds(position))
		{
			if (++attempt > 144)
				return false;
			float angle = attempt * 2.399963;
			float radius = 0.16 * Math.Sqrt(attempt);
			position = centre + Vector(Math.Sin(angle) * radius, 0, Math.Cos(angle) * radius);
		}
		spectator.ReserveFollowDestination(position);
		return true;
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Owner)]
	protected void GC_RpcDoBriefingView(RplId bodyId, int slotId, vector position)
	{
		GetGame().GetCallqueue().Remove(GC_ApplyBriefingView);
		GC_ApplyBriefingView(bodyId, slotId, position, 20);
	}

	//------------------------------------------------------------------------------------------------
	protected void GC_ApplyBriefingView(RplId bodyId, int slotId, vector position, int retries)
	{
		GC_LobbyManager manager = GC_LobbyManager.GetManager();
		if (!manager || GetGame().GetPlayerController() != this || GC_LobbyPhase.IsAtOrAfter(manager.GetLobbyPhase(), SCR_EGameModeState.GAME))
			return;

		// The owner RPC can arrive before the new phase, roster or possession on join.
		GC_Slot slot = manager.GetSlotByPlayerId(GetPlayerId());
		IEntity body = GetControlledEntity();
		if (manager.GetLobbyPhase() == SCR_EGameModeState.BRIEFING && body && Replication.FindItemId(body) == bodyId
			&& body.FindComponent(GC_LobbySpectatorBodyComponent) && ((!slot && slotId < 0) || (slot && slot.GetID() == slotId)))
		{
			GC_TeleportSpectatorBody(body, position);
			return;
		}
		if (retries > 0)
			GetGame().GetCallqueue().CallLater(GC_ApplyBriefingView, 100, false, bodyId, slotId, position, retries - 1);
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Unreliable, RplRcver.Owner)]
	protected void GC_RpcDoSpectatorBodyPosition(RplId bodyId, vector position)
	{
		IEntity body = GetControlledEntity();
		if (!GC_LobbyPlayerController.Cast(this).GC_CanJumpSpectatorCamera() || !body || !body.FindComponent(GC_LobbySpectatorBodyComponent)
			|| Replication.FindItemId(body) != bodyId)
			return;
		GC_TeleportSpectatorBody(body, position);
	}

	//------------------------------------------------------------------------------------------------
	protected void GC_TeleportSpectatorBody(IEntity body, vector position)
	{
		BaseGameEntity spectatorBody = BaseGameEntity.Cast(body);
		if (!spectatorBody)
			return;
		// Move only the body; the player helper also fades and resets the camera.
		vector transform[4];
		body.GetTransform(transform);
		transform[3] = position;
		spectatorBody.Teleport(transform);
	}
}
