//! One-shot spectator navigation: authority resolves the target, owner moves only its camera.
modded class GC_LobbyPlayerController
{
	protected int m_iGC_SpectatorJumpRequest;
	protected GC_SpectatorManualCamera m_GC_SpectatorJumpCamera;
	protected int m_iGC_PendingTeammate;
	protected float m_fGC_NextTeammateSearch;

	//------------------------------------------------------------------------------------------------
	bool GC_CanJumpSpectatorCamera()
	{
		return GC_LobbyManager.GetManager() && GetGame().GetPlayerController() == this
			&& GetLobbyPlayerState() == GC_ELobbyPlayerState.SPECTATOR && m_SpectatorCamera
			&& m_bSpectatorPresentationRequested;
	}

	//------------------------------------------------------------------------------------------------
	void GC_CancelSpectatorPlayerJump()
	{
		m_GC_SpectatorJumpCamera = null;
		m_iGC_PendingTeammate = 0;
	}

	//------------------------------------------------------------------------------------------------
	void GC_RequestSpectatorPlayerPosition(int targetPlayerId)
	{
		if (!GC_CanJumpSpectatorCamera() || targetPlayerId < 0)
			return;
		if (targetPlayerId > 0 && !GC_LobbyManager.GetManager().CanSpectatePlayer(GetPlayerId(), targetPlayerId))
			return;
		GC_CancelSpectatorPlayerJump();
		m_iGC_SpectatorJumpRequest++;
		m_GC_SpectatorJumpCamera = m_SpectatorCamera;
		Rpc(GC_RpcAskSpectatorPlayerPosition, targetPlayerId, m_iGC_SpectatorJumpRequest);
	}

	//------------------------------------------------------------------------------------------------
	protected string GC_ResolveSpectatorPlayerPosition(inout int targetPlayerId, out vector position)
	{
		GC_LobbyManager manager = GC_LobbyManager.GetManager();
		if (!Replication.IsServer() || !manager || GetLobbyPlayerState() != GC_ELobbyPlayerState.SPECTATOR)
			return "Spectator camera is unavailable.";
		SCR_EGameModeState phase = manager.GetLobbyPhase();
		if (phase != SCR_EGameModeState.GAME && phase != SCR_EGameModeState.BRIEFING)
			return "Spectator camera is unavailable.";
		if (phase == SCR_EGameModeState.BRIEFING && manager.GetSlotByPlayerId(GetPlayerId()))
			return "Spectator camera is unavailable.";
		PlayerManager players = GetGame().GetPlayerManager();
		if (targetPlayerId == 0)
		{
			if (manager.SpectatesTeammatesOnly() && !manager.GetPlayerFaction(GetPlayerId()))
			{
				position = GetSpectatorBodyPosition(manager);
				return "";
			}
			// The owner's replication bubble can still be at the staging area.
			array<int> candidates = {};
			players.GetPlayers(candidates);
			foreach (int id : candidates)
			{
				if (!manager.GetSpectatorTarget(GetPlayerId(), id))
					continue;
				targetPlayerId = id;
				break;
			}
			if (!targetPlayerId)
			{
				// Match catch-up grants possession one player at a time. A connected
				// player's staged character can already be present before that handoff.
				if (!manager.SpectatesTeammatesOnly())
				{
					foreach (int candidate : candidates)
					{
						if (candidate == GetPlayerId())
							continue;
						GC_Slot stagedSlot = manager.GetSlotByPlayerId(candidate);
						if (!stagedSlot || stagedSlot.IsKIA())
							continue;
						ChimeraCharacter staged = ChimeraCharacter.Cast(stagedSlot.GetEntity());
						if (!staged || !staged.GetCharacterController() || staged.GetCharacterController().IsDead())
							continue;
						targetPlayerId = candidate;
						position = staged.EyePosition() + "0 2 0";
						return "";
					}
				}
				if (manager.SpectatesTeammatesOnly())
					position = GetSpectatorBodyPosition(manager);
				else
					position = manager.GetSpectatorMapCenter();
				return "";
			}
		}
		if (targetPlayerId < 0 || !players.IsPlayerConnected(targetPlayerId))
			return "Player is no longer connected.";
		if (manager.SpectatesTeammatesOnly() && !manager.GetSpectatorTarget(GetPlayerId(), targetPlayerId))
			return "Teammate unavailable.";

		// A dead player's controlled entity is now a spectator body. Use the retained
		// slot character instead; never jump to another spectator's hidden body.
		IEntity target;
		GC_Slot slot = manager.GetSlotByPlayerId(targetPlayerId);
		if (slot && slot.GetState() == GC_SlotState.KIA)
			target = slot.GetEntity();
		else
			target = players.GetPlayerControlledEntity(targetPlayerId);
		SCR_ChimeraCharacter character = SCR_ChimeraCharacter.Cast(target);
		if (!character || character.FindComponent(GC_LobbySpectatorBodyComponent))
			return "Player position is unavailable.";
		// Arrive above the character instead of inside its head or ragdoll.
		position = character.EyePosition() + "0 2 0";
		return "";
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void GC_RpcAskSpectatorPlayerPosition(int targetPlayerId, int requestId)
	{
		vector position;
		bool initial = targetPlayerId == 0;
		string error = GC_ResolveSpectatorPlayerPosition(targetPlayerId, position);
		if (initial && targetPlayerId > 0 && error.IsEmpty())
			position += "0 9 -12";
		Rpc(GC_RpcDoSpectatorPlayerPosition, requestId, targetPlayerId, initial, position, error);
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Owner)]
	protected void GC_RpcDoSpectatorPlayerPosition(int requestId, int targetPlayerId, bool initial, vector position, string error)
	{
		if (!GC_CanJumpSpectatorCamera() || requestId != m_iGC_SpectatorJumpRequest
			|| m_GC_SpectatorJumpCamera != m_SpectatorCamera)
			return;
		m_GC_SpectatorJumpCamera = null;
		m_fGC_NextTeammateSearch = GetWorld().GetWorldTime() + 1500;
		if (!error.IsEmpty())
		{
			if (!initial)
				ShowLocalFrameworkMessage("Spectator", error, true);
			return;
		}
		if (GC_LobbyManager.GetManager().SpectatesTeammatesOnly())
		{
			m_iGC_PendingTeammate = targetPlayerId;
			m_SpectatorCamera.SetFreeMode();
			if (!targetPlayerId)
			{
				m_vSpectatorBodyPosition = position;
				m_SpectatorCamera.SetBodyPosition(position);
			}
			GC_UpdateTeammateCamera();
			return;
		}
		// No entity lookup on the receiving client: moving the camera brings the
		// destination into streaming range, just as in Reforger Lobby's position RPC.
		m_SpectatorCamera.SetFreeMode();
		if (initial)
			m_SpectatorCamera.SetYawPitchRoll("0 -45 0");
		m_SpectatorCamera.SetOrigin(position);
	}

	//------------------------------------------------------------------------------------------------
	//! Stream a distant teammate before attaching. Retry on loss, including faction changes.
	int GC_UpdateTeammateCamera()
	{
		GC_LobbyManager manager = GC_LobbyManager.GetManager();
		if (!manager || (manager.GetLobbyPhase() != SCR_EGameModeState.GAME && manager.GetLobbyPhase() != SCR_EGameModeState.BRIEFING))
			return 0;
		if (!manager.GetPlayerFaction(GetPlayerId()))
		{
			m_iGC_PendingTeammate = 0;
			GC_LobbyPlayerController.Cast(this).GC_SelectSpectatorPlayer(0);
			return 0;
		}
		PlayerManager players = GetGame().GetPlayerManager();
		IEntity target = m_SpectatorCamera.GetTarget();
		if (target)
			return players.GetPlayerIdFromControlledEntity(target);

		if (m_iGC_PendingTeammate > 0)
		{
			target = manager.GetSpectatorTarget(GetPlayerId(), m_iGC_PendingTeammate);
			if (target && m_SpectatorCamera.TrySetMode(GC_ESpectatorCameraMode.SHOULDER, target))
			{
				int attached = m_iGC_PendingTeammate;
				m_iGC_PendingTeammate = 0;
				GC_LobbyPlayerController.Cast(this).GC_SelectSpectatorPlayer(attached);
				return attached;
			}
		}
		if (!m_GC_SpectatorJumpCamera && GetWorld().GetWorldTime() >= m_fGC_NextTeammateSearch)
		{
			GC_LobbyPlayerController.Cast(this).GC_SelectSpectatorPlayer(0);
			GC_RequestSpectatorPlayerPosition(0);
		}
		return m_iGC_PendingTeammate;
	}
}
