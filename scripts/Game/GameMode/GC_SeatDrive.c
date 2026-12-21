//! One active operator and one physical driver per vehicle.
class GC_SeatDrive
{
	static const int START = 1;
	static const int STOP = 2;
	static const int BRAKE = 4;
	static const int PARK = 8;
	static const int TURBO = 16;
	static const int HOVER = 32;
	//! -1 and +1 are relative shifts. Larger commands address a native gear index directly.
	static const int DIRECT = 2;

	GC_LobbyPlayerController m_Player;
	VehicleControllerComponent m_Controller;
	CarControllerComponent m_Car;
	HelicopterControllerComponent m_Helicopter;
	BaseCompartmentSlot m_Seat;
	// Ground axes are throttle, brake and steering. Flight axes are pitch, roll and yaw.
	protected vector m_vAxes;
	protected int m_iButtons;
	protected int m_iAssist;
	protected float m_fExpiry;
	protected float m_fShiftReady;
	protected int m_iTargetGear = 1;
	protected float m_fDirectionHeld;
	protected float m_fClutchOrCollective;
	protected bool m_bStarting;
	protected float m_fShiftSeconds = 0.35;
	protected float m_fUpRpm;
	protected float m_fDownRpm;
	protected ref array<float> m_aForward = {};

	ChimeraCharacter m_Driver;
	protected bool m_bDriverLost;
	protected float m_fBoardUntil;
	protected SCR_CharacterControllerComponent m_DriverController;

	//------------------------------------------------------------------------------------------------
	//! Use the occupant's faction and character prefab without joining their group or claiming a role.
	bool SeatDriver(ChimeraCharacter operatorBody)
	{
		PilotCompartmentSlot pilot = m_Controller.GetPilotCompartmentSlot();
		if (!pilot || pilot.IsOccupied() || pilot.IsReserved())
			return false;

		EntitySlotInfo mount = pilot.GetPassengerPointInfo();
		if (!mount)
			return false;

		Resource prefab = Resource.Load(SCR_ResourceNameUtils.GetPrefabName(operatorBody));
		if (!prefab || !prefab.IsValid())
			return false;

		EntitySpawnParams params = new EntitySpawnParams();
		params.TransformMode = ETransformMode.WORLD;
		// The character spawns standing before the engine applies its seated pose.
		// Lower it along the seat's up axis so its head starts below seated head
		// height, near the driver and away from the operator's line of fire.
		mount.GetWorldTransform(params.Transform);
		params.Transform[3] = params.Transform[3] - params.Transform[1] * 1.1;
		m_Driver = ChimeraCharacter.Cast(GetGame().SpawnEntityPrefab(prefab, null, params));
		if (!m_Driver)
			return false;

		AIControlComponent ai = AIControlComponent.Cast(m_Driver.FindComponent(AIControlComponent));
		if (!ai)
			return false;
		ai.ActivateAI();
		if (!ai.IsAIActivated())
			return false;

		FactionAffiliationComponent affiliation = FactionAffiliationComponent.Cast(m_Driver.FindComponent(FactionAffiliationComponent));
		FactionAffiliationComponent source = FactionAffiliationComponent.Cast(operatorBody.FindComponent(FactionAffiliationComponent));
		Faction faction;
		if (source)
			faction = source.GetAffiliatedFaction();
		if (affiliation && faction)
			affiliation.SetAffiliatedFactionByKey(faction.GetFactionKey());

		CompartmentAccessComponent access = m_Driver.GetCompartmentAccessComponent();
		if (pilot.IsOccupied() || pilot.IsReserved() || !access || !Replication.FindItemId(m_Driver).IsValid())
			return false;
		m_DriverController = SCR_CharacterControllerComponent.Cast(m_Driver.GetCharacterController());
		if (!m_DriverController || !access.GetInVehicle(pilot.GetOwner(), pilot, true, -1, ECloseDoorAfterActions.INVALID, false))
			return false;
		m_DriverController.m_GC_SeatDrive = this;
		m_DriverController.m_OnLifeStateChanged.Insert(OnDriverLifeChanged);
		m_fBoardUntil = GetGame().GetWorld().GetWorldTime() + 1500;
		return true;
	}

	//------------------------------------------------------------------------------------------------
	protected void OnDriverLifeChanged(ECharacterLifeState previous, ECharacterLifeState current)
	{
		if (current != ECharacterLifeState.ALIVE)
			m_bDriverLost = true;
	}

	//------------------------------------------------------------------------------------------------
	bool DriverAlive()
	{
		if (!m_Driver || !m_DriverController || m_DriverController.GetLifeState() != ECharacterLifeState.ALIVE)
			m_bDriverLost = true;
		return !m_bDriverLost;
	}

	//------------------------------------------------------------------------------------------------
	void RemoveDriver()
	{
		if (m_Driver && GetGame().GetPlayerManager().GetPlayerIdFromControlledEntity(m_Driver) <= 0
			&& SCR_PossessingManagerComponent.GetPlayerIdFromMainEntity(m_Driver) <= 0)
			SCR_EntityHelper.DeleteEntityAndChildren(m_Driver);
	}

	//------------------------------------------------------------------------------------------------
	//! Read the resolved vehicle variant once, including inherited suspension and gearbox data.
	void ReadTuning()
	{
		IEntity owner = m_Car.GetOwner();
		VehicleWheeledSimulation sim = m_Car.GetSimulation();
		m_iTargetGear = sim.GetGear();
		BaseContainer controller = m_Car.GetComponentSource(owner);
		if (controller)
		{
			controller.Get("Latency", m_fShiftSeconds);
			controller.Get("UpShiftRpm", m_fUpRpm);
			controller.Get("DownShiftRpm", m_fDownRpm);
		}

		BaseContainer source = sim.GetComponentSource(owner);
		if (!source)
			return;
		BaseContainer wheeled = source.GetObject("Simulation");
		if (!wheeled)
			return;
		BaseContainer gearbox = wheeled.GetObject("Gearbox");
		if (gearbox)
			gearbox.Get("Forward", m_aForward);
	}

	//------------------------------------------------------------------------------------------------
	void Receive(vector axes, int buttons, int change, int assist, float clutchOrCollective, float now)
	{
		m_fClutchOrCollective = clutchOrCollective;
		m_fExpiry = now + 250;
		m_vAxes = axes;
		m_iAssist = assist;
		int pressed = buttons & ~m_iButtons;
		m_iButtons = buttons;
		m_Controller.GetOwner().GetPhysics().SetActive(ActiveState.ACTIVE);
		if (pressed & STOP)
		{
			FinishStarter();
			m_Controller.StopEngine(false);
		}

		if (m_Helicopter)
		{
			if (pressed & PARK)
				m_Helicopter.SetPersistentWheelBrake(!m_Helicopter.GetPersistentWheelBrake());
			if (pressed & HOVER)
				m_Helicopter.SetAutohoverEnabled(!m_Helicopter.GetAutohoverEnabled());
			return;
		}

		VehicleWheeledSimulation sim = m_Car.GetSimulation();

		if (pressed & PARK)
			m_Car.SetPersistentHandBrake(!m_Car.GetPersistentHandBrake());

		if (change && (now >= m_fShiftReady || change >= DIRECT))
		{
			int gear = Math.ClampInt(sim.GetGear() + change, 0, sim.GearboxGearsCount() - 1);
			if (change >= DIRECT)
				gear = change - DIRECT;
			if (gear >= sim.GearboxGearsCount())
				return;
			if (gear == 1 || Math.AbsFloat(sim.GetVelocityLocal()[2]) < 0.5 || (gear > 1 && sim.GetVelocityLocal()[2] > 0))
				Shift(gear, now);
		}
	}

	//------------------------------------------------------------------------------------------------
	protected void Shift(int gear, float now)
	{
		if (gear == m_iTargetGear)
			return;
		m_iTargetGear = gear;
		m_fShiftReady = now + m_fShiftSeconds * 1000;
	}

	//------------------------------------------------------------------------------------------------
	bool Update(float now, float dt)
	{
		if (!DriverAlive() || !m_Controller || !m_Player || !m_Seat || m_Seat.GetOccupant() != m_Player.GetControlledEntity())
			return false;

		// Teleport boarding completes on a later frame. No driving inputs until then.
		PilotCompartmentSlot pilot = m_Controller.GetPilotCompartmentSlot();
		if (pilot && !pilot.IsOccupied() && now < m_fBoardUntil)
			return true;
		m_fBoardUntil = 0;
		if (m_Player.GC_GetSeatController() != m_Controller || GetGame().GetPlayerManager().GetPlayerIdFromControlledEntity(m_Driver) > 0)
			return false;

		if (m_fExpiry == 0)
			return true;

		if (now >= m_fExpiry)
		{
			m_vAxes = vector.Zero;
			m_iButtons = 0;
			m_fClutchOrCollective = 0;
		}

		UpdateStarter();
		if (m_Car)
			UpdateGear(m_Car.GetSimulation(), now, dt);
		return true;
	}

	//------------------------------------------------------------------------------------------------
	protected void FinishStarter()
	{
		if (!m_bStarting)
			return;
		m_bStarting = false;
		if (m_Controller.GetPilotCompartmentSlot() && m_Controller.GetPilotCompartmentSlot().GetOccupant() == m_Driver)
			m_Controller.CancelStart();
	}

	//------------------------------------------------------------------------------------------------
	protected void UpdateStarter()
	{
		bool request = (m_iButtons & START) != 0;
		if (m_Car && m_iAssist != EVehicleDrivingAssistanceMode.NONE && m_vAxes[0] > 0.03125)
			request = true;
		if (m_Car && m_iAssist == EVehicleDrivingAssistanceMode.FULL && m_vAxes[1] > 0.03125 && Math.AbsFloat(m_Car.GetSimulation().GetVelocityLocal()[2]) * 3.6 <= 1.5)
			request = true;

		if (!request || (m_iButtons & STOP) || m_Controller.IsEngineOn())
		{
			FinishStarter();
			return;
		}

		if (!m_bStarting)
		{
			m_Controller.TryStartEngine();
			m_bStarting = true;
		}
	}

	//------------------------------------------------------------------------------------------------
	protected void UpdateGear(VehicleWheeledSimulation sim, float now, float dt)
	{
		float gas = m_vAxes[0];
		float brake = m_vAxes[1];
		float speed = sim.GetVelocityLocal()[2];
		int gear = sim.GetGear();
		if (m_iAssist == EVehicleDrivingAssistanceMode.FULL)
		{
			// Full assistance times a held direction request only after slowing to 1.5 km/h.
			bool reverse = gear >= 1 && brake > 0.03125 && gas <= 0.03125;
			bool forward = gear <= 1 && gas > 0.03125;
			if ((reverse && speed * 3.6 <= 1.5) || (forward && speed * 3.6 >= -1.5))
			{
				if (m_fDirectionHeld < 0.125)
					m_fDirectionHeld += dt;
				else if (reverse)
					Shift(0, now);
				else
					Shift(2, now);
			}
			else
				m_fDirectionHeld = 0;

			if (gear == 0)
				gas = m_vAxes[1];
		}

		if (m_iAssist == EVehicleDrivingAssistanceMode.PARTIAL && gas > 0 && sim.GetGear() == 1)
			Shift(2, now);

		if (m_iAssist != EVehicleDrivingAssistanceMode.NONE && m_Car.GetPersistentHandBrake()
			&& sim.EngineIsOn() && gear != 1 && gas > 0.03125)
			m_Car.SetPersistentHandBrake(false);

		if (gear >= 2 && gear == m_iTargetGear && now >= m_fShiftReady && (m_Car.HasAutomaticGearbox() || m_iAssist != EVehicleDrivingAssistanceMode.NONE))
			AutoShift(sim, gas, speed, now);
	}

	//------------------------------------------------------------------------------------------------
	//! Feed the assigned pilot's own control pass so the native controller simulates the vehicle.
	void PreparePilot(IEntity owner, ActionManager input)
	{
		if (owner != m_Driver || !m_Player || !DriverAlive() || !m_Controller || m_Player.GC_GetSeatController() != m_Controller)
			return;

		if (m_Helicopter)
		{
			input.SetActionValue("HelicopterCyclicForward", Math.Max(0, m_vAxes[0]));
			input.SetActionValue("HelicopterCyclicBack", Math.Max(0, -m_vAxes[0]));
			input.SetActionValue("HelicopterCyclicLeft", Math.Max(0, m_vAxes[1]));
			input.SetActionValue("HelicopterCyclicRight", Math.Max(0, -m_vAxes[1]));
			input.SetActionValue("HelicopterAntiTorqueLeft", Math.Max(0, m_vAxes[2]));
			input.SetActionValue("HelicopterAntiTorqueRight", Math.Max(0, -m_vAxes[2]));
			input.SetActionValue("HelicopterCollectiveIncrease", Math.Max(0, m_fClutchOrCollective));
			input.SetActionValue("HelicopterCollectiveDecrease", Math.Max(0, -m_fClutchOrCollective));
			input.SetActionValue("HelicopterWheelBrake", (m_iButtons & BRAKE) != 0);
			return;
		}

		float gas = m_vAxes[0];
		float brake = m_vAxes[1];
		if (m_iAssist == EVehicleDrivingAssistanceMode.FULL && m_Car.GetSimulation().GetGear() == 0)
		{
			gas = m_vAxes[1];
			brake = m_vAxes[0];
		}

		input.SetActionValue("CarThrust", gas);
		input.SetActionValue("CarBrake", brake);
		input.SetActionValue("CarSteering", m_vAxes[2]);
		input.SetActionValue("CarClutch", m_fClutchOrCollective);
		input.SetActionValue("CarHandBrake", (m_iButtons & BRAKE) != 0);
		input.SetActionValue("CarTurbo", (m_iButtons & TURBO) != 0);
		input.SetActionValue("CarShift", 0);
		input.SetActionValue("CarShiftReverse", m_iTargetGear == 0);
		input.SetActionValue("CarShiftNeutral", m_iTargetGear == 1);
		for (int i = 1; i <= 9; i++)
			input.SetActionValue("CarShiftGear" + i, m_iTargetGear == i + 1);
	}

	//------------------------------------------------------------------------------------------------
	//! Estimate post-shift RPM using the installed gearbox. The native torque
	//! prediction used to choose gears isn't exposed to script.
	protected void AutoShift(VehicleWheeledSimulation sim, float gas, float speed, float now)
	{
		int gear = sim.GetGear();
		float rpm = sim.EngineGetRPM();
		float up = sim.EngineGetRPMPeakPower();
		if (up <= 0)
			up = sim.EngineGetRPMMax() * 0.7;
		if (m_aForward.IsIndexValid(gear - 1) && m_aForward[gear - 1] > 0)
			up = Math.Max(up, m_fUpRpm * m_aForward[gear - 2] / m_aForward[gear - 1]);
		if (m_iButtons & TURBO)
			up = sim.EngineGetRPMRedline();
		if (gas > 0 && sim.GetClutch() > 0.95 && m_fClutchOrCollective == 0 && speed > 1 && rpm >= up && gear + 1 < sim.GearboxGearsCount())
			Shift(gear + 1, now);
		else if (gear > 2 && rpm < Math.Max(m_fDownRpm, sim.EngineGetRPMIdle()))
		{
			// While braking, let the wheels slow the engine to idle before
			// changing ratios. The driveline may lose another gear during the shift.
			bool braking = m_vAxes[1] > 0;
			if (braking && rpm > sim.EngineGetRPMIdle() && Math.AbsFloat(sim.EngineGetRPMFeedback()) > sim.EngineGetRPMIdle())
				return;

			// Under heavy braking the next lower gear can already be too tall.
			int target = gear - 1;
			if (m_aForward.IsIndexValid(gear - 2) && m_aForward[gear - 2] > 0)
			{
				float shaft = Math.AbsFloat(sim.EngineGetRPMFeedback()) / m_aForward[gear - 2];
				float minimum = m_fDownRpm;
				if (braking)
					minimum = m_fUpRpm;
				while (target > 2 && shaft * m_aForward[target - 2] < minimum && shaft * m_aForward[target - 3] < up)
					target--;
			}
			Shift(target, now);
		}
	}

	//------------------------------------------------------------------------------------------------
	void Release()
	{
		if (m_DriverController)
		{
			m_DriverController.m_GC_SeatDrive = null;
			m_DriverController.m_OnLifeStateChanged.Remove(OnDriverLifeChanged);
			if (m_Driver && !DriverAlive())
			{
				AIControlComponent ai = m_DriverController.GetAIControlComponent();
				if (ai)
					ai.DeactivateAI();
			}
		}
		if (m_Player)
			m_Player.GC_SetDriveVehicle(RplId.Invalid(), RplId.Invalid());
		if (m_fExpiry != 0)
			ResetInputs();
	}

	//------------------------------------------------------------------------------------------------
	protected void ResetInputs()
	{
		if (m_Controller)
			FinishStarter();
		if (!m_Car)
			return;
		PilotCompartmentSlot pilot = m_Controller.GetPilotCompartmentSlot();
		if (!pilot || (pilot.IsOccupied() && pilot.GetOccupant() != m_Driver))
			return;

		VehicleWheeledSimulation sim = m_Car.GetSimulation();
		if (!sim || !sim.IsValid())
			return;
		sim.SetSteering(0);
		sim.SetThrottle(0);
		sim.SetBreak(0, m_Car.GetPersistentHandBrake());
	}
}

modded class GC_LobbyGameMode
{
	protected ref array<ref GC_SeatDrive> m_aGC_SeatDrives = {};
	// Replicate only departures from the authored setting, including to late joiners.
	[RplProp()]
	protected ref array<RplId> m_aGC_DriverOverrides = {};
	[RplProp()]
	protected ref array<RplId> m_aGC_LostDrivers = {};

	//------------------------------------------------------------------------------------------------
	bool GC_SupportsAIDriver(Vehicle vehicle)
	{
		if (!vehicle || !Replication.FindItemId(vehicle).IsValid())
			return false;

		VehicleControllerComponent controller = VehicleControllerComponent.Cast(vehicle.GetVehicleController());
		return controller && controller.GetPilotCompartmentSlot()
			&& (CarControllerComponent.Cast(controller) || HelicopterControllerComponent.Cast(controller));
	}

	//------------------------------------------------------------------------------------------------
	bool GC_IsAIDriverEnabled(Vehicle vehicle)
	{
		bool authored = vehicle.FindComponent(GC_AIDriverComponent) != null;
		return authored != m_aGC_DriverOverrides.Contains(Replication.FindItemId(vehicle));
	}

	//------------------------------------------------------------------------------------------------
	bool GC_CanUseAIDriver(Vehicle vehicle)
	{
		return GC_IsAIDriverEnabled(vehicle) && !m_aGC_LostDrivers.Contains(Replication.FindItemId(vehicle));
	}

	//------------------------------------------------------------------------------------------------
	protected void GC_PruneDriverVehicles(array<RplId> ids)
	{
		for (int i = ids.Count() - 1; i >= 0; i--)
		{
			if (!Replication.FindItem(ids[i]))
				ids.Remove(i);
		}
	}

	//------------------------------------------------------------------------------------------------
	void GC_SetAIDriverEnabled(int requester, Vehicle vehicle, bool enabled)
	{
		if (!Replication.IsServer() || GetGameMode() != this)
			return;

		string target = string.Format("vehicle=%1 enabled=%2", vehicle, enabled);
		GC_LobbyManager lobby = GetLobbyManagerComponent();
		if (!lobby)
		{
			GC_AdminActionLogger.Log(requester, "editor-ai-driver", target, "rejected-no-lobby");
			return;
		}
		if (!lobby.AuthorizeAdminAction(requester, "editor-ai-driver", target))
			return;

		if (!GC_SupportsAIDriver(vehicle))
		{
			GC_AdminActionLogger.Log(requester, "editor-ai-driver", target, "rejected-vehicle");
			return;
		}

		if (GC_IsAIDriverEnabled(vehicle) != enabled)
		{
			GC_PruneDriverVehicles(m_aGC_DriverOverrides);
			RplId id = Replication.FindItemId(vehicle);
			if (m_aGC_DriverOverrides.Contains(id))
				m_aGC_DriverOverrides.RemoveItem(id);
			else
				m_aGC_DriverOverrides.Insert(id);
			Replication.BumpMe();

			if (!enabled)
			{
				for (int i = m_aGC_SeatDrives.Count() - 1; i >= 0; i--)
				{
					if (m_aGC_SeatDrives[i].m_Controller == vehicle.GetVehicleController())
						GC_EndSeatDrive(i);
				}
			}
		}
		GC_AdminActionLogger.Log(requester, "editor-ai-driver", target, "accepted");
	}

	//------------------------------------------------------------------------------------------------
	protected void GC_EndSeatDrive(int index)
	{
		GC_SeatDrive drive = m_aGC_SeatDrives[index];
		m_aGC_SeatDrives.Remove(index);
		drive.Release();
		if (drive.DriverAlive())
			drive.RemoveDriver();
		else if (drive.m_Controller && drive.m_Controller.GetOwner())
		{
			GC_PruneDriverVehicles(m_aGC_LostDrivers);
			m_aGC_LostDrivers.Insert(Replication.FindItemId(drive.m_Controller.GetOwner()));
			Replication.BumpMe();
		}
	}

	//------------------------------------------------------------------------------------------------
	bool GC_RequestDriveControl(GC_LobbyPlayerController player, VehicleControllerComponent controller, bool take)
	{
		if (!Replication.IsServer() || GetGameMode() != this || !player || !controller || player.GC_GetSeatController() != controller)
			return false;

		foreach (int index, GC_SeatDrive current : m_aGC_SeatDrives)
		{
			if (current.m_Controller != controller)
				continue;
			if (current.m_Player != player)
				return false;
			if (!take)
				GC_EndSeatDrive(index);
			return true;
		}

		if (!take || player.GC_HasSeatDrive())
			return false;

		ChimeraCharacter body = ChimeraCharacter.Cast(player.GetControlledEntity());
		GC_SeatDrive drive = new GC_SeatDrive();
		drive.m_Player = player;
		drive.m_Controller = controller;
		drive.m_Seat = body.GetCompartmentAccessComponent().GetCompartment();
		if (!drive.SeatDriver(body))
		{
			drive.RemoveDriver();
			return false;
		}
		drive.m_Car = CarControllerComponent.Cast(controller);
		drive.m_Helicopter = HelicopterControllerComponent.Cast(controller);
		if (drive.m_Car)
			drive.ReadTuning();
		m_aGC_SeatDrives.Insert(drive);
		player.GC_SetDriveVehicle(Replication.FindItemId(controller.GetOwner()), Replication.FindItemId(drive.m_Driver));
		return true;
	}

	//------------------------------------------------------------------------------------------------
	void GC_ReceiveDrive(GC_LobbyPlayerController player, VehicleControllerComponent controller, vector axes, int buttons, int change, int assist, float clutchOrCollective)
	{
		foreach (GC_SeatDrive current : m_aGC_SeatDrives)
		{
			if (current.m_Controller == controller && current.m_Player == player && current.DriverAlive()
				&& current.m_Seat && current.m_Seat.GetOccupant() == player.GetControlledEntity())
			{
				current.Receive(axes, buttons, change, assist, clutchOrCollective, GetWorld().GetWorldTime());
				return;
			}
		}
	}

	//------------------------------------------------------------------------------------------------
	override void EOnFrame(IEntity owner, float timeSlice)
	{
		super.EOnFrame(owner, timeSlice);
		for (int i = m_aGC_SeatDrives.Count() - 1; i >= 0; i--)
		{
			GC_SeatDrive drive = m_aGC_SeatDrives[i];
			if (GetGameMode() == this && drive.Update(GetWorld().GetWorldTime(), timeSlice))
				continue;
			GC_EndSeatDrive(i);
		}
	}
}
