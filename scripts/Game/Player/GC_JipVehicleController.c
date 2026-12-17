modded class GC_LobbyPlayerController
{
	protected ref GC_JipVehicleMove m_GC_JipVehicleMove;
	protected int m_iGC_JipVehicleSequence;
	protected int m_iGC_JipSeatSequence;
	protected RplId m_GC_JipSeatCharacter;
	protected RplId m_GC_JipSeatVehicle;
	protected RplId m_GC_JipSeatOwner;
	protected int m_iGC_JipSeatId;
	protected int m_iGC_JipSeatChecks;
	protected bool m_bGC_JipSeatExecuted;

	//------------------------------------------------------------------------------------------------
	string GC_BeginJipVehicle(ChimeraCharacter character, IEntity target, IEntity vehicle)
	{
		GC_LobbyGameMode mode = GC_LobbyGameMode.GetGameMode();
		if (!Replication.IsServer() || !mode || !mode.GetJip())
			return "#GC-Jip_Unavailable";
		if (m_GC_JipVehicleMove)
			m_GC_JipVehicleMove.Stop();
		m_GC_JipVehicleMove = new GC_JipVehicleMove();
		string result = m_GC_JipVehicleMove.Start(this, character, target, vehicle, ++m_iGC_JipVehicleSequence);
		if (!result.IsEmpty())
			m_GC_JipVehicleMove = null;
		return result;
	}

	//------------------------------------------------------------------------------------------------
	void GC_PrepareJipSeat(int sequence, RplId character, RplId vehicle, RplId owner, int seatId)
	{
		if (!Replication.IsServer())
			return;
		if (GetGame().GetPlayerController() == this)
			GC_RpcPrepareJipSeat(sequence, character, vehicle, owner, seatId);
		else
			Rpc(GC_RpcPrepareJipSeat, sequence, character, vehicle, owner, seatId);
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Owner)]
	protected void GC_RpcPrepareJipSeat(int sequence, RplId character, RplId vehicle, RplId owner, int seatId)
	{
		if (GetGame().GetPlayerController() != this || !GC_LobbyGameMode.GetGameMode())
			return;
		m_iGC_JipSeatSequence = sequence;
		m_GC_JipSeatCharacter = character;
		m_GC_JipSeatVehicle = vehicle;
		m_GC_JipSeatOwner = owner;
		m_iGC_JipSeatId = seatId;
		m_iGC_JipSeatChecks = 0;
		m_bGC_JipSeatExecuted = false;
		GetGame().GetCallqueue().Remove(GC_WaitForJipSeat);
		GC_WaitForJipSeat();
	}

	//------------------------------------------------------------------------------------------------
	protected BaseCompartmentSlot GC_ResolveJipSeat()
	{
		RplComponent vehicle = RplComponent.Cast(Replication.FindItem(m_GC_JipSeatVehicle));
		RplComponent owner = RplComponent.Cast(Replication.FindItem(m_GC_JipSeatOwner));
		if (!vehicle || !vehicle.GetEntity() || !owner || !owner.GetEntity())
			return null;

		BaseCompartmentManagerComponent manager = BaseCompartmentManagerComponent.Cast(owner.GetEntity().FindComponent(BaseCompartmentManagerComponent));
		if (!manager)
			return null;
		BaseCompartmentSlot seat = manager.FindCompartment(m_iGC_JipSeatId);
		if (!seat || seat.GetOwner() != owner.GetEntity() || !GC_JipVehicleMove.SeatBelongsToVehicle(seat, vehicle.GetEntity()))
			return null;
		return seat;
	}

	//------------------------------------------------------------------------------------------------
	protected void GC_WaitForJipSeat()
	{
		GC_LobbyGameMode mode = GC_LobbyGameMode.GetGameMode();
		if (m_iGC_JipSeatSequence == 0 || !mode || mode.GetState() != SCR_EGameModeState.GAME
			|| GetGame().GetPlayerController() != this)
			return;
		if (GC_ResolveJipSeat())
		{
			if (Replication.IsServer())
				GC_RpcJipSeatReady(m_iGC_JipSeatSequence);
			else
				Rpc(GC_RpcJipSeatReady, m_iGC_JipSeatSequence);
			return;
		}
		if (++m_iGC_JipSeatChecks < 40)
			GetGame().GetCallqueue().CallLater(GC_WaitForJipSeat, 200);
		else
			Rpc(GC_RpcJipSeatRejected, m_iGC_JipSeatSequence);
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void GC_RpcJipSeatReady(int sequence)
	{
		if (Replication.IsServer() && m_GC_JipVehicleMove)
			m_GC_JipVehicleMove.Ready(sequence);
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void GC_RpcJipSeatRejected(int sequence)
	{
		if (Replication.IsServer() && m_GC_JipVehicleMove)
			m_GC_JipVehicleMove.Rejected(sequence);
	}

	//------------------------------------------------------------------------------------------------
	void GC_ExecuteJipSeat(int sequence)
	{
		if (!Replication.IsServer())
			return;
		if (GetGame().GetPlayerController() == this)
			GC_RpcExecuteJipSeat(sequence);
		else
			Rpc(GC_RpcExecuteJipSeat, sequence);
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Owner)]
	protected void GC_RpcExecuteJipSeat(int sequence)
	{
		if (sequence != m_iGC_JipSeatSequence || m_bGC_JipSeatExecuted || GetGame().GetPlayerController() != this)
			return;
		m_bGC_JipSeatExecuted = true;
		GC_LobbyGameMode mode = GC_LobbyGameMode.GetGameMode();
		ChimeraCharacter character = ChimeraCharacter.Cast(GetControlledEntity());
		BaseCompartmentSlot seat = GC_ResolveJipSeat();
		if (!mode || mode.GetState() != SCR_EGameModeState.GAME || !character
			|| Replication.FindItemId(character) != m_GC_JipSeatCharacter || !seat
			|| seat.IsOccupied() || !seat.IsCompartmentAccessible() || seat.IsGetInLockedFor(character)
			|| character.GetCharacterController().IsDead() || character.GetCharacterController().IsUnconscious()
			|| character.GetRootParent() != character || CompartmentAccessComponent.GetVehicleIn(character))
		{
			Rpc(GC_RpcJipSeatRejected, sequence);
			return;
		}
		if (!character.GetCompartmentAccessComponent().GetInVehicle(seat.GetOwner(), seat, true, -1, ECloseDoorAfterActions.INVALID, false))
			Rpc(GC_RpcJipSeatRejected, sequence);
	}

	//------------------------------------------------------------------------------------------------
	void GC_CancelJipSeat(int sequence)
	{
		if (!Replication.IsServer())
			return;
		if (GetGame().GetPlayerController() == this)
			GC_RpcCancelJipSeat(sequence);
		else
			Rpc(GC_RpcCancelJipSeat, sequence);
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Owner)]
	protected void GC_RpcCancelJipSeat(int sequence)
	{
		if (sequence != m_iGC_JipSeatSequence)
			return;
		m_iGC_JipSeatSequence = 0;
		GetGame().GetCallqueue().Remove(GC_WaitForJipSeat);
	}

	//------------------------------------------------------------------------------------------------
	void ~GC_LobbyPlayerController()
	{
		if (!GetGame())
			return;
		GetGame().GetCallqueue().Remove(GC_WaitForJipSeat);
		if (m_GC_JipVehicleMove)
			m_GC_JipVehicleMove.Stop();
	}
}
