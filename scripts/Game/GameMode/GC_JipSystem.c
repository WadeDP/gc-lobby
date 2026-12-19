enum GC_EJipMode
{
	MANUAL,
	AUTO,
	DISABLED
}

//! Server-side eligibility for a late connection's first deployment.
class GC_JipPlayer
{
	int m_iSlot = -1;
	WorldTimestamp m_Deadline;
	bool m_bConsumed;
	bool m_bPending;
	bool m_bSubmitted;
	bool m_bAutoAttempted;
	RplId m_Character = RplId.Invalid();
	GC_EJipMode m_eOfferedMode;
	int m_iOffer;

	bool m_bExpiryQueued;

	void Expire(GC_JipSystem system, int playerId)
	{
		m_bExpiryQueued = false;
		if (system)
			system.Refresh(playerId);
	}
}

class GC_JipSystem
{
	static const int WINDOW_SECONDS = 60;
	static const int INITIAL_DEPLOYMENT_SECONDS = 120;
	static const float MIN_TARGET_DISTANCE_SQ = 30 * 30;
	protected GC_LobbyGameMode m_Mode;
	protected ref map<int, ref GC_JipPlayer> m_mArrivals = new map<int, ref GC_JipPlayer>();
	protected ref map<int, GC_JipPlayer> m_mOffers = new map<int, GC_JipPlayer>();
	protected int m_iNextOffer;

	//------------------------------------------------------------------------------------------------
	static bool IsValidMode(int mode)
	{
		return mode == GC_EJipMode.MANUAL || mode == GC_EJipMode.AUTO || mode == GC_EJipMode.DISABLED;
	}

	//------------------------------------------------------------------------------------------------
	void Start(GC_LobbyGameMode mode)
	{
		m_Mode = mode;
	}

	//------------------------------------------------------------------------------------------------
	void Stop()
	{
		GetGame().GetCallqueue().Remove(WindowChanged);
		foreach (int id, GC_JipPlayer offer : m_mOffers)
			GetGame().GetCallqueue().Remove(offer.Expire);
		m_mOffers.Clear();
		m_mArrivals.Clear();
		m_Mode = null;
	}

	//------------------------------------------------------------------------------------------------
	protected bool IsActive()
	{
		return Replication.IsServer() && m_Mode && GC_LobbyGameMode.GetGameMode() == m_Mode;
	}

	//------------------------------------------------------------------------------------------------
	//! Only the server connection event can open a new opportunity.
	void Connected(int playerId)
	{
		if (!IsActive() || m_Mode.GetState() != SCR_EGameModeState.GAME || playerId <= 0 || m_mArrivals.Contains(playerId))
			return;

		m_mArrivals.Set(playerId, new GC_JipPlayer());
	}

	//------------------------------------------------------------------------------------------------
	//! Bind before catch-up, even if the offer window is not open yet.
	void OnMatchClaim(GC_Slot slot)
	{
		if (!IsActive() || !slot || m_Mode.GetState() != SCR_EGameModeState.GAME)
			return;
		GC_JipPlayer record = m_mArrivals.Get(slot.GetPlayerId());
		if (!record || record.m_bConsumed)
			return;

		if (record.m_iSlot >= 0 || slot.IsKIA() || m_Mode.GetElapsedTime() < Math.Min(INITIAL_DEPLOYMENT_SECONDS, m_Mode.GetJipOpenSeconds()))
		{
			EndDeployment(slot.GetPlayerId());
			return;
		}
		record.m_iSlot = slot.GetID();
	}

	//------------------------------------------------------------------------------------------------
	void EndDeployment(int playerId)
	{
		GC_JipPlayer record = m_mArrivals.Get(playerId);
		if (!record || record.m_bConsumed)
			return;

		record.m_bConsumed = true;
		if (!m_mOffers.Contains(playerId))
			return;
		Withdraw(playerId);
		GC_LobbyPlayerController owner = GC_LobbyPlayerController.Cast(GetGame().GetPlayerManager().GetPlayerController(playerId));
		if (owner)
			owner.GC_SendJipMessage(string.Empty);
	}

	//------------------------------------------------------------------------------------------------
	void Disconnected(int playerId)
	{
		Withdraw(playerId);
		m_mArrivals.Remove(playerId);
	}

	//------------------------------------------------------------------------------------------------
	protected void Withdraw(int playerId)
	{
		GC_JipPlayer record = m_mOffers.Get(playerId);
		if (record)
			GetGame().GetCallqueue().Remove(record.Expire);
		if (record && record.m_bPending)
		{
			// A submitted move must not be replayed when the window reopens.
			if (record.m_bSubmitted)
				record.m_bConsumed = true;
			else if (!record.m_bConsumed)
				record.m_Deadline = OfferDeadline();
			record.m_bPending = false;
			Audit(playerId, record, "interrupted");
		}
		m_mOffers.Remove(playerId);
	}

	//------------------------------------------------------------------------------------------------
	protected bool WindowOpen()
	{
		return IsActive() && m_Mode.GetState() == SCR_EGameModeState.GAME
			&& m_Mode.GetJipMode() != GC_EJipMode.DISABLED
			&& m_Mode.GetElapsedTime() >= m_Mode.GetJipOpenSeconds()
			&& (m_Mode.GetJipDenySeconds() <= 0 || m_Mode.GetElapsedTime() < m_Mode.GetJipDenySeconds());
	}

	//------------------------------------------------------------------------------------------------
	protected WorldTimestamp Now()
	{
		ChimeraWorld world = GetGame().GetWorld();
		return world.GetServerTimestamp();
	}

	//------------------------------------------------------------------------------------------------
	protected WorldTimestamp OfferDeadline()
	{
		float seconds = WINDOW_SECONDS;
		if (m_Mode.GetJipDenySeconds() > 0)
			seconds = Math.Clamp(m_Mode.GetJipDenySeconds() - m_Mode.GetElapsedTime(), 0, WINDOW_SECONDS);
		return Now().PlusSeconds(seconds);
	}

	//------------------------------------------------------------------------------------------------
	protected void Audit(int playerId, GC_JipPlayer record, string outcome, int targetId = 0)
	{
		int slotId = -1;
		if (record)
			slotId = record.m_iSlot;
		GC_AdminActionLogger.Log(playerId, "jip", string.Format("slot=%1 mode=%2", slotId, typename.EnumToString(GC_EJipMode, m_Mode.GetJipMode())), outcome, targetId);
	}

	//------------------------------------------------------------------------------------------------
	protected ChimeraCharacter LivingCharacter(int playerId)
	{
		PlayerManager players = GetGame().GetPlayerManager();
		if (!players.IsPlayerConnected(playerId))
			return null;
		ChimeraCharacter character = ChimeraCharacter.Cast(players.GetPlayerControlledEntity(playerId));
		if (!character || character.FindComponent(GC_LobbySpectatorBodyComponent))
			return null;
		CharacterControllerComponent controller = character.GetCharacterController();
		if (!controller || controller.IsDead() || controller.IsUnconscious())
			return null;
		return character;
	}

	//------------------------------------------------------------------------------------------------
	protected GC_JipPlayer Current(int playerId, ChimeraCharacter character)
	{
		GC_LobbyManager manager = GC_LobbyManager.GetManager();
		if (!manager || !character || !WindowOpen())
			return null;
		GC_JipPlayer record = m_mArrivals.Get(playerId);
		if (!record || record.m_iSlot < 0 || (record.m_Character.IsValid() && record.m_Character != Replication.FindItemId(character)))
			return null;
		GC_Slot slot = manager.GetSlotByPlayerId(playerId);
		if (!slot || slot.GetID() != record.m_iSlot || slot.IsKIA() || slot.GetEntity() != character || !slot.GetGroup() || !slot.GetGroup().GetFaction()
			|| !m_Mode.IsJipFactionAllowed(slot.GetGroup().GetFaction().GetFactionKey()))
			return null;
		string identity = SCR_PlayerIdentityUtils.GetPlayerIdentityId(playerId);
		if (identity.IsEmpty() || identity != slot.GetUUID())
			return null;
		return record;
	}

	//------------------------------------------------------------------------------------------------
	protected void Offer(GC_LobbyPlayerController controller, GC_JipPlayer record, string message)
	{
		int playerId = controller.GetPlayerId();
		if (!record.m_Deadline)
			record.m_Deadline = OfferDeadline();
		record.m_Character = Replication.FindItemId(controller.GetControlledEntity());
		record.m_eOfferedMode = m_Mode.GetJipMode();
		record.m_iOffer = ++m_iNextOffer;
		m_mOffers.Set(playerId, record);
		ScheduleExpiry(playerId, record);
		bool automatic = record.m_eOfferedMode == GC_EJipMode.AUTO && !record.m_bAutoAttempted;
		controller.GC_SendJipOffer(message, record.m_Character, automatic, record.m_Deadline, record.m_iOffer);
	}

	//------------------------------------------------------------------------------------------------
	protected void ScheduleExpiry(int playerId, GC_JipPlayer record)
	{
		GetGame().GetCallqueue().Remove(record.Expire);
		record.m_bExpiryQueued = true;
		int delay = Math.Max(1, Math.Ceil(record.m_Deadline.DiffSeconds(Now()) * 1000));
		GetGame().GetCallqueue().CallLater(record.Expire, delay, false, this, playerId);
	}

	//------------------------------------------------------------------------------------------------
	//! Only window transitions and policy changes need to revisit other players.
	void WindowChanged()
	{
		GetGame().GetCallqueue().Remove(WindowChanged);
		if (!IsActive())
			return;
		if (!WindowOpen())
		{
			for (int i = m_mOffers.Count() - 1; i >= 0; i--)
			{
				int id = m_mOffers.GetKey(i);
				GC_LobbyPlayerController owner = GC_LobbyPlayerController.Cast(GetGame().GetPlayerManager().GetPlayerController(id));
				Withdraw(id);
				if (owner)
					owner.GC_SendJipMessage("");
			}
		}
		if (m_Mode.GetState() != SCR_EGameModeState.GAME || m_Mode.GetJipMode() == GC_EJipMode.DISABLED)
			return;
		float elapsed = m_Mode.GetElapsedTime();
		int deadline = m_Mode.GetJipDenySeconds();
		if (deadline > 0 && elapsed >= deadline)
			return;
		if (elapsed < m_Mode.GetJipOpenSeconds())
			deadline = m_Mode.GetJipOpenSeconds();
		if (deadline > elapsed)
			GetGame().GetCallqueue().CallLater(WindowChanged, Math.Max(1, Math.Ceil((deadline - elapsed) * 1000)));
		if (!WindowOpen())
			return;
		GC_LobbyManager manager = GC_LobbyManager.GetManager();
		if (manager)
		{
			foreach (GC_Slot slot : manager.GetSlots())
			{
				if (slot && slot.GetPlayerId() > 0)
					Refresh(slot.GetPlayerId());
			}
		}
	}

	//------------------------------------------------------------------------------------------------
	void Refresh(int playerId)
	{
		if (!IsActive() || (!WindowOpen() && !m_mOffers.Contains(playerId)))
			return;
		PlayerManager players = GetGame().GetPlayerManager();
		GC_LobbyPlayerController controller = GC_LobbyPlayerController.Cast(players.GetPlayerController(playerId));
		if (!controller)
			return;
		GC_JipPlayer previous = m_mOffers.Get(playerId);
		ChimeraCharacter character = LivingCharacter(playerId);
		GC_JipPlayer record = Current(playerId, character);
		if (previous && previous != record)
		{
			Withdraw(playerId);
			controller.GC_SendJipMessage(string.Empty);
			previous = null;
		}
		if (!record || record.m_bConsumed || record.m_bPending || !Replication.FindItemId(character).IsValid())
			return;
		if (record.m_Deadline && Now().GreaterEqual(record.m_Deadline))
		{
			record.m_bConsumed = true;
			if (previous)
			{
				m_mOffers.Remove(playerId);
				controller.GC_SendJipMessage("#GC-Jip_Expired");
				Audit(playerId, record, "expired");
			}
			return;
		}
		if (!previous || previous.m_eOfferedMode != m_Mode.GetJipMode())
			Offer(controller, record, "#GC-Jip_Offer");
		else if (!record.m_bExpiryQueued)
			ScheduleExpiry(playerId, record);
	}

	//------------------------------------------------------------------------------------------------
	//! The client can only echo the offer number. Re-query the slot, account and body on authority.
	void Request(GC_LobbyPlayerController controller, int offer)
	{
		if (!IsActive() || !controller)
			return;
		int playerId = controller.GetPlayerId();
		if (GetGame().GetPlayerManager().GetPlayerController(playerId) != controller)
			return;
		GC_JipPlayer record = m_mOffers.Get(playerId);
		ChimeraCharacter character = LivingCharacter(playerId);
		if (!record || record.m_iOffer != offer || record.m_bConsumed || record != Current(playerId, character)
			|| record.m_Character != Replication.FindItemId(character) || record.m_eOfferedMode != m_Mode.GetJipMode()
			|| (!record.m_bPending && Now().GreaterEqual(record.m_Deadline)))
		{
			Audit(playerId, record, "rejected");
			if (!record || record.m_iOffer == offer)
				controller.GC_SendJipMessage("#GC-Jip_Unavailable");
			return;
		}
		if (record.m_bPending)
		{
			Audit(playerId, record, "already-pending");
			return;
		}

		GetGame().GetCallqueue().Remove(record.Expire);
		record.m_bPending = true;
		record.m_bSubmitted = false;
		record.m_bAutoAttempted = true;
		if (character.GetRootParent() != character || CompartmentAccessComponent.GetVehicleIn(character))
		{
			CompleteMove(controller, record.m_Character, "#GC-Jip_LeaveVehicle");
			return;
		}
		SCR_AIGroup group = PlayerSquad(playerId);
		if (!group)
		{
			CompleteMove(controller, record.m_Character, "#GC-Jip_NoTarget");
			return;
		}

		// Keep the native roster intact. Give the leader first refusal, then use squad order.
		array<int> candidates = {};
		int leader = group.GetLeaderID();
		if (leader > 0 && leader != playerId && group.GetPlayerIDs().Contains(leader))
			candidates.Insert(leader);
		foreach (int member : group.GetPlayerIDs())
		{
			if (member > 0 && member != playerId && member != leader)
				candidates.Insert(member);
		}

		string failure = "#GC-Jip_NoTarget";
		set<IEntity> checkedVehicles = new set<IEntity>();
		foreach (int candidate : candidates)
		{
			ChimeraCharacter target = LivingCharacter(candidate);
			if (!target)
				continue;
			if (!IsDistant(character, target))
			{
				if (failure == "#GC-Jip_NoTarget")
					failure = "#GC-Jip_TooClose";
				continue;
			}

			IEntity vehicle = CompartmentAccessComponent.GetVehicleIn(target);
			if (vehicle)
			{
				if (checkedVehicles.Contains(vehicle))
					continue;
				checkedVehicles.Insert(vehicle);
				string error = controller.GC_BeginJipVehicle(character, target, vehicle);
				if (!error.IsEmpty())
				{
					failure = error;
					continue;
				}
				Audit(playerId, record, "vehicle-requested", candidate);
				return;
			}

			vector destination;
			if (!FindBehindDestination(character, target, destination))
			{
				failure = "#GC-Jip_NoLanding";
				continue;
			}
			Audit(playerId, record, "on-foot-requested", candidate);
			record.m_bSubmitted = true;
			controller.GC_DispatchJip(record.m_Character, destination, target.GetCharacterController().GetStance());
			return;
		}
		CompleteMove(controller, record.m_Character, failure);
	}

	//------------------------------------------------------------------------------------------------
	//! Keep the landing on the target's rear axis; never accept a sideways/front fallback.
	static bool FindBehindDestination(ChimeraCharacter character, ChimeraCharacter target, out vector destination)
	{
		BaseWorld world = character.GetWorld();
		vector origin = target.GetOrigin();
		if (Math.AbsFloat(origin[1] - world.GetSurfaceY(origin[0], origin[2])) > 3)
			return false;
		vector transform[4];
		target.GetWorldTransform(transform);
		vector forward = transform[2];
		forward[1] = 0;
		if (forward.LengthSq() < 0.01)
			return false;
		forward.Normalize();
		for (float distance = 3; distance <= 5; distance++)
		{
			vector desired = origin - forward * distance;
			vector floor;
			if (!SCR_EmptyPositionHelper.TryFindNearbyFloorPositionForEntity(world, character, desired, floor)
				|| vector.DistanceSqXZ(floor, desired) > 0.0625
				|| !SCR_Global.IsPositionWithinTerrainBounds(floor)
				|| Math.AbsFloat(floor[1] - world.GetSurfaceY(floor[0], floor[2])) > 1
				|| floor[1] < world.GetOceanHeight(floor[0], floor[2]))
				continue;
			destination = floor;
			return true;
		}
		return false;
	}

	//------------------------------------------------------------------------------------------------
	protected SCR_AIGroup PlayerSquad(int playerId)
	{
		SCR_GroupsManagerComponent groups = SCR_GroupsManagerComponent.GetInstance();
		if (!groups)
			return null;
		SCR_AIGroup group = groups.GetPlayerGroup(playerId);
		if (!group || !group.GetPlayerIDs().Contains(playerId))
			return null;
		return group;
	}

	//------------------------------------------------------------------------------------------------
	protected bool IsDistant(IEntity character, IEntity target)
	{
		return vector.DistanceSq(character.GetOrigin(), target.GetOrigin()) > MIN_TARGET_DISTANCE_SQ;
	}

	//------------------------------------------------------------------------------------------------
	bool ValidateVehicleMove(GC_LobbyPlayerController controller, IEntity character, IEntity target, IEntity vehicle)
	{
		if (!IsActive() || !WindowOpen() || !controller || !character || !target || !vehicle)
			return false;
		int playerId = controller.GetPlayerId();
		GC_JipPlayer record = m_mOffers.Get(playerId);
		// Revalidate the chosen passenger after streaming, even if a different leader is now available.
		SCR_AIGroup group = PlayerSquad(playerId);
		int targetId = GetGame().GetPlayerManager().GetPlayerIdFromControlledEntity(target);
		return group && targetId > 0 && targetId != playerId && group.GetPlayerIDs().Contains(targetId)
			&& LivingCharacter(targetId) == target && IsDistant(character, target)
			&& record && record.m_bPending && record == Current(playerId, LivingCharacter(playerId))
			&& GetGame().GetPlayerManager().GetPlayerController(playerId) == controller
			&& controller.GetControlledEntity() == character && record.m_Character == Replication.FindItemId(character)
			&& character.GetRootParent() == character
			&& !CompartmentAccessComponent.GetVehicleIn(character)
			&& CompartmentAccessComponent.GetVehicleIn(target) == vehicle;
	}

	//------------------------------------------------------------------------------------------------
	void SeatSubmitted(GC_LobbyPlayerController controller)
	{
		GC_JipPlayer record = m_mOffers.Get(controller.GetPlayerId());
		if (record && record.m_bPending)
			record.m_bSubmitted = true;
	}

	//------------------------------------------------------------------------------------------------
	void CompleteMove(GC_LobbyPlayerController controller, RplId character, string message)
	{
		if (!IsActive() || !controller)
			return;
		int playerId = controller.GetPlayerId();
		GC_JipPlayer record = m_mOffers.Get(playerId);
		if (!record || !record.m_bPending || record.m_Character != character
			|| GetGame().GetPlayerManager().GetPlayerController(playerId) != controller)
			return;
		record.m_bPending = false;
		string outcome = message;
		outcome.Replace("#GC-Jip_", "");
		Audit(playerId, record, outcome);
		if (message == "#GC-Jip_Arrived" || message == "#GC-Jip_Unverified")
			record.m_bConsumed = true;
		else
			record.m_Deadline = OfferDeadline();

		m_mOffers.Remove(playerId);
		if (record != Current(playerId, LivingCharacter(playerId)))
			return;
		if (record.m_bConsumed)
			controller.GC_SendJipMessage(message);
		else
			Offer(controller, record, message);
	}
}
