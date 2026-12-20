//! Offline only. The native driving assists require entering an actual pilot
//! compartment. Move its attachment to the chosen seat for this session.
class GC_LocalSeatDrive
{
	protected ChimeraCharacter m_Driver;
	protected BaseCompartmentSlot m_Source;
	protected PilotCompartmentSlot m_Pilot;
	protected IEntity m_Owner;
	protected string m_Bone;
	protected vector m_Transform[4];
	protected TurretControllerComponent m_Turret;
	protected ETurretContextID m_Contexts;
	protected float m_fDeadline;
	protected bool m_bReserved;

	bool Begin(ChimeraCharacter body, CarControllerComponent car)
	{
		CompartmentAccessComponent access = body.GetCompartmentAccessComponent();
		BaseCompartmentSlot seat = access.GetCompartment();
		PilotCompartmentSlot pilot = car.GetPilotCompartmentSlot();
		if (!seat || seat.GetType() == ECompartmentType.PILOT || seat.IsReserved() || pilot.IsReserved()
			|| !pilot.IsCompartmentAccessible() || pilot.IsGetInLockedFor(body) || pilot.GetAttachedTurret())
			return false;

		EntitySlotInfo point = pilot.GetPassengerPointInfo();
		EntitySlotInfo source = seat.GetPassengerPointInfo();
		if (!point || !source || !point.GetOwner() || !source.GetOwner())
			return false;

		m_Driver = body;
		m_Pilot = pilot;
		m_Source = seat;
		m_Owner = point.GetOwner();
		m_Bone = point.GetBoneName();
		point.GetTransformNode(m_Transform);
		vector offset[4];
		source.GetTransformNode(offset);
		m_Turret = seat.GetAttachedTurret();
		if (m_Turret)
			m_Contexts = m_Turret.GetContextIDs();
		else
		{
			m_Turret = TurretControllerComponent.Cast(seat.GetController());
			m_Contexts = ETurretContextID.TURRET_CONTEXT | ETurretContextID.TURRET_MOVEMENTCONTEXT
				| ETurretContextID.TURRET_OPSCONTEXT | ETurretContextID.TURRET_WEAPONCONTEXT | ETurretContextID.TURRET_WEAPONAIMCONTEXT;
		}

		// Match the standing M1025 gunner's eyes with the seated driver pose.
		if (m_Turret && SCR_ResourceNameUtils.GetPrefabName(car.GetOwner()).Contains("/M998/M1025"))
			offset[3] = offset[3] + "0 0.87 0.04";

		point.Set(source.GetOwner(), source.GetBoneName(), offset);
		m_fDeadline = GetGame().GetWorld().GetWorldTime() + 1500;
		if (access.GetInVehicle(car.GetOwner(), pilot, true, -1, ECloseDoorAfterActions.INVALID, false))
			return true;

		Restore();
		return false;
	}

	bool IsDriving(BaseCompartmentSlot seat)
	{
		return m_Pilot && m_Pilot == seat && m_Driver && seat.GetOccupant() == m_Driver;
	}

	bool Update(GC_LobbyPlayerController player, ActionManager input)
	{
		if (!m_Driver || !m_Pilot || player.GetControlledEntity() != m_Driver || GetGame().GetPlayerController() != player)
			return false;

		CompartmentAccessComponent access = m_Driver.GetCompartmentAccessComponent();
		if (!access)
			return false;
		if (!IsDriving(access.GetCompartment()))
			return GetGame().GetWorld().GetWorldTime() < m_fDeadline;

		if (m_fDeadline > 0)
		{
			m_fDeadline = 0;
			if (!m_Source || m_Source.IsOccupied() || m_Source.IsReserved())
				return false;
			m_Source.SetReserved(m_Driver);
			m_bReserved = m_Source.IsReservedBy(m_Driver);
			if (m_Turret && !m_Pilot.GetAttachedTurret())
				m_Pilot.AttachTurret(m_Turret, m_Contexts);
		}

		if (!m_Source || m_Source.IsOccupied() || !m_Source.IsReservedBy(m_Driver))
			return false;
		if (access.IsGettingOut() || access.IsSwitchingSeatsAnim())
			return true;
		CarControllerComponent car = player.GC_GetSeatCar();
		bool eligible = car && input;
		if (eligible)
		{
			GetGame().GetInputManager().ActivateContext("GC_SeatDriveContext");
			if (m_Turret)
			{
				if (car.IsEngineOn() && input.GetActionTriggered("VehicleEngineStop"))
					input.SetActionValue("TurretReload", 0);
				player.GC_FilterTurretInput(input);
			}
			if (!input.GetActionTriggered("GC_ToggleSeatDrive") || GetGame().GetMenuManager().GetTopMenu())
				return true;
		}

		if (m_Driver.GetCharacterController() && m_Driver.GetCharacterController().GetLifeState() == ECharacterLifeState.ALIVE)
		{
			if (!access.GetInVehicle(m_Source.GetOwner(), m_Source, true, -1, ECloseDoorAfterActions.INVALID, false))
				return eligible;
		}
		return false;
	}

	void Restore()
	{
		if (m_Pilot && m_Turret && m_Pilot.GetAttachedTurret() == m_Turret)
			m_Pilot.DetachTurret();
		if (m_Pilot && m_Owner && m_Pilot.GetPassengerPointInfo())
			m_Pilot.GetPassengerPointInfo().Set(m_Owner, m_Bone, m_Transform);
		if (m_bReserved && m_Source && m_Driver && m_Source.IsReservedBy(m_Driver))
			m_Source.SetReserved(null);
		m_Pilot = null;
		m_Source = null;
	}

	void ~GC_LocalSeatDrive()
	{
		Restore();
	}
}
