//! Short-lived input only. Native compartments decide eligibility on every simulation update.
class GC_SeatDrive
{
	static const int START = 1;
	static const int STOP = 2;
	static const int BRAKE = 4;
	static const int PARK = 8;
	static const int TURBO = 16;
	//! -1 and +1 are relative shifts. Larger commands address a native gear index directly.
	static const int DIRECT = 2;

	GC_LobbyPlayerController m_Player;
	CarControllerComponent m_Car;
	protected vector m_vAxes;
	protected int m_iButtons;
	protected int m_iAssist;
	protected float m_fExpiry;
	protected float m_fShiftReady;
	protected float m_fDirectionReady;
	protected float m_fStartAt;
	protected float m_fSteer;
	protected float m_fClutch;
	protected float m_fPedal;
	protected float m_fLaunchTime;
	protected bool m_bStarting;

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
			m_bStarting = false;
			m_Car.StopEngine(false);
			if (sim.EngineIsOn())
				sim.EngineStop();
		}
		else if (!sim.EngineIsOn() && !m_bStarting && !(buttons & STOP)
			&& ((pressed & START) || (assist != EVehicleDrivingAssistanceMode.NONE && axes[0] > 0)
			|| (assist == EVehicleDrivingAssistanceMode.FULL && axes[1] > 0 && Math.AbsFloat(sim.GetVelocityLocal()[2]) < 0.45)))
		{
			m_Car.TryStartEngine();
			m_bStarting = true;
			m_fStartAt = now + 600;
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
		sim.SetGear(gear);
		m_fShiftReady = now + 350;
	}

	//------------------------------------------------------------------------------------------------
	bool Update(float now, float dt)
	{
		if (!m_Car || !m_Player || m_Player.GC_GetSeatCar() != m_Car)
			return false;

		VehicleWheeledSimulation sim = m_Car.GetSimulation();
		if (m_bStarting && now >= m_fStartAt)
		{
			m_bStarting = false;
			// With the pilot seat empty the M1025 stayed off after TryStartEngine.
			FuelManagerComponent fuel = m_Car.GetFuelManager();
			if (!sim.EngineIsOn() && !m_Car.GetEngineDrowned() && m_Car.IsStarterFunctional()
				&& (!fuel || fuel.GetTotalFuel() > 0) && Math.RandomFloat(0, 100) < m_Car.GetEngineStartupChance())
				sim.EngineStart();
		}

		if (now >= m_fExpiry)
		{
			m_vAxes = vector.Zero;
			m_iButtons = 0;
			m_fPedal = 0;
		}

		ApplyControls(sim, now, dt);
		return now < m_fExpiry || m_bStarting;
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
			// Avoid selecting reverse on the first zero crossing while braking to a stop.
			if (Math.AbsFloat(speed) > 0.45)
				m_fDirectionReady = now + 150;
			if (now >= m_fDirectionReady && Math.AbsFloat(speed) < 0.45 && brake > 0 && gas == 0 && gear != 0)
				Shift(sim, 0, now);
			else if (now >= m_fDirectionReady && speed > -0.45 && gas > 0 && gear == 0)
				Shift(sim, 2, now);

			if (sim.GetGear() == 0)
			{
				gas = m_vAxes[1];
				brake = m_vAxes[0];
			}
		}

		if (m_iAssist != EVehicleDrivingAssistanceMode.NONE && gas > 0)
		{
			if (m_Car.GetPersistentHandBrake())
				m_Car.SetPersistentHandBrake(false);
			if (sim.GetGear() == 1)
				Shift(sim, 2, now);
		}

		bool hand = m_Car.GetPersistentHandBrake() || (m_iButtons & BRAKE);
		if (!sim.EngineIsOn() || brake > 0)
			gas = 0;
		if (sim.GetGear() >= 2 && now >= m_fShiftReady && (m_Car.HasAutomaticGearbox() || m_iAssist != EVehicleDrivingAssistanceMode.NONE))
			AutoShift(sim, gas, speed, now);

		float steer = -m_vAxes[2];
		float rate = 2.4;
		if (steer == 0)
			rate = Math.Clamp(Math.AbsFloat(speed) * 0.22, 0.1, 1.4);
		m_fSteer += Math.Clamp(steer - m_fSteer, -dt * rate, dt * rate);

		// Let engine speed build before engaging the clutch from rest.
		if (gas == 0)
			m_fLaunchTime = 0;
		else
			m_fLaunchTime += dt;
		float clutch = Math.Clamp((Math.AbsFloat(speed) - 0.8) * 0.6, 0, 1);
		if (m_fLaunchTime > 0.15)
			clutch = Math.Max(clutch, Math.Clamp((sim.EngineGetRPM() / Math.Max(1, sim.EngineGetRPMIdle()) - 1) * 1.6, 0.35, 1));
		m_fClutch += Math.Clamp(clutch - m_fClutch, -dt * 2, dt * 4);

		sim.SetSteering(m_fSteer);
		sim.SetThrottle(gas);
		sim.SetBreak(brake, hand);
		sim.SetClutch(m_fClutch * (1 - m_fPedal));
	}

	//------------------------------------------------------------------------------------------------
	//! Stock CarController_Base ratios. Script has no access to individual controller shift curves.
	protected void AutoShift(VehicleWheeledSimulation sim, float gas, float speed, float now)
	{
		int gear = sim.GetGear();
		float rpm = sim.EngineGetRPM();
		float up = sim.EngineGetRPMMax() * 0.7;
		if (m_iButtons & TURBO)
			up = sim.EngineGetRPMRedline();
		if (gas > 0 && m_fClutch > 0.95 && m_fPedal == 0 && speed > 1 && rpm >= up && gear + 1 < sim.GearboxGearsCount())
			Shift(sim, gear + 1, now);
		else if (gear > 2 && rpm < sim.EngineGetRPMMax() * 0.4)
			Shift(sim, gear - 1, now);
	}

	//------------------------------------------------------------------------------------------------
	void Release()
	{
		if (!m_Car || !m_Car.GetPilotCompartmentSlot() || m_Car.GetPilotCompartmentSlot().IsOccupied())
			return;

		VehicleWheeledSimulation sim = m_Car.GetSimulation();
		if (!sim || !sim.IsValid())
			return;
		sim.SetSteering(0);
		sim.SetThrottle(0);
		sim.SetBreak(0, m_Car.GetPersistentHandBrake());
		if (m_bStarting)
			m_Car.CancelStart();
	}
}

modded class GC_LobbyGameMode
{
	protected ref array<ref GC_SeatDrive> m_aGC_SeatDrives = {};

	//------------------------------------------------------------------------------------------------
	void GC_ReceiveDrive(GC_LobbyPlayerController player, CarControllerComponent car, vector axes, int buttons, int change, int assist, float pedal)
	{
		float now = GetWorld().GetWorldTime();
		foreach (GC_SeatDrive current : m_aGC_SeatDrives)
		{
			if (current.m_Car != car)
				continue;
			if (current.m_Player == player)
				current.Receive(axes, buttons, change, assist, pedal, now);
			return;
		}

		if (axes == vector.Zero && !(buttons & ~GC_SeatDrive.TURBO) && !change && !pedal)
			return;
		GC_SeatDrive drive = new GC_SeatDrive();
		drive.m_Player = player;
		drive.m_Car = car;
		drive.Receive(axes, buttons, change, assist, pedal, now);
		m_aGC_SeatDrives.Insert(drive);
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
