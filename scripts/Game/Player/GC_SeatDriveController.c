//! Reuse the player's bindings. Only the server-assigned AI can share pilot inputs.
modded class GC_LobbyPlayerController
{
	[RplProp(condition: RplCondition.OwnerOnly)]
	protected RplId m_GC_DriveVehicle = RplId.Invalid();
	protected float m_fGC_DriveBusyUntil;
	protected float m_fGC_DriveNextSend;
	protected vector m_vGC_LastDriveAxes;
	protected float m_fGC_LastClutchOrCollective;
	protected int m_iGC_LastDriveButtons;
	protected int m_iGC_LastShift;
	protected bool m_bGC_DriveTurbo;
	protected bool m_bGC_SentDrive;
	[RplProp(condition: RplCondition.OwnerOnly)]
	protected RplId m_GC_SeatDriver = RplId.Invalid();

	//------------------------------------------------------------------------------------------------
	bool GC_HasSeatDrive()
	{
		return m_GC_DriveVehicle.IsValid();
	}

	//------------------------------------------------------------------------------------------------
	void GC_SetDriveVehicle(RplId vehicleId, RplId driverId)
	{
		if (!Replication.IsServer() || m_GC_DriveVehicle == vehicleId)
			return;
		m_GC_DriveVehicle = vehicleId;
		m_GC_SeatDriver = driverId;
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
		VehicleControllerComponent controller = GC_GetSeatController();
		if (controller && Replication.FindItemId(controller.GetOwner()) == vehicleId)
			m_fGC_DriveBusyUntil = GetGame().GetWorld().GetWorldTime() + 2000;
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void GC_RpcAskDriveControl(RplId vehicleId, bool take)
	{
		if (!Replication.IsServer() || !vehicleId.IsValid())
			return;
		VehicleControllerComponent controller = GC_GetSeatController();
		if (!controller || Replication.FindItemId(controller.GetOwner()) != vehicleId)
			return;
		if (GC_LobbyGameMode.GetGameMode().GC_RequestDriveControl(this, controller, take))
			return;
		if (GetGame().GetPlayerController() == this)
			GC_RpcDoDriveBusy(vehicleId);
		else
			Rpc(GC_RpcDoDriveBusy, vehicleId);
	}

	//------------------------------------------------------------------------------------------------
	VehicleControllerComponent GC_GetSeatController()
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
		if (!seat || seat.IsPiloting() || seat.GetOccupant() != body || GC_AreAdminControlsFrozen())
			return null;

		Vehicle vehicle = Vehicle.Cast(seat.GetOwner().GetRootParent());
		if (!vehicle || !vehicle.GetPhysics() || !mode.GC_CanUseAIDriver(vehicle))
			return null;

		GC_LobbyPlayerController player = GC_LobbyPlayerController.Cast(this);
		GC_LobbyFreezeComponent freeze = GC_LobbyFreezeComponent.GetInstance();
		if (player.GC_IsSetupFrozen() || player.GC_PickingRoleGear() || (freeze && freeze.AffectsPlayer(GetPlayerId())))
			return null;
		if (freeze && freeze.IsAuthoredStagingCombatRestricted() && !SCR_Global.IsAdmin(GetPlayerId())
			&& !vehicle.FindComponent(GC_StagingVehicleExemptionComponent))
			return null;

		VehicleControllerComponent controller = VehicleControllerComponent.Cast(vehicle.GetVehicleController());
		if (!controller || controller.ArePilotControlsLocked() || (!CarControllerComponent.Cast(controller) && !HelicopterControllerComponent.Cast(controller)))
			return null;

		PilotCompartmentSlot pilot = controller.GetPilotCompartmentSlot();
		if (!pilot)
			return null;
		if (GC_HasSeatDrive())
		{
			ChimeraCharacter driver = ChimeraCharacter.Cast(pilot.GetOccupant());
			if (!driver || Replication.FindItemId(driver) != m_GC_SeatDriver || Replication.FindItemId(vehicle) != m_GC_DriveVehicle)
				return null;
			if (!driver.GetCharacterController() || driver.GetCharacterController().GetLifeState() != ECharacterLifeState.ALIVE)
				return null;
		}
		else if (pilot.IsOccupied() || pilot.IsReserved() || pilot.IsGetInLockedFor(body) || !pilot.IsCompartmentAccessible())
			return null;

		if (!controller.GetBaseSimulation() || !controller.GetBaseSimulation().IsValid() || !controller.CanMove())
			return null;

		return controller;
	}

	//------------------------------------------------------------------------------------------------
	override void OnUpdate(float timeSlice)
	{
		super.OnUpdate(timeSlice);
		if (GetGame().GetPlayerController() != this)
			return;

		VehicleControllerComponent controller = GC_GetSeatController();
		ActionManager input = GetActionManager();
		bool driving;
		if (controller && input && !GetGame().GetMenuManager().GetTopMenu())
		{
			GetGame().GetInputManager().ActivateContext("GC_SeatDriveContext");
			RplId id = Replication.FindItemId(controller.GetOwner());
			driving = id.IsValid() && id == m_GC_DriveVehicle;
			if (id.IsValid() && input.GetActionTriggered("GC_ToggleSeatDrive"))
			{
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

		if (HelicopterControllerComponent.Cast(controller))
		{
			GetGame().GetInputManager().ActivateContext("HelicopterContext");
			GC_ReadFlight(controller, input);
		}
		else
		{
			GetGame().GetInputManager().ActivateContext("CarContext");
			GC_ReadSeatDrive(controller, input);
		}
	}

	//------------------------------------------------------------------------------------------------
	// The engine prepares character controls again after OnUpdate. Clear the
	// overlapping bindings here too, before the mounted weapon consumes them.
	void GC_FilterSeatDriveActions(ActionManager input)
	{
		if (!m_GC_DriveVehicle.IsValid() || GetGame().GetPlayerController() != this)
			return;
		VehicleControllerComponent controller = GC_GetSeatController();
		if (controller && Replication.FindItemId(controller.GetOwner()) == m_GC_DriveVehicle)
			GC_FilterTurretInput(input, CarControllerComponent.Cast(controller) && GC_HasDriveTurret());
	}

	//------------------------------------------------------------------------------------------------
	protected bool GC_HasDriveTurret()
	{
		ChimeraCharacter body = ChimeraCharacter.Cast(GetControlledEntity());
		BaseCompartmentSlot seat = body.GetCompartmentAccessComponent().GetCompartment();
		return seat.GetAttachedTurret() || TurretControllerComponent.Cast(seat.GetController());
	}

	//------------------------------------------------------------------------------------------------
	protected void GC_FilterTurretInput(ActionManager input, bool groundTurret)
	{
		// CarSteering includes mouse X. Keep relative motion for looking and aiming.
		if (input.GetActionInputType("CarSteering") == EActionValueType.ANALOG_RELATIVE)
			input.SetActionValue("CarSteering", 0);
		// Native car and turret actions both combine WASD and arrows. Their
		// capped sums cannot distinguish A + Left from Left alone.
		float up, down, left, right;
		if (groundTurret)
		{
			up = input.GetActionValue("GC_DriveTurretUp");
			down = input.GetActionValue("GC_DriveTurretDown");
			left = input.GetActionValue("GC_DriveTurretLeft");
			right = input.GetActionValue("GC_DriveTurretRight");
			if (up)
				input.SetActionValue("CarThrust", input.GetActionValue("GC_DriveTurretThrust"));
			if (down)
				input.SetActionValue("CarBrake", input.GetActionValue("GC_DriveTurretBrake"));
			if (left || right)
				input.SetActionValue("CarSteering", input.GetActionValue("GC_DriveTurretSteering"));

			// Q/E traverse independently of the arrow keys and steering.
			left = Math.Max(left, input.GetActionValue("GC_DriveTurretQ"));
			right = Math.Max(right, input.GetActionValue("GC_DriveTurretE"));
		}

		input.SetActionValue("TurretRotateUp", up);
		input.SetActionValue("TurretRotateDown", down);
		input.SetActionValue("TurretRotateLeft", left);
		input.SetActionValue("TurretRotateRight", right);
	}

	// Mouse motion belongs to the gunner. Leave the pilot's keyboard and stick bindings intact.
	protected float GC_CyclicInput(ActionManager input, string action)
	{
		if (input.GetActionInputType(action) == EActionValueType.ANALOG_RELATIVE)
			return 0;
		return input.GetActionValue(action);
	}

	//------------------------------------------------------------------------------------------------
	protected void GC_ReadFlight(VehicleControllerComponent controller, ActionManager input)
	{
		GC_FilterTurretInput(input, false);
		float pitch = GC_CyclicInput(input, "HelicopterCyclicForward") - GC_CyclicInput(input, "HelicopterCyclicBack");
		float roll = GC_CyclicInput(input, "HelicopterCyclicLeft") - GC_CyclicInput(input, "HelicopterCyclicRight");
		float yaw = input.GetActionValue("HelicopterAntiTorqueLeft") - input.GetActionValue("HelicopterAntiTorqueRight");
		float collective = input.GetActionValue("HelicopterCollectiveIncrease") - input.GetActionValue("HelicopterCollectiveDecrease");
		int buttons;
		if (input.GetActionTriggered("HelicopterEngineStart"))
			buttons |= GC_SeatDrive.START;
		if (input.GetActionTriggered("HelicopterEngineStop"))
		{
			input.SetActionValue("TurretReload", 0);
			buttons |= GC_SeatDrive.STOP;
		}
		if (input.GetActionTriggered("HelicopterWheelBrake"))
			buttons |= GC_SeatDrive.BRAKE;
		if (input.GetActionTriggered("HelicopterWheelBrakePersistent"))
			buttons |= GC_SeatDrive.PARK;
		if (input.GetActionTriggered("HelicopterAutohoverToggle"))
			buttons |= GC_SeatDrive.HOVER;

		GC_SendSeatDrive(controller, Vector(pitch, roll, yaw), buttons, 0, collective);
	}

	//------------------------------------------------------------------------------------------------
	protected void GC_ReadSeatDrive(VehicleControllerComponent controller, ActionManager input)
	{
		bool groundTurret = GC_HasDriveTurret();
		if (groundTurret)
			GetGame().GetInputManager().ActivateContext("GC_DriveTurretContext");
		GC_FilterTurretInput(input, groundTurret);
		vector axes = Vector(input.GetActionValue("CarThrust"), input.GetActionValue("CarBrake"), input.GetActionValue("CarSteering"));

		int buttons;
		if (input.GetActionTriggered("VehicleEngineStart"))
			buttons |= GC_SeatDrive.START;
		if (input.GetActionTriggered("VehicleEngineStop"))
		{
			// The stock turret reload and engine stop both use a tap of R.
			if (controller.IsEngineOn())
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

		// Q/E tap to shift and hold for reverse/first. Reserve both gestures for traverse.
		int shift;
		if (!groundTurret || (!input.GetActionValue("GC_DriveTurretQ") && !input.GetActionValue("GC_DriveTurretE")))
			shift = GC_ReadGear(input);
		int change;
		if (shift != m_iGC_LastShift)
			change = shift;
		m_iGC_LastShift = shift;

		GC_SendSeatDrive(controller, axes, buttons, change, input.GetActionValue("CarClutch"));
	}

	//------------------------------------------------------------------------------------------------
	protected void GC_SendSeatDrive(VehicleControllerComponent controller, vector axes, int buttons, int change, float clutchOrCollective)
	{
		bool active = axes.LengthSq() > 0.0001 || (buttons & ~GC_SeatDrive.TURBO) != 0 || change != 0 || clutchOrCollective != 0;
		float now = GetGame().GetWorld().GetWorldTime();
		if (!active && !m_bGC_SentDrive)
			return;
		bool held = axes == m_vGC_LastDriveAxes && clutchOrCollective == m_fGC_LastClutchOrCollective;
		if (active && m_bGC_SentDrive && buttons == m_iGC_LastDriveButtons && !change
			&& (now < m_fGC_DriveNextSend || (held && now < m_fGC_DriveNextSend + 67)))
			return;

		m_bGC_SentDrive = active;
		m_vGC_LastDriveAxes = axes;
		m_fGC_LastClutchOrCollective = clutchOrCollective;
		m_iGC_LastDriveButtons = buttons;
		m_fGC_DriveNextSend = now + 33;
		int assist = BaseVehicleControllerComponent.GetDrivingAssistanceMode();
		RplId id = Replication.FindItemId(controller.GetOwner());
		if (Replication.IsServer())
			GC_RpcAskSeatDrive(id, axes, buttons, change, assist, clutchOrCollective);
		else
			Rpc(GC_RpcAskSeatDrive, id, axes, buttons, change, assist, clutchOrCollective);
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
	protected void GC_RpcAskSeatDrive(RplId vehicleId, vector axes, int buttons, int change, int assist, float clutchOrCollective)
	{
		if (!Replication.IsServer() || !vehicleId.IsValid() || vehicleId != m_GC_DriveVehicle || !(clutchOrCollective >= -1 && clutchOrCollective <= 1))
			return;
		if (!(axes[0] >= -1 && axes[0] <= 1 && axes[1] >= -1 && axes[1] <= 1 && axes[2] >= -1 && axes[2] <= 1))
			return;
		if (buttons < 0 || buttons >= 2 * GC_SeatDrive.HOVER || change < -1 || change > GC_SeatDrive.DIRECT + 10 || assist < 0 || assist > EVehicleDrivingAssistanceMode.FULL)
			return;

		VehicleControllerComponent controller = GC_GetSeatController();
		if (!controller || Replication.FindItemId(controller.GetOwner()) != vehicleId)
			return;

		if (HelicopterControllerComponent.Cast(controller))
		{
			if (change || (buttons & GC_SeatDrive.TURBO))
				return;
		}
		else if (axes[0] < 0 || axes[1] < 0 || clutchOrCollective < 0 || (buttons & GC_SeatDrive.HOVER))
			return;

		GC_LobbyGameMode.GetGameMode().GC_ReceiveDrive(this, controller, axes, buttons, change, assist, clutchOrCollective);
	}
}

[BaseContainerProps()]
class GC_TakeDrivingControlsAvailable : SCR_AvailableActionCondition
{
	override bool IsAvailable(notnull SCR_AvailableActionsConditionData data)
	{
		GC_LobbyPlayerController player = GC_LobbyPlayerController.Cast(GetGame().GetPlayerController());
		return player && !player.GC_HasSeatDrive() && !player.GC_SeatDriveBusy() && player.GC_GetSeatController();
	}
}

[BaseContainerProps()]
class GC_ReleaseDrivingControlsAvailable : SCR_AvailableActionCondition
{
	override bool IsAvailable(notnull SCR_AvailableActionsConditionData data)
	{
		GC_LobbyPlayerController player = GC_LobbyPlayerController.Cast(GetGame().GetPlayerController());
		return player && player.GC_HasSeatDrive() && player.GC_GetSeatController();
	}
}

[BaseContainerProps()]
class GC_DrivingControlsBusy : SCR_AvailableActionCondition
{
	override bool IsAvailable(notnull SCR_AvailableActionsConditionData data)
	{
		GC_LobbyPlayerController player = GC_LobbyPlayerController.Cast(GetGame().GetPlayerController());
		return player && player.GC_SeatDriveBusy() && player.GC_GetSeatController();
	}
}
