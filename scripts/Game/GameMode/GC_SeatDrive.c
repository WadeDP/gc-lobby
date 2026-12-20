enum GC_ESeatStarter
{
	CRANK,
	CANCEL,
	RUNNING,
	STOPPED,
	NO_FUEL
}

// The pilot animation normally fires these events. Keep the stock vehicle
// sound handles and exhaust effects while the operator stays in the turret.
modded class GC_LobbyManager
{
	void GC_SeatStarterEvent(CarControllerComponent car, GC_ESeatStarter phase)
	{
		if (!Replication.IsServer() || !car)
			return;

		GC_ApplySeatStarter(car, phase);
		if (Replication.IsRunning())
			Rpc(GC_RpcDoSeatStarter, Replication.FindItemId(car.GetOwner()), phase);
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Broadcast)]
	protected void GC_RpcDoSeatStarter(RplId id, GC_ESeatStarter phase)
	{
		if (GetManager() != this || !GC_LobbyGameMode.GetGameMode())
			return;
		RplComponent node = RplComponent.Cast(Replication.FindItem(id));
		if (!node)
			return;
		Vehicle vehicle = Vehicle.Cast(node.GetEntity());
		if (vehicle)
			GC_ApplySeatStarter(CarControllerComponent.Cast(vehicle.GetVehicleController()), phase);
	}

	//------------------------------------------------------------------------------------------------
	protected void GC_ApplySeatStarter(CarControllerComponent car, GC_ESeatStarter phase)
	{
		if (!car)
			return;
		switch (phase)
		{
			case GC_ESeatStarter.CRANK:
				car.OnEngineStartBegin();
				break;
			case GC_ESeatStarter.RUNNING:
				car.OnEngineStartSuccess();
				car.OnEngineStart();
				break;
			case GC_ESeatStarter.STOPPED:
				car.OnEngineStop();
				break;
			case GC_ESeatStarter.NO_FUEL:
				car.OnEngineStartFail(EVehicleEngineStartFailedReason.NO_FUEL);
				break;
			default:
				car.OnEngineStartInterrupt();
		}
	}
}

//! The toggle reserves input routing only. Recheck the native seat every frame.
class GC_SeatDrive
{
	static const int START = 1;
	static const int STOP = 2;
	static const int BRAKE = 4;
	static const int PARK = 8;
	static const int TURBO = 16;
	//! Measured pilot animation lead-in before the vehicle-specific starter interval.
	static const float START_LEAD_MS = 2075;
	//! Stock M1025 and LAV-25 start cranking about 1.2 s after input.
	static const float CRANK_LEAD_MS = 1225;
	//! -1 and +1 are relative shifts. Larger commands address a native gear index directly.
	static const int DIRECT = 2;

	GC_LobbyPlayerController m_Player;
	CarControllerComponent m_Car;
	BaseCompartmentSlot m_Seat;
	protected vector m_vAxes;
	protected int m_iButtons;
	protected int m_iAssist;
	protected float m_fExpiry;
	protected float m_fShiftReady;
	protected int m_iPendingGear = -1;
	protected bool m_bRecoupling;
	protected float m_fDirectionHeld;
	protected float m_fBrakeHoldUntil;
	protected float m_fHandbrakeTime;
	protected float m_fHandbrakeTravel;
	protected float m_fStartRequest;
	protected float m_fSteer;
	protected float m_fClutch;
	protected float m_fPedal;
	protected bool m_bStarting;
	protected bool m_bCranking;
	protected float m_fStarterSeconds = 0.6;
	protected float m_fCoupleSeconds = 0.25;
	protected float m_fUncoupleSeconds = 0.25;
	protected float m_fShiftSeconds = 0.35;
	protected float m_fSteerDegrees = 60;
	protected float m_fLockDegrees = 25;
	protected float m_fWheelbase;
	protected float m_fHalfTrack;
	protected float m_fUpRpm;
	protected float m_fDownRpm;
	protected ref array<float> m_aForward = {};

	//------------------------------------------------------------------------------------------------
	//! Read the resolved vehicle variant once, including inherited suspension and gearbox data.
	void ReadTuning()
	{
		IEntity owner = m_Car.GetOwner();
		VehicleWheeledSimulation sim = m_Car.GetSimulation();
		m_fSteer = sim.GetSteering();
		m_fClutch = sim.GetClutch();
		BaseContainer controller = m_Car.GetComponentSource(owner);
		if (controller)
		{
			controller.Get("MaxStartupTime", m_fStarterSeconds);
			controller.Get("ClutchCoupleTime", m_fCoupleSeconds);
			controller.Get("ClutchUncoupleTime", m_fUncoupleSeconds);
			controller.Get("Latency", m_fShiftSeconds);
			controller.Get("HandbrakeTime", m_fHandbrakeTime);
			if (sim.IsHandbrakeOn())
				m_fHandbrakeTravel = m_fHandbrakeTime;
			controller.Get("MaxSteeringSpeed", m_fSteerDegrees);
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

		BaseContainerList axles = wheeled.GetObjectArray("Axles");
		if (!axles || axles.Count() < 2 || axles.Count() * 2 != sim.WheelCount())
			return;

		float largest;
		float front;
		float rear;
		int fixedAxles;
		for (int i = 0; i < axles.Count(); i++)
		{
			BaseContainer suspension = axles.Get(i).GetObject("Suspension");
			float angle;
			if (!suspension || !suspension.Get("MaxSteeringAngle", angle))
				continue;
			vector left = sim.WheelGetPosition(i * 2);
			if (Math.AbsFloat(angle) > largest)
			{
				largest = Math.AbsFloat(angle);
				front = left[2];
				m_fHalfTrack = Math.AbsFloat(left[0] - sim.WheelGetPosition(i * 2 + 1)[0]) * 0.5;
			}
			if (angle == 0)
			{
				rear += left[2];
				fixedAxles++;
			}
		}
		if (largest > 0)
		{
			m_fLockDegrees = largest;
			if (fixedAxles > 0)
				m_fWheelbase = Math.AbsFloat(front - rear / fixedAxles);
		}
	}

	//------------------------------------------------------------------------------------------------
	void Receive(vector axes, int buttons, int change, int assist, float pedal, float now)
	{
		m_fPedal = pedal;
		m_fExpiry = now + 250;
		m_vAxes = axes;
		m_iAssist = assist;
		int pressed = buttons & ~m_iButtons;
		m_iButtons = buttons;
		VehicleWheeledSimulation sim = m_Car.GetSimulation();
		m_Car.GetOwner().GetPhysics().SetActive(ActiveState.ACTIVE);

		if (pressed & PARK)
			m_Car.SetPersistentHandBrake(!m_Car.GetPersistentHandBrake());

		if (pressed & STOP)
		{
			FinishStarter();
			m_Car.StopEngine(false);
			if (sim.EngineIsOn())
			{
				sim.EngineStop();
				GC_LobbyManager lobby = GC_LobbyManager.GetManager();
				if (lobby && !sim.EngineIsOn())
					lobby.GC_SeatStarterEvent(m_Car, GC_ESeatStarter.STOPPED);
			}
		}

		if (change && (now >= m_fShiftReady || change >= DIRECT))
		{
			int gear = Math.ClampInt(sim.GetGear() + change, 0, sim.GearboxGearsCount() - 1);
			if (change >= DIRECT)
				gear = change - DIRECT;
			if (gear >= sim.GearboxGearsCount())
				return;
			if (gear == 1 || Math.AbsFloat(sim.GetVelocityLocal()[2]) < 0.5 || (gear > 1 && sim.GetVelocityLocal()[2] > 0))
				Shift(sim, gear, now);
		}
	}

	//------------------------------------------------------------------------------------------------
	protected void Shift(VehicleWheeledSimulation sim, int gear, float now)
	{
		if (gear == sim.GetGear() || gear == m_iPendingGear)
			return;

		m_iPendingGear = gear;
		if (m_fClutch <= 0 || m_fPedal >= 1)
			EngageGear(sim, now);
	}

	//------------------------------------------------------------------------------------------------
	protected void EngageGear(VehicleWheeledSimulation sim, float now)
	{
		int gear = m_iPendingGear;
		m_bRecoupling = sim.GetGear() >= 2 && gear >= 2;
		sim.SetGear(gear);
		m_iPendingGear = -1;
		m_fShiftReady = now + m_fShiftSeconds * 1000;
	}

	//------------------------------------------------------------------------------------------------
	bool Update(float now, float dt)
	{
		if (!m_Car || !m_Player || m_Player.GC_GetSeatCar() != m_Car || !m_Seat || m_Seat.GetOccupant() != m_Player.GetControlledEntity())
			return false;

		if (m_fExpiry == 0)
			return true;

		VehicleWheeledSimulation sim = m_Car.GetSimulation();

		if (now >= m_fExpiry)
		{
			m_vAxes = vector.Zero;
			m_iButtons = 0;
			m_fPedal = 0;
		}

		UpdateStarter(sim, now);
		ApplyControls(sim, now, dt);
		return true;
	}

	//------------------------------------------------------------------------------------------------
	protected void FinishStarter(GC_ESeatStarter result = GC_ESeatStarter.CANCEL)
	{
		if (!m_bStarting)
			return;
		m_bStarting = false;
		if (m_Car.GetPilotCompartmentSlot() && !m_Car.GetPilotCompartmentSlot().IsOccupied())
			m_Car.CancelStart();
		if (!m_bCranking)
			return;
		m_bCranking = false;
		GC_LobbyManager lobby = GC_LobbyManager.GetManager();
		if (lobby)
			lobby.GC_SeatStarterEvent(m_Car, result);
	}

	//------------------------------------------------------------------------------------------------
	protected void UpdateStarter(VehicleWheeledSimulation sim, float now)
	{
		bool request = (m_iButtons & START) != 0;
		if (m_iAssist != EVehicleDrivingAssistanceMode.NONE && m_vAxes[0] > 0.03125)
			request = true;
		if (m_iAssist == EVehicleDrivingAssistanceMode.FULL && m_vAxes[1] > 0.03125 && Math.AbsFloat(sim.GetVelocityLocal()[2]) * 3.6 <= 1.5)
			request = true;

		if (!request || (m_iButtons & STOP) || sim.EngineIsOn())
		{
			FinishStarter();
			return;
		}

		if (!m_bStarting)
		{
			m_Car.TryStartEngine();
			m_bStarting = true;
			m_fStartRequest = now;
			return;
		}
		if (!m_bCranking && now - m_fStartRequest >= CRANK_LEAD_MS)
		{
			GC_LobbyManager lobby = GC_LobbyManager.GetManager();
			if (lobby && !m_Car.GetEngineDrowned() && m_Car.IsStarterFunctional())
			{
				m_bCranking = true;
				lobby.GC_SeatStarterEvent(m_Car, GC_ESeatStarter.CRANK);
			}
		}
		if (now - m_fStartRequest < START_LEAD_MS + m_fStarterSeconds * 1000)
			return;

		// The native request alone never completes without a pilot to run the animation.
		FuelManagerComponent fuel = m_Car.GetFuelManager();
		if (fuel && fuel.GetTotalFuel() <= 0)
			FinishStarter(GC_ESeatStarter.NO_FUEL);
		else if (m_Car.GetEngineDrowned() || !m_Car.IsStarterFunctional() || Math.RandomFloat(0, 100) >= m_Car.GetEngineStartupChance())
			FinishStarter();
		else
		{
			sim.EngineStart();
			if (sim.EngineIsOn())
				FinishStarter(GC_ESeatStarter.RUNNING);
			else
				FinishStarter();
		}
	}

	//------------------------------------------------------------------------------------------------
	protected void ApplyControls(VehicleWheeledSimulation sim, float now, float dt)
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
					Shift(sim, 0, now);
				else
					Shift(sim, 2, now);
			}
			else
				m_fDirectionHeld = 0;

			if (sim.GetGear() == 0)
			{
				gas = m_vAxes[1];
				brake = m_vAxes[0];
			}
		}

		if (m_iAssist == EVehicleDrivingAssistanceMode.PARTIAL && gas > 0 && sim.GetGear() == 1)
			Shift(sim, 2, now);

		// Wait for drive torque before releasing the parking brake in assisted modes.
		if (m_iAssist != EVehicleDrivingAssistanceMode.NONE && m_Car.GetPersistentHandBrake()
			&& sim.EngineIsOn() && gear != 1 && sim.GetThrottle() > 0.03125 && sim.GetClutch() > 0.0625)
			m_Car.SetPersistentHandBrake(false);
		bool hand = m_Car.GetPersistentHandBrake() || (m_iButtons & BRAKE);
		if (!sim.EngineIsOn())
			gas = 0;
		else if (m_iAssist != EVehicleDrivingAssistanceMode.NONE && brake <= 0.03125 && ShouldHoldBrake(sim, gear, gas, speed * 3.6, hand, now))
			brake = 1;
		if (m_iPendingGear < 0 && sim.GetGear() >= 2 && now >= m_fShiftReady && (m_Car.HasAutomaticGearbox() || m_iAssist != EVehicleDrivingAssistanceMode.NONE))
			AutoShift(sim, gas, speed, now);

		Steer(-m_vAxes[2], Math.AbsFloat(speed), dt);

		// A pending shift unloads the drivetrain before changing the gear index.
		// Use engine and shaft RPM so low-speed coupling follows the current ratio.
		float clutch;
		if (m_iPendingGear < 0 && gear == sim.GetGear() && gear != 1)
		{
			float idle = Math.Max(1, sim.EngineGetRPMIdle());
			float shaft = Math.AbsFloat(sim.EngineGetRPMFeedback());
			// Near idle, full coupling can make the simulation disengage repeatedly.
			// Blend through the slip region as the wheels catch up to the engine.
			if (gas > 0)
			{
				float launch = (sim.EngineGetRPM() / idle - 1) * 1.6;
				float rolling = (shaft / idle - 1) * 4;
				clutch = Math.Clamp(Math.Max(launch, rolling), 0.35, 1);
			}
			else if (shaft >= idle && sim.EngineGetRPM() >= idle)
				clutch = 1;
		}
		m_fClutch += Math.Clamp(clutch - m_fClutch, -dt / Math.Max(0.001, m_fUncoupleSeconds), dt / Math.Max(0.001, m_fCoupleSeconds));
		if (m_fClutch >= 1 || clutch == 0)
			m_bRecoupling = false;
		if (m_iPendingGear >= 0 || m_bRecoupling)
			gas *= m_fClutch;
		if (m_iPendingGear >= 0 && m_fClutch <= 0)
			EngageGear(sim, now);

		sim.SetSteering(m_fSteer);
		sim.SetThrottle(gas);
		// The script API accepts a boolean. Keep braking through the lever's
		// return travel, including when assistance releases the parking brake.
		if (hand)
			m_fHandbrakeTravel = Math.Min(m_fHandbrakeTime, m_fHandbrakeTravel + dt);
		else
			m_fHandbrakeTravel = Math.Max(0, m_fHandbrakeTravel - dt);
		sim.SetBreak(brake, hand || m_fHandbrakeTravel > 0);
		sim.SetClutch(m_fClutch * (1 - m_fPedal));
	}

	//------------------------------------------------------------------------------------------------
	//! The service brake stays applied briefly while the clutch takes up drive.
	protected bool ShouldHoldBrake(VehicleWheeledSimulation sim, int gear, float gas, float kmh, bool hand, float now)
	{
		if (now < m_fBrakeHoldUntil)
			return true;

		bool rollback = (gear > 1 && kmh < -0.5) || (gear == 0 && kmh > 0.5);
		bool pulling = gear != 1 && gas > 0.03125 && sim.GetClutch() > 0.0625;
		if (pulling)
		{
			if (!rollback)
				return false;
		}
		else
		{
			if (m_iAssist != EVehicleDrivingAssistanceMode.FULL || Math.AbsFloat(kmh) >= 1)
				return false;
			// The chassis can rock on its suspension with the drivetrain stationary.
			bool stopped = Math.AbsFloat(kmh) < 0.03125 || (gear != 1 && Math.AbsFloat(sim.EngineGetRPMFeedback()) < 1);
			if (!rollback && (hand || !stopped))
				return false;
		}

		m_fBrakeHoldUntil = now + 125;
		return true;
	}

	//------------------------------------------------------------------------------------------------
	//! Normalize angular travel by the actual steering lock. When released, steering
	//! unwinds with distance travelled and holds its angle at rest.
	protected void Steer(float target, float speed, float dt)
	{
		float rate = m_fSteerDegrees / m_fLockDegrees;
		if (target == 0)
		{
			if (m_fWheelbase > 0)
			{
				float lock = m_fLockDegrees * Math.DEG2RAD;
				float tangent = Math.Tan(Math.Max(0.017, Math.AbsFloat(m_fSteer) * lock));
				float radius = m_fWheelbase / tangent + m_fHalfTrack;
				rate = Math.Min(rate, speed / (radius * lock));
			}
			else
				rate = Math.Min(rate, speed * Math.AbsFloat(m_fSteer) * 0.25);
		}
		m_fSteer += Math.Clamp(target - m_fSteer, -dt * rate, dt * rate);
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
		if (gas > 0 && m_fClutch > 0.95 && m_fPedal == 0 && speed > 1 && rpm >= up && gear + 1 < sim.GearboxGearsCount())
			Shift(sim, gear + 1, now);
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
			Shift(sim, target, now);
		}
	}

	//------------------------------------------------------------------------------------------------
	void Release()
	{
		if (m_Player)
			m_Player.GC_SetDriveVehicle(RplId.Invalid());
		if (m_fExpiry != 0)
			ResetInputs();
	}

	//------------------------------------------------------------------------------------------------
	protected void ResetInputs()
	{
		m_fSteer = 0;
		m_fClutch = 0;
		if (m_Car)
			FinishStarter();
		if (!m_Car || !m_Car.GetPilotCompartmentSlot() || m_Car.GetPilotCompartmentSlot().IsOccupied())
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

	//------------------------------------------------------------------------------------------------
	bool GC_RequestDriveControl(GC_LobbyPlayerController player, CarControllerComponent car, bool take)
	{
		if (!Replication.IsServer() || GetGameMode() != this || !player || !car || player.GC_GetSeatCar() != car)
			return false;

		foreach (int index, GC_SeatDrive current : m_aGC_SeatDrives)
		{
			if (current.m_Car != car)
				continue;
			if (current.m_Player != player)
				return false;
			if (!take)
			{
				current.Release();
				m_aGC_SeatDrives.Remove(index);
			}
			return true;
		}

		if (!take || player.GC_HasSeatDrive())
			return false;

		ChimeraCharacter body = ChimeraCharacter.Cast(player.GetControlledEntity());
		GC_SeatDrive drive = new GC_SeatDrive();
		drive.m_Player = player;
		drive.m_Car = car;
		drive.m_Seat = body.GetCompartmentAccessComponent().GetCompartment();
		drive.ReadTuning();
		m_aGC_SeatDrives.Insert(drive);
		player.GC_SetDriveVehicle(Replication.FindItemId(car.GetOwner()));
		return true;
	}

	//------------------------------------------------------------------------------------------------
	void GC_ReceiveDrive(GC_LobbyPlayerController player, CarControllerComponent car, vector axes, int buttons, int change, int assist, float pedal)
	{
		foreach (GC_SeatDrive current : m_aGC_SeatDrives)
		{
			if (current.m_Car == car && current.m_Player == player && current.m_Seat && current.m_Seat.GetOccupant() == player.GetControlledEntity())
			{
				current.Receive(axes, buttons, change, assist, pedal, GetWorld().GetWorldTime());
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
			drive.Release();
			m_aGC_SeatDrives.Remove(i);
		}
	}
}
