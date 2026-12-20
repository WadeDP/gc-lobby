//! Reuse the player's bindings. The native pilot keeps exclusive control whenever seated.
modded class GC_LobbyPlayerController
{
	[RplProp(condition: RplCondition.OwnerOnly)]
	protected RplId m_GC_DriveVehicle = RplId.Invalid();
	protected float m_fGC_DriveBusyUntil;
	protected float m_fGC_DriveNextSend;
	protected vector m_vGC_LastDriveAxes;
	protected float m_fGC_LastClutch;
	protected int m_iGC_LastDriveButtons;
	protected int m_iGC_LastShift;
	protected bool m_bGC_DriveTurbo;
	protected bool m_bGC_SentDrive;
	protected ref GC_LocalSeatDrive m_GC_LocalDrive;

	//------------------------------------------------------------------------------------------------
	bool GC_HasSeatDrive()
	{
		return m_GC_LocalDrive || m_GC_DriveVehicle.IsValid();
	}

	//------------------------------------------------------------------------------------------------
	void GC_SetDriveVehicle(RplId vehicleId)
	{
		if (!Replication.IsServer() || m_GC_DriveVehicle == vehicleId)
			return;
		m_GC_DriveVehicle = vehicleId;
		Replication.BumpMe();
	}

	//------------------------------------------------------------------------------------------------
	bool GC_SeatDriveBusy()
	{
		return !GC_HasSeatDrive() && GetGame().GetWorld().GetWorldTime() < m_fGC_DriveBusyUntil;
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Owner)]
	protected void GC_RpcDoDriveBusy(RplId vehicleId)
	{
		CarControllerComponent car = GC_GetSeatCar();
		if (car && Replication.FindItemId(car.GetOwner()) == vehicleId)
			m_fGC_DriveBusyUntil = GetGame().GetWorld().GetWorldTime() + 2000;
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void GC_RpcAskDriveControl(RplId vehicleId, bool take)
	{
		if (!Replication.IsServer() || !vehicleId.IsValid())
			return;
		CarControllerComponent car = GC_GetSeatCar();
		if (!car || Replication.FindItemId(car.GetOwner()) != vehicleId)
			return;
		if (GC_LobbyGameMode.GetGameMode().GC_RequestDriveControl(this, car, take))
			return;
		if (GetGame().GetPlayerController() == this)
			GC_RpcDoDriveBusy(vehicleId);
		else
			Rpc(GC_RpcDoDriveBusy, vehicleId);
	}

	//------------------------------------------------------------------------------------------------
	CarControllerComponent GC_GetSeatCar()
	{
		GC_LobbyGameMode mode = GC_LobbyGameMode.GetGameMode();
		if (!mode || mode.GetState() != SCR_EGameModeState.GAME || GetLobbyPlayerState() != GC_ELobbyPlayerState.PLAYING)
			return null;

		ChimeraCharacter body = ChimeraCharacter.Cast(GetControlledEntity());
		if (!body || !body.IsInVehicle() || !body.GetCharacterController() || body.GetCharacterController().GetLifeState() != ECharacterLifeState.ALIVE)
			return null;

		CompartmentAccessComponent access = body.GetCompartmentAccessComponent();
		if (!access || access.IsGettingIn() || access.IsGettingOut() || access.IsSwitchingSeatsAnim())
			return null;

		BaseCompartmentSlot seat = access.GetCompartment();
		bool localPilot = m_GC_LocalDrive && m_GC_LocalDrive.IsDriving(seat);
		if (!seat || (seat.IsPiloting() && !localPilot) || seat.GetOccupant() != body || GC_AreAdminControlsFrozen())
			return null;

		Vehicle vehicle = Vehicle.Cast(seat.GetOwner().GetRootParent());
		if (!vehicle || !vehicle.GetPhysics())
			return null;

		GC_LobbyPlayerController player = GC_LobbyPlayerController.Cast(this);
		GC_LobbyFreezeComponent freeze = GC_LobbyFreezeComponent.GetInstance();
		if (player.GC_IsSetupFrozen() || player.GC_PickingRoleGear() || (freeze && freeze.AffectsPlayer(GetPlayerId())))
			return null;
		if (freeze && freeze.IsAuthoredStagingCombatRestricted() && !SCR_Global.IsAdmin(GetPlayerId())
			&& !vehicle.FindComponent(GC_StagingVehicleExemptionComponent))
			return null;

		CarControllerComponent car = CarControllerComponent.Cast(vehicle.GetVehicleController());
		if (!car || car.ArePilotControlsLocked())
			return null;

		PilotCompartmentSlot pilot = car.GetPilotCompartmentSlot();
		if (!pilot || (pilot.IsOccupied() && (!localPilot || pilot != seat)))
			return null;

		if (!car.GetSimulation() || !car.GetSimulation().IsValid() || !car.CanMove())
			return null;

		return car;
	}

	//------------------------------------------------------------------------------------------------
	override void OnUpdate(float timeSlice)
	{
		if (m_GC_LocalDrive)
		{
			if (!m_GC_LocalDrive.Update(this, GetActionManager()))
			{
				m_GC_LocalDrive.Restore();
				m_GC_LocalDrive = null;
			}
			super.OnUpdate(timeSlice);
			return;
		}

		super.OnUpdate(timeSlice);
		if (GetGame().GetPlayerController() != this)
			return;

		CarControllerComponent car = GC_GetSeatCar();
		ActionManager input = GetActionManager();
		bool driving;
		if (car && input && !GetGame().GetMenuManager().GetTopMenu())
		{
			GetGame().GetInputManager().ActivateContext("GC_SeatDriveContext");
			RplId id = Replication.FindItemId(car.GetOwner());
			driving = id.IsValid() && id == m_GC_DriveVehicle;
			if (id.IsValid() && input.GetActionTriggered("GC_ToggleSeatDrive"))
			{
				if (!driving && RplSession.Mode() == RplMode.None && !Replication.IsRunning())
				{
					GC_LocalSeatDrive localDrive = new GC_LocalSeatDrive();
					if (localDrive.Begin(ChimeraCharacter.Cast(GetControlledEntity()), car))
					{
						m_GC_LocalDrive = localDrive;
						return;
					}
				}
				if (Replication.IsServer())
					GC_RpcAskDriveControl(id, !driving);
				else
					Rpc(GC_RpcAskDriveControl, id, !driving);
				driving = false;
			}
		}

		if (!driving)
		{
			m_bGC_SentDrive = false;
			m_iGC_LastDriveButtons = 0;
			m_iGC_LastShift = 0;
			m_bGC_DriveTurbo = false;
			return;
		}

		GetGame().GetInputManager().ActivateContext("CarContext");
		GC_ReadSeatDrive(car, input);
	}

	//------------------------------------------------------------------------------------------------
	// The engine prepares character controls again after OnUpdate. Clear the
	// overlapping bindings here too, before the mounted weapon consumes them.
	void GC_FilterSeatDriveActions(ActionManager input)
	{
		if (!m_GC_DriveVehicle.IsValid() || GetGame().GetPlayerController() != this)
			return;
		CarControllerComponent car = GC_GetSeatCar();
		if (car && Replication.FindItemId(car.GetOwner()) == m_GC_DriveVehicle)
			GC_FilterTurretInput(input);
	}

	protected void GC_FilterTurretInput(ActionManager input)
	{
		// CarSteering includes mouse X. Keep relative motion for looking and aiming.
		if (input.GetActionInputType("CarSteering") == EActionValueType.ANALOG_RELATIVE)
			input.SetActionValue("CarSteering", 0);
		// Rotation and mouse aim are distinct actions. Suppress the four
		// rotation actions even if opposing keys cancel out on a driving axis.
		input.SetActionValue("TurretRotateUp", 0);
		input.SetActionValue("TurretRotateDown", 0);
		input.SetActionValue("TurretRotateLeft", 0);
		input.SetActionValue("TurretRotateRight", 0);
	}

	protected void GC_ReadSeatDrive(CarControllerComponent car, ActionManager input)
	{
		GC_FilterTurretInput(input);
		vector axes = Vector(input.GetActionValue("CarThrust"), input.GetActionValue("CarBrake"), input.GetActionValue("CarSteering"));

		int buttons;
		if (input.GetActionTriggered("VehicleEngineStart"))
			buttons |= GC_SeatDrive.START;
		if (input.GetActionTriggered("VehicleEngineStop"))
		{
			// The stock turret reload and engine stop both use a tap of R.
			if (car.IsEngineOn())
				input.SetActionValue("TurretReload", 0);
			buttons |= GC_SeatDrive.STOP;
		}
		if (input.GetActionTriggered("CarHandBrake"))
			buttons |= GC_SeatDrive.BRAKE;
		if (input.GetActionTriggered("CarHandBrakePersistent"))
			buttons |= GC_SeatDrive.PARK;
		if (input.GetActionTriggered("CarTurboToggle"))
			m_bGC_DriveTurbo = !m_bGC_DriveTurbo;
		if (input.GetActionTriggered("CarTurbo") || m_bGC_DriveTurbo)
			buttons |= GC_SeatDrive.TURBO;

		int shift = GC_ReadGear(input);
		int change;
		if (shift != m_iGC_LastShift)
			change = shift;
		m_iGC_LastShift = shift;

		float clutch = input.GetActionValue("CarClutch");
		bool active = axes.LengthSq() > 0.0001 || (buttons & ~GC_SeatDrive.TURBO) != 0 || change != 0 || clutch > 0;
		float now = GetGame().GetWorld().GetWorldTime();
		if (!active && !m_bGC_SentDrive)
			return;
		bool held = axes == m_vGC_LastDriveAxes && clutch == m_fGC_LastClutch;
		if (active && m_bGC_SentDrive && buttons == m_iGC_LastDriveButtons && !change
			&& (now < m_fGC_DriveNextSend || (held && now < m_fGC_DriveNextSend + 67)))
			return;

		m_bGC_SentDrive = active;
		m_vGC_LastDriveAxes = axes;
		m_fGC_LastClutch = clutch;
		m_iGC_LastDriveButtons = buttons;
		m_fGC_DriveNextSend = now + 33;
		int assist = BaseVehicleControllerComponent.GetDrivingAssistanceMode();
		RplId id = Replication.FindItemId(car.GetOwner());
		if (Replication.IsServer())
			GC_RpcAskSeatDrive(id, axes, buttons, change, assist, clutch);
		else
			Rpc(GC_RpcAskSeatDrive, id, axes, buttons, change, assist, clutch);
	}

	//------------------------------------------------------------------------------------------------
	protected int GC_ReadGear(ActionManager input)
	{
		if (input.GetActionTriggered("CarShiftReverse"))
			return GC_SeatDrive.DIRECT;
		if (input.GetActionTriggered("CarShiftNeutral"))
			return GC_SeatDrive.DIRECT + 1;
		for (int i = 1; i <= 9; i++)
		{
			if (input.GetActionTriggered("CarShiftGear" + i))
				return GC_SeatDrive.DIRECT + 1 + i;
		}
		return Math.Round(input.GetActionValue("CarShift"));
	}

	//------------------------------------------------------------------------------------------------
	// Keep single-frame engine, parking and gear commands ordered with pedal releases.
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void GC_RpcAskSeatDrive(RplId vehicleId, vector axes, int buttons, int change, int assist, float clutch)
	{
		if (!Replication.IsServer() || !vehicleId.IsValid() || vehicleId != m_GC_DriveVehicle || !(clutch >= 0 && clutch <= 1))
			return;
		if (!(axes[0] >= 0 && axes[0] <= 1 && axes[1] >= 0 && axes[1] <= 1 && axes[2] >= -1 && axes[2] <= 1))
			return;
		if (buttons < 0 || buttons > 31 || change < -1 || change > GC_SeatDrive.DIRECT + 10 || assist < 0 || assist > EVehicleDrivingAssistanceMode.FULL)
			return;

		CarControllerComponent car = GC_GetSeatCar();
		if (!car || Replication.FindItemId(car.GetOwner()) != vehicleId)
			return;

		GC_LobbyGameMode.GetGameMode().GC_ReceiveDrive(this, car, axes, buttons, change, assist, clutch);
	}
}

[BaseContainerProps()]
class GC_TakeDrivingControlsAvailable : SCR_AvailableActionCondition
{
	override bool IsAvailable(notnull SCR_AvailableActionsConditionData data)
	{
		GC_LobbyPlayerController player = GC_LobbyPlayerController.Cast(GetGame().GetPlayerController());
		return player && !player.GC_HasSeatDrive() && !player.GC_SeatDriveBusy() && player.GC_GetSeatCar();
	}
}

[BaseContainerProps()]
class GC_ReleaseDrivingControlsAvailable : SCR_AvailableActionCondition
{
	override bool IsAvailable(notnull SCR_AvailableActionsConditionData data)
	{
		GC_LobbyPlayerController player = GC_LobbyPlayerController.Cast(GetGame().GetPlayerController());
		return player && player.GC_HasSeatDrive() && player.GC_GetSeatCar();
	}
}

[BaseContainerProps()]
class GC_DrivingControlsBusy : SCR_AvailableActionCondition
{
	override bool IsAvailable(notnull SCR_AvailableActionsConditionData data)
	{
		GC_LobbyPlayerController player = GC_LobbyPlayerController.Cast(GetGame().GetPlayerController());
		return player && player.GC_SeatDriveBusy() && player.GC_GetSeatCar();
	}
}
