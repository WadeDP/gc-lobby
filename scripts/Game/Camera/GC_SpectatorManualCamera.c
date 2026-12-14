enum GC_ESpectatorCameraMode
{
	FREE,
	SHOULDER,
	FOLLOW = 3,
	MIRROR,
	NETWORK
}

class GC_SpectatorManualCameraClass : SCR_ManualCameraClass
{
}

//! GC Lobby-owned manual camera and canonical owner of client-local spectator modes.
//! The inherited ManualCameraBase component stack continues to own movement,
//! rotation, zoom and Follow attachment. Fixed-view modes apply their animated
//! world transform after that stack.
[EntityEditorProps(category: "GameScripted/Camera", description: "GC Lobby spectator manual camera", color: "0 255 255 255")]
class GC_SpectatorManualCamera : SCR_ManualCamera
{
	[Attribute("0.3", desc: "Helmet-camera lateral offset along the Camera bone's negative X axis.")]
	protected float m_fShoulderOffsetLateral;

	[Attribute("0.2", desc: "Helmet-camera distance behind the corrected Camera bone direction.")]
	protected float m_fShoulderOffsetBack;

	[Attribute("0.2", desc: "Helmet-camera vertical offset along the head's up axis.")]
	protected float m_fShoulderOffsetUp;

	protected GC_ESpectatorCameraMode m_eMode = GC_ESpectatorCameraMode.FREE;
	protected IEntity m_Target;
	protected int m_iTargetPlayerId = -1;
	protected int m_iManualInputReleaseFrames;
	protected SCR_MovementInertiaManualCameraComponent m_MovementInertia;
	protected SCR_RotationInertiaManualCameraComponent m_RotationInertia;
	protected SCR_CharacterCameraHandlerComponent m_EyeCameraHandler;
	protected bool m_bMovementInertiaWasEnabled;
	protected bool m_bRotationInertiaWasEnabled;
	protected bool m_bMirrorWasADS;
	protected BaseWeaponComponent m_MirrorADSWeapon;
	protected bool m_bMirrorActivatedSight;
	protected SCR_2DPIPSightsComponent m_MirrorPIPSights;
	protected CameraBase m_MirrorOverlayCamera;
	protected bool m_bMirrorDiagnosticsLogged;
	protected float m_fMirrorPreviousFOV;
	protected float m_fMirrorPreviousNearPlane;
	protected bool m_bMirrorFOVOverrideActive;
	protected bool m_bMirrorPositionStabilized;
	protected bool m_bMirrorRotationStabilized;
	protected vector m_vMirrorSmoothedLocalPosition;
	protected vector m_vMirrorSmoothedLocalForward;
	protected bool m_bMirrorHasPresentation;
	protected bool m_bMirrorADSTransitionActive;
	protected float m_fMirrorADSTransitionElapsed;
	protected float m_fMirrorADSTransitionDuration;
	protected vector m_vMirrorADSTransitionStartPosition;
	protected float m_fMirrorADSTransitionStartFOV;
	protected vector m_vMirrorLastWorldPosition;
	protected float m_fMirrorLastFOV;
	protected static AnimationTagID s_MirrorFPCameraTag = -1;
	protected static const float MIRROR_POSITION_STABILIZATION_SPEED = 6.0;
	protected static const float MIRROR_ROTATION_STABILIZATION_SPEED = 10.0;
	protected static const float SPECTATOR_NIGHT_MODE_MAX_SUN_STATE = 0.1;
	protected static const float SPECTATOR_NIGHT_MODE_EV = 2.0;
	protected static const float SPECTATOR_FILL_LIGHT_RADIUS = 100000.0;
	protected static const float SPECTATOR_FILL_LIGHT_LV = 32.0;
	protected bool m_bSpectatorNightModeEnabled;
	protected bool m_bSpectatorNightModeApplied;
	protected float m_fSpectatorNightModeAlpha = -1;
	protected BaseWorld m_SpectatorNightModeWorld;
	protected TimeAndWeatherManagerEntity m_SpectatorNightModeWeather;
	protected LightEntity m_SpectatorFillLight;
	protected bool m_bNetworkSnapshotReceived;
	protected vector m_aNetworkLastWorldView[4];
	protected ref GC_SpectatorSample m_NetworkSample;
	protected ref GC_SpectatorPose m_NetworkPose;
	protected float m_fNetworkFromLean;
	protected vector m_vNetworkFromOpticScales;
	protected float m_fNetworkStreamAge;
	protected float m_fNetworkSightWaitAge;
	protected float m_fNetworkInterpolationDuration = 0.033333;
	protected int m_iNetworkLastSequence = -1;
	protected float m_fNetworkInterpolationElapsed;
	protected float m_fNetworkSnapshotRate = 30.0;
	protected bool m_bNetworkFOVOverrideActive;
	protected float m_fNetworkPreviousFOV;
	protected float m_fNetworkFromFOV;
	protected float m_fNetworkToFOV;
	protected bool m_bNetworkIsADS;
	protected int m_iNetworkSightsIndex = -1;
	protected int m_iNetworkZoomIndex = -1;
	protected float m_fNetworkPIPFOV = -1;
	protected float m_fNetworkFromPIPFOV = -1;
	protected float m_fNetworkToPIPFOV = -1;
	protected BaseWeaponComponent m_NetworkSightsWeapon;
	protected int m_iNetworkPresentedSightsIndex = -1;
	protected int m_iNetworkPreviousSightsIndex = -1;
	protected bool m_bNetworkSightsOverrideActive;
	protected SCR_BaseVariableSightsFOVInfo m_NetworkVariableSights;
	protected int m_iNetworkPreviousZoomIndex = -1;
	protected bool m_bNetworkZoomOverrideActive;
	protected vector m_vNetworkFromPosition;
	protected vector m_vNetworkFromForward;
	protected vector m_vNetworkFromUp;
	protected vector m_vNetworkToPosition;
	protected vector m_vNetworkToForward;
	protected vector m_vNetworkToUp;

	//------------------------------------------------------------------------------------------------
	//! Preserve stock zoom consumers: the base lookup matches exact types only.
	override SCR_BaseManualCameraComponent FindCameraComponent(typename type)
	{
		if (type == SCR_ZoomManualCameraComponent)
			return super.FindCameraComponent(GC_SpectatorZoomCameraComponent);
		return super.FindCameraComponent(type);
	}

	//------------------------------------------------------------------------------------------------
	//! Admin target selection starts from a clear view of the character. Ordinary
	//! manual Follow still preserves the operator's existing offset and orientation.
	bool TryFollowPlayer(IEntity target)
	{
		if (!IsEligibleTarget(target) || !FindCameraComponent(SCR_AttachManualCameraComponent))
			return false;

		if (IsTeamView())
			return TrySetMode(GC_ESpectatorCameraMode.FOLLOW, target);

		vector cameraTransform[4];
		if (!GetFollowTransform(target, cameraTransform))
			return false;
		SetFreeMode();
		SetTransform(cameraTransform);
		return TrySetMode(GC_ESpectatorCameraMode.FOLLOW, target);
	}

	//------------------------------------------------------------------------------------------------
	protected bool GetFollowTransform(IEntity target, out vector cameraTransform[4])
	{
		vector targetTransform[4];
		target.GetWorldTransform(targetTransform);
		vector backward = -targetTransform[2];
		backward[1] = 0;
		if (backward.LengthSq() < 0.001)
			return false;
		backward.Normalize();

		vector boundsMin, boundsMax;
		target.GetBounds(boundsMin, boundsMax);
		vector focus = target.CoordToParent((boundsMin + boundsMax) * 0.5);
		vector offset = backward * 4 + "0 1 0";
		TraceParam trace = new TraceParam();
		trace.Start = focus;
		trace.End = focus + offset;
		trace.Exclude = target;
		trace.Flags = TraceFlags.WORLD | TraceFlags.ENTS;
		trace.LayerMask = TRACE_LAYER_CAMERA;
		float fraction = GetWorld().TraceMove(trace, null);
		if (fraction < 1)
			fraction = Math.Max(0, fraction - 0.2 / offset.Length());
		if (fraction * offset.Length() < 0.5)
			return false;

		vector position = focus + offset * fraction;
		Math3D.AnglesToMatrix((focus - position).VectorToAngles(), cameraTransform);
		cameraTransform[3] = position;
		return true;
	}

	//------------------------------------------------------------------------------------------------
	bool IsTeamView()
	{
		GC_LobbyManager manager = GC_LobbyManager.GetManager();
		return manager && manager.SpectatesTeammatesOnly();
	}

	//------------------------------------------------------------------------------------------------
	protected vector m_aBodyView[4];
	protected SCR_RotateManualCameraComponent m_BodyLook;
	protected bool m_bNetworkViewApplied;

	void SetBodyView(vector transform[4])
	{
		Math3D.MatrixCopy(transform, m_aBodyView);
		m_BodyLook = SCR_RotateManualCameraComponent.Cast(FindCameraComponent(SCR_RotateManualCameraComponent));
		SetTransform(m_aBodyView);
	}

	//------------------------------------------------------------------------------------------------
	void SetBodyPosition(vector position)
	{
		m_aBodyView[3] = position;
	}

	//------------------------------------------------------------------------------------------------
	//! Only run stock yaw/pitch input. No movement, zoom, orbit, or teleport components.
	protected void UpdateBodyView(float timeSlice)
	{
		InputManager input = GetGame().GetInputManager();
		if (m_BodyLook && IsInputEnabled() && GC_Lobby_SpectatorMenu.Cast(GetGame().GetMenuManager().GetTopMenu())
			&& (!input.IsUsingMouseAndKeyboard() || input.GetActionValue("ManualCameraRotate") > 0))
		{
			SCR_ManualCameraParam param = new SCR_ManualCameraParam(m_aBodyView, timeSlice, GetWorld(), GetVerticalFOV(), true, vector.Zero, EManualCameraFlag.ROTATE);
			m_BodyLook.EOnCameraFrame(param);
			param.ProcessTransform();
			Math3D.MatrixCopy(param.transform, m_aBodyView);
		}
		SetTransform(m_aBodyView);
	}

	//------------------------------------------------------------------------------------------------
	bool TrySetMode(GC_ESpectatorCameraMode mode, IEntity target = null)
	{
		if (mode == GC_ESpectatorCameraMode.FREE)
		{
			if (IsTeamView())
				return false;
			SetFreeMode();
			return true;
		}

		if ((mode != GC_ESpectatorCameraMode.SHOULDER && mode != GC_ESpectatorCameraMode.FOLLOW && mode != GC_ESpectatorCameraMode.MIRROR && mode != GC_ESpectatorCameraMode.NETWORK) || !IsEligibleTarget(target))
			return false;

		if (mode == GC_ESpectatorCameraMode.NETWORK)
		{
			PlayerManager networkPlayerManager = GetGame().GetPlayerManager();
			if (!networkPlayerManager || networkPlayerManager.GetPlayerIdFromControlledEntity(target) <= 0)
				return false;
		}

		SCR_AttachManualCameraComponent attachComponent = SCR_AttachManualCameraComponent.Cast(FindCameraComponent(SCR_AttachManualCameraComponent));
		if (attachComponent)
			attachComponent.Detach();
		else if (mode == GC_ESpectatorCameraMode.FOLLOW)
			return false;

		RestoreAttachedPresentation();

		// Follow uses the inherited manual-camera attachment pipeline. It keeps the
		// camera's current world orientation and offset, then applies movement in the
		// target-relative space without treating manual input as a detach request.
		if (mode == GC_ESpectatorCameraMode.FOLLOW && !IsTeamView())
		{
			if (m_MovementInertia)
				m_MovementInertia.SetEnabled(m_bMovementInertiaWasEnabled);
			if (m_RotationInertia)
				m_RotationInertia.SetEnabled(m_bRotationInertiaWasEnabled);
			m_MovementInertia = null;
			m_RotationInertia = null;

			m_Target = target;
			m_eMode = mode;
			m_iTargetPlayerId = -1;
			m_iManualInputReleaseFrames = 0;
			PlayerManager followPlayerManager = GetGame().GetPlayerManager();
			if (followPlayerManager)
				m_iTargetPlayerId = followPlayerManager.GetPlayerIdFromControlledEntity(target);

			if (!attachComponent.AttachTo(target))
			{
				SetFreeMode();
				return false;
			}

			PrintFormat("GC | Spectator Camera | follow mode entered: target=%1 player=%2", target, m_iTargetPlayerId);
			return true;
		}

		if (m_eMode == GC_ESpectatorCameraMode.FREE || m_eMode == GC_ESpectatorCameraMode.FOLLOW)
		{
			m_MovementInertia = SCR_MovementInertiaManualCameraComponent.Cast(FindCameraComponent(SCR_MovementInertiaManualCameraComponent));
			if (m_MovementInertia)
			{
				m_bMovementInertiaWasEnabled = m_MovementInertia.IsEnabled() != 0;
				m_MovementInertia.SetEnabled(false);
			}

			m_RotationInertia = SCR_RotationInertiaManualCameraComponent.Cast(FindCameraComponent(SCR_RotationInertiaManualCameraComponent));
			if (m_RotationInertia)
			{
				m_bRotationInertiaWasEnabled = m_RotationInertia.IsEnabled() != 0;
				m_RotationInertia.SetEnabled(false);
			}
		}

		m_Target = target;
		m_eMode = mode;
		m_iTargetPlayerId = -1;
		m_iManualInputReleaseFrames = 0;
		PlayerManager playerManager = GetGame().GetPlayerManager();
		if (playerManager)
			m_iTargetPlayerId = playerManager.GetPlayerIdFromControlledEntity(target);

		if (mode == GC_ESpectatorCameraMode.MIRROR || mode == GC_ESpectatorCameraMode.NETWORK)
		{
			m_EyeCameraHandler = SCR_CharacterCameraHandlerComponent.Cast(target.FindComponent(SCR_CharacterCameraHandlerComponent));
			if (m_EyeCameraHandler)
				m_EyeCameraHandler.OnAlphatestChange(255);
		}

		if (mode == GC_ESpectatorCameraMode.MIRROR)
		{
			m_fMirrorPreviousFOV = GetVerticalFOV();
			m_fMirrorPreviousNearPlane = GetNearPlane();
			m_bMirrorFOVOverrideActive = true;
			SetNearPlane(0.0125);
			m_bMirrorPositionStabilized = false;
			m_bMirrorRotationStabilized = false;
			m_bMirrorHasPresentation = false;
			m_bMirrorADSTransitionActive = false;
			m_bMirrorDiagnosticsLogged = false;
			CharacterAnimationComponent mirrorAnimation = CharacterAnimationComponent.Cast(target.FindComponent(CharacterAnimationComponent));
			m_bMirrorWasADS = mirrorAnimation && mirrorAnimation.IsWeaponADSTag();
			PrintFormat("GC | Spectator Camera | mirror state: ads=%1 target=%2 player=%3", m_bMirrorWasADS, target, m_iTargetPlayerId);
		}
		else if (mode == GC_ESpectatorCameraMode.NETWORK)
		{
			GC_LobbyPlayerController localController = GC_LobbyPlayerController.Cast(GetGame().GetPlayerController());
			m_NetworkPose = new GC_SpectatorPose();
			if (!localController || m_iTargetPlayerId <= 0 || !m_NetworkPose.Attach(ChimeraCharacter.Cast(target)))
			{
				Print("GC | Spectator Camera | network presentation unavailable for target", LogLevel.WARNING);
				SetFreeMode();
				return false;
			}

			// Keep the camera in the character's native hierarchy so render-time
			// parent motion is shared with its first-person weapon.
			GetWorldCameraTransform(m_aNetworkLastWorldView);
			target.AddChild(this, -1, EAddChildFlags.AUTO_TRANSFORM);
			if (GetParent() != target)
			{
				SetFreeMode();
				return false;
			}

			m_bNetworkSnapshotReceived = false;
			m_iNetworkLastSequence = -1;
			m_fNetworkInterpolationElapsed = 0;
			m_fNetworkSnapshotRate = localController.GetNetworkCameraUpdateRate();
			m_fNetworkInterpolationDuration = 1.0 / m_fNetworkSnapshotRate;
			m_fNetworkStreamAge = 0;
			m_fNetworkPreviousFOV = GetVerticalFOV();
			m_bNetworkFOVOverrideActive = true;
			localController.RequestNetworkCameraStream(m_iTargetPlayerId);
		}

		m_bNetworkViewApplied = false;
		UpdateAttachedTransform(0);
		if (m_eMode != mode || m_Target != target)
			return false;

		PrintFormat("GC | Spectator Camera | attached mode entered: mode=%1 target=%2 player=%3", mode, target, m_iTargetPlayerId);
		return true;
	}

	void SetFreeMode()
	{
		if (m_eMode == GC_ESpectatorCameraMode.FREE && !m_Target && !m_EyeCameraHandler)
			return;

		RestoreAttachedPresentation();
		SCR_AttachManualCameraComponent attachComponent = SCR_AttachManualCameraComponent.Cast(FindCameraComponent(SCR_AttachManualCameraComponent));
		if (attachComponent)
			attachComponent.Detach();

		m_eMode = GC_ESpectatorCameraMode.FREE;
		if (IsTeamView())
			SetTransform(m_aBodyView);
		m_Target = null;
		m_iTargetPlayerId = -1;
		m_iManualInputReleaseFrames = 0;

		if (m_MovementInertia)
			m_MovementInertia.SetEnabled(m_bMovementInertiaWasEnabled);
		if (m_RotationInertia)
			m_RotationInertia.SetEnabled(m_bRotationInertiaWasEnabled);
		m_MovementInertia = null;
		m_RotationInertia = null;
		Print("GC | Spectator Camera | free camera entered");
	}

	//! Routes map-selected world positions through the stock manual-camera
	//! teleport component inherited from ManualCameraBase.
	bool TeleportToWorldPosition(vector position, bool forceDefaultDistance = false)
	{
		if (IsTeamView())
			return false;
		SCR_TeleportToCursorManualCameraComponent teleportComponent = SCR_TeleportToCursorManualCameraComponent.Cast(FindCameraComponent(SCR_TeleportToCursorManualCameraComponent));
		if (!teleportComponent)
			return false;

		SetFreeMode();
		return teleportComponent.TeleportCamera(position, forceDefaultDistance, false);
	}

	//! Snaps the free camera to a character's animated eye position, pitch, and
	//! roll while retaining the spectator's current horizontal heading.
	bool TeleportToEntityEye(IEntity target)
	{
		if (IsTeamView() || !IsEligibleTarget(target))
			return false;

		Animation animation = target.GetAnimation();
		if (!animation)
			return false;

		vector targetTransform[4];
		target.GetWorldTransform(targetTransform);
		vector eyeCameraTransform[4];
		if (!GetEyeCameraTransform(animation, targetTransform, eyeCameraTransform))
			return false;

		vector eyeRotation[3] = {eyeCameraTransform[0], eyeCameraTransform[1], eyeCameraTransform[2]};
		vector eyeAngles;
		Math3D.MatrixToAnglesAndScale(eyeRotation, eyeAngles);
		vector currentAngles = GetYawPitchRoll();
		eyeAngles[0] = currentAngles[0];
		vector eyePosition = eyeCameraTransform[3];
		Math3D.AnglesToMatrix(eyeAngles, eyeCameraTransform);
		eyeCameraTransform[3] = eyePosition;

		SetFreeMode();
		SetTransform(eyeCameraTransform);
		return true;
	}

	protected void RestoreAttachedPresentation()
	{
		if (m_eMode == GC_ESpectatorCameraMode.NETWORK)
		{
			GC_LobbyPlayerController localController = GC_LobbyPlayerController.Cast(GetGame().GetPlayerController());
			if (localController)
				localController.StopNetworkCameraStream();

			Detach();
		}

		RestoreNetworkSightPresentation();
		if (m_NetworkPose)
		{
			m_NetworkPose.Detach();
			m_NetworkPose = null;
		}

		if (m_bMirrorFOVOverrideActive)
		{
			SetVerticalFOV(m_fMirrorPreviousFOV);
			SetNearPlane(m_fMirrorPreviousNearPlane);
			m_bMirrorFOVOverrideActive = false;
		}
		if (m_bNetworkFOVOverrideActive)
		{
			SetVerticalFOV(m_fNetworkPreviousFOV);
			m_bNetworkFOVOverrideActive = false;
		}

		if (m_EyeCameraHandler)
			m_EyeCameraHandler.OnAlphatestChange(0);

		m_EyeCameraHandler = null;

		m_bMirrorWasADS = false;
		m_bMirrorDiagnosticsLogged = false;
		m_bMirrorPositionStabilized = false;
		m_bMirrorRotationStabilized = false;
		m_bMirrorHasPresentation = false;
		m_bMirrorADSTransitionActive = false;
		m_bNetworkSnapshotReceived = false;
		m_NetworkSample = null;
		m_fNetworkSightWaitAge = 0;
		m_iNetworkLastSequence = -1;
		m_fNetworkInterpolationElapsed = 0;
		m_bNetworkIsADS = false;
		m_iNetworkSightsIndex = -1;
		m_iNetworkZoomIndex = -1;
		m_fNetworkPIPFOV = -1;
		m_fNetworkFromPIPFOV = -1;
		m_fNetworkToPIPFOV = -1;
	}

	protected void RestoreMirrorSightPresentation()
	{
		CameraManager cameraManager = GetGame().GetCameraManager();
		if (m_MirrorOverlayCamera && cameraManager && cameraManager.GetOverlayCamera() == m_MirrorOverlayCamera)
			cameraManager.SetOverlayCamera(null);

		m_MirrorOverlayCamera = null;

		if (m_MirrorPIPSights && m_MirrorPIPSights.IsPIPEnabled())
			m_MirrorPIPSights.SetPIPEnabled(false);

		m_MirrorPIPSights = null;

		if (m_MirrorADSWeapon && m_bMirrorActivatedSight && m_MirrorADSWeapon.IsSightADSActive())
			m_MirrorADSWeapon.SightADSDeactivated();

		m_MirrorADSWeapon = null;
		m_bMirrorActivatedSight = false;
	}

	protected void RestoreNetworkSightPresentation()
	{
		RestoreMirrorSightPresentation();

		if (m_NetworkVariableSights && m_bNetworkZoomOverrideActive)
			SetNetworkVariableSightsIndex(m_NetworkVariableSights, m_iNetworkPreviousZoomIndex);

		m_NetworkVariableSights = null;
		m_iNetworkPreviousZoomIndex = -1;
		m_bNetworkZoomOverrideActive = false;

		if (m_NetworkSightsWeapon && m_bNetworkSightsOverrideActive)
			m_NetworkSightsWeapon.SetSights(m_iNetworkPreviousSightsIndex);

		m_NetworkSightsWeapon = null;
		m_iNetworkPresentedSightsIndex = -1;
		m_iNetworkPreviousSightsIndex = -1;
		m_bNetworkSightsOverrideActive = false;
	}

	protected void SetMirrorOverlayCamera(CameraBase overlayCamera)
	{
		if (m_MirrorOverlayCamera == overlayCamera)
			return;

		CameraManager cameraManager = GetGame().GetCameraManager();
		if (!cameraManager)
		{
			m_MirrorOverlayCamera = null;
			return;
		}

		if (m_MirrorOverlayCamera && cameraManager.GetOverlayCamera() == m_MirrorOverlayCamera)
			cameraManager.SetOverlayCamera(null);

		m_MirrorOverlayCamera = overlayCamera;
		if (m_MirrorOverlayCamera)
			cameraManager.SetOverlayCamera(m_MirrorOverlayCamera);
	}

	void ~GC_SpectatorManualCamera()
	{
		// Native parent deletion can remove this local child before our next
		// post-frame. Intentional destruction first enters FREE and does not recover.
		if (m_eMode == GC_ESpectatorCameraMode.NETWORK && GC_LobbyGameMode.GetGameMode())
		{
			GC_LobbyPlayerController controller = GC_LobbyPlayerController.Cast(GetGame().GetPlayerController());
			if (controller)
				controller.GC_OnSpectatorCameraDeleted(this, m_aNetworkLastWorldView[3], m_aNetworkLastWorldView[2], m_aNetworkLastWorldView[1]);
		}
		RestoreSpectatorNightMode();
		RestoreAttachedPresentation();
	}

	bool SetSpectatorNightModeEnabled(bool enabled)
	{
		if (!enabled)
		{
			m_bSpectatorNightModeEnabled = false;
			RestoreSpectatorNightMode();
			return true;
		}

		if (!m_SpectatorNightModeWorld)
			m_SpectatorNightModeWorld = GetWorld();

		if (!m_SpectatorFillLight)
		{
			m_SpectatorFillLight = LightEntity.CreateLight(
				LightType.AMBIENT,
				LightFlags.DIFFUSE_ONLY,
				SPECTATOR_FILL_LIGHT_RADIUS,
				Color.FromInt(Color.WHITE),
				SPECTATOR_FILL_LIGHT_LV,
				GetOrigin());
			if (!m_SpectatorFillLight)
				return false;

			m_SpectatorFillLight.SetCastShadow(false);
		}

		ChimeraWorld chimeraWorld = ChimeraWorld.CastFrom(m_SpectatorNightModeWorld);
		if (chimeraWorld)
			m_SpectatorNightModeWeather = chimeraWorld.GetTimeAndWeatherManager();

		m_bSpectatorNightModeEnabled = true;
		m_fSpectatorNightModeAlpha = -1;
		UpdateSpectatorNightMode();
		return true;
	}

	GC_ESpectatorCameraMode GetMode()
	{
		return m_eMode;
	}

	IEntity GetTarget()
	{
		return m_Target;
	}

	//------------------------------------------------------------------------------------------------
	//! Only this active optic is updated after the network camera has been applied.
	bool OwnsNetworkPIPSight(SCR_2DPIPSightsComponent sights)
	{
		return m_eMode == GC_ESpectatorCameraMode.NETWORK && m_bNetworkIsADS
			&& m_MirrorPIPSights == sights && IsEligibleTarget(m_Target);
	}

	override protected void EOnPostFrame(IEntity owner, float timeSlice)
	{
		// Restricted views never run the native fly, attach or cursor-teleport stack,
		// including the frames between losing a target and streaming its replacement.
		bool locked = IsTeamView();
		if (!locked)
			super.EOnPostFrame(owner, timeSlice);
		UpdateSpectatorNightMode();

		if (m_eMode == GC_ESpectatorCameraMode.FREE)
		{
			if (locked)
				UpdateBodyView(timeSlice);
			return;
		}

		if (!IsEligibleTarget(m_Target))
		{
			SetFreeMode();
			return;
		}

		PlayerManager playerManager = GetGame().GetPlayerManager();
		if (m_iTargetPlayerId > 0 && (!playerManager || playerManager.GetPlayerControlledEntity(m_iTargetPlayerId) != m_Target))
		{
			SetFreeMode();
			return;
		}

		if (locked)
		{
			UpdateAttachedTransform(timeSlice);
			return;
		}

		// The native attachment component has already updated the camera before this
		// entity post-frame. Follow deliberately accepts movement and look input.
		if (m_eMode == GC_ESpectatorCameraMode.FOLLOW)
			return;

		// Network first person is a locked remote view. Spectator look or movement
		// input must not cancel the stream before its camera samples can be evaluated.
		if (m_eMode == GC_ESpectatorCameraMode.NETWORK)
		{
			UpdateAttachedTransform(timeSlice);
			return;
		}

		// Context-menu mouse input can remain in the native manual-camera pipeline
		// for a few frames after activation. Arm cancellation only after two clean
		// frames, then use the base camera's canonical manual-input signal.
		bool manualInput = IsManualInput();
		if (m_iManualInputReleaseFrames < 2)
		{
			if (manualInput)
				m_iManualInputReleaseFrames = 0;
			else
				m_iManualInputReleaseFrames++;
		}
		else if (manualInput)
		{
			SetFreeMode();
			return;
		}

		UpdateAttachedTransform(timeSlice);
	}

	protected void UpdateSpectatorNightMode()
	{
		if (!m_bSpectatorNightModeEnabled || !m_SpectatorNightModeWorld || !m_SpectatorNightModeWeather)
			return;

		vector sunDirection;
		vector moonDirection;
		float moonPhase;
		m_SpectatorNightModeWeather.GetCurrentSunMoonDirAndPhase(sunDirection, moonDirection, moonPhase);
		float alpha = Math.Clamp(sunDirection[1] / SPECTATOR_NIGHT_MODE_MAX_SUN_STATE, 0, 1);
		if (alpha == m_fSpectatorNightModeAlpha)
			return;

		m_fSpectatorNightModeAlpha = alpha;
		m_SpectatorNightModeWorld.AdjustCameraEV(0, Math.Lerp(0, SPECTATOR_NIGHT_MODE_EV, alpha));
		m_bSpectatorNightModeApplied = true;
	}

	protected void RestoreSpectatorNightMode()
	{
		if (m_bSpectatorNightModeApplied && m_SpectatorNightModeWorld)
			m_SpectatorNightModeWorld.AdjustCameraEV(0, 0);
		if (m_SpectatorFillLight)
		{
			delete m_SpectatorFillLight;
			m_SpectatorFillLight = null;
		}

		m_bSpectatorNightModeApplied = false;
		m_fSpectatorNightModeAlpha = -1;
	}

	protected void UpdateAttachedTransform(float timeSlice)
	{
		if (m_eMode == GC_ESpectatorCameraMode.FOLLOW)
		{
			vector thirdPerson[4];
			if (GetFollowTransform(m_Target, thirdPerson))
			{
				SetTransform(thirdPerson);
				return;
			}
			// In tight spaces use the shoulder pose instead of clipping through walls.
		}

		if (m_eMode == GC_ESpectatorCameraMode.NETWORK)
		{
			UpdateNetworkTransform(timeSlice);
			// A sample can arrive before its view is usable. Do not ride the target's
			// parent transform until the first valid network frame is actually applied.
			if (!m_bNetworkViewApplied && IsTeamView())
				SetWorldTransform(m_aBodyView);
			return;
		}

		if (m_eMode == GC_ESpectatorCameraMode.MIRROR)
		{
			UpdateMirrorTransform(timeSlice);
			return;
		}

		Animation animation = m_Target.GetAnimation();
		if (!animation)
		{
			SetFreeMode();
			return;
		}

		vector targetTransform[4];
		m_Target.GetWorldTransform(targetTransform);

		vector positionBoneTransform[4];
		if (!animation.GetBoneMatrix(animation.GetBoneIndex("Camera"), positionBoneTransform))
		{
			SetFreeMode();
			return;
		}

		vector positionBoneWorldTransform[4];
		Math3D.MatrixMultiply4(targetTransform, positionBoneTransform, positionBoneWorldTransform);

		// Character bones and cameras face along opposite Z axes. This conversion
		// changes only the basis; attached modes add no aim angles or look-at logic.
		vector headBoneTransform[4];
		if (!animation.GetBoneMatrix(animation.GetBoneIndex("Head"), headBoneTransform))
		{
			SetFreeMode();
			return;
		}

		vector headWorldTransform[4];
		Math3D.MatrixMultiply4(targetTransform, headBoneTransform, headWorldTransform);
		vector cameraAxisTransform[3] = { "1 0 0", "0 1 0", "0 0 -1" };
		vector cameraTransform[4];
		Math3D.MatrixMultiply3(headWorldTransform, cameraAxisTransform, cameraTransform);

		cameraTransform[3] = positionBoneWorldTransform[3]
			+ cameraTransform[1] * m_fShoulderOffsetUp
			- cameraTransform[2] * m_fShoulderOffsetBack
			- cameraTransform[0] * m_fShoulderOffsetLateral;

		// SCR_ManualCamera processes and stores a local transform. This camera is a
		// root entity, so its local transform is also the authored world transform.
		// Apply immediately every frame; GC Lobby intentionally keeps no target-switch
		// easing because spectator camera interpolation is explicitly disabled.
		SetTransform(cameraTransform);
	}

	void ReceiveNetworkCameraTransform(int targetPlayerId, RplId characterId, GC_SpectatorSample sample)
	{
		if (m_eMode != GC_ESpectatorCameraMode.NETWORK || targetPlayerId != m_iTargetPlayerId || !sample || !sample.IsValid() || sample.m_iSequence <= m_iNetworkLastSequence)
			return;
		RplComponent characterReplication = RplComponent.Cast(Replication.FindItem(characterId));
		if (!characterReplication || characterReplication.GetEntity() != m_Target)
			return;

		float previousBlend = GetNetworkInterpolationBlend();
		if (m_NetworkSample)
		{
			float interval = (sample.m_fSampleTime - m_NetworkSample.m_fSampleTime) * 0.001;
			if (interval <= 0)
				return;
			m_fNetworkFromLean = Math.Lerp(m_fNetworkFromLean, m_NetworkSample.m_fLean, previousBlend);
			m_vNetworkFromOpticScales = vector.Lerp(m_vNetworkFromOpticScales,
				Vector(m_NetworkSample.m_fOpticReticleScale, m_NetworkSample.m_fOpticEdgeScale, 0), previousBlend);
			m_fNetworkInterpolationDuration = Math.Clamp(interval, 0.001, 0.25);
		}
		else
		{
			m_fNetworkFromLean = sample.m_fLean;
			m_vNetworkFromOpticScales = Vector(sample.m_fOpticReticleScale, sample.m_fOpticEdgeScale, 0);
		}
		m_NetworkSample = sample;
		m_fNetworkStreamAge = 0;
		int sequence = sample.m_iSequence;
		vector position = sample.m_vCameraOffset;
		vector forward = sample.m_vCameraForward;
		vector up = sample.m_vCameraUp;
		vector lensState = sample.m_vLensState;
		bool isADS = (sample.m_iFlags & GC_SpectatorSample.FLAG_ADS) != 0;
		int sightState = sample.m_iSightState;

		m_iNetworkLastSequence = sequence;
		int previousSightsIndex = m_iNetworkSightsIndex;
		float fov = lensState[0];
		m_bNetworkIsADS = isADS;
		m_fNetworkPIPFOV = lensState[1];
		if (isADS)
		{
			m_iNetworkSightsIndex = sightState / GC_LobbyPlayerController.NETWORK_CAMERA_SIGHT_STATE_SCALE - 1;
			m_iNetworkZoomIndex = sightState % GC_LobbyPlayerController.NETWORK_CAMERA_SIGHT_STATE_SCALE - 1;
		}
		else
		{
			m_iNetworkSightsIndex = -1;
			m_iNetworkZoomIndex = -1;
		}
		if (m_bNetworkSnapshotReceived && m_iNetworkSightsIndex != previousSightsIndex)
			m_bNetworkSnapshotReceived = false;

		if (!m_bNetworkSnapshotReceived)
		{
			m_vNetworkFromPosition = position;
			m_vNetworkFromForward = forward;
			m_vNetworkFromUp = up;
			m_fNetworkFromFOV = fov;
			m_fNetworkFromPIPFOV = m_fNetworkPIPFOV;
			m_bNetworkSnapshotReceived = true;
		}
		else
		{
			float blend = previousBlend;
			vector currentTransform[4];
			BuildNetworkTransform(blend, currentTransform);
			m_vNetworkFromPosition = currentTransform[3];
			m_vNetworkFromForward = currentTransform[2];
			m_vNetworkFromUp = currentTransform[1];
			m_fNetworkFromFOV = Math.Lerp(m_fNetworkFromFOV, m_fNetworkToFOV, blend);
			if (m_fNetworkFromPIPFOV > 0 && m_fNetworkToPIPFOV > 0 && m_fNetworkPIPFOV > 0)
				m_fNetworkFromPIPFOV = Math.Lerp(m_fNetworkFromPIPFOV, m_fNetworkToPIPFOV, blend);
			else
				m_fNetworkFromPIPFOV = m_fNetworkPIPFOV;
		}

		m_vNetworkToPosition = position;
		m_vNetworkToForward = forward;
		m_vNetworkToUp = up;
		m_fNetworkToFOV = fov;
		m_fNetworkToPIPFOV = m_fNetworkPIPFOV;
		m_fNetworkInterpolationElapsed = 0;
	}

	protected void UpdateNetworkTransform(float timeSlice)
	{
		m_fNetworkStreamAge += timeSlice;
		if (m_fNetworkStreamAge > 2.0)
		{
			Print("GC | Spectator Camera | network stream expired", LogLevel.WARNING);
			SetFreeMode();
			return;
		}
		if (!m_bNetworkSnapshotReceived)
			return;

		m_fNetworkInterpolationElapsed += timeSlice;
		float blend = GetNetworkInterpolationBlend();
		m_NetworkPose.Apply(m_NetworkSample.m_iStance,
			Math.Lerp(m_fNetworkFromLean, m_NetworkSample.m_fLean, blend),
			m_bNetworkIsADS, (m_NetworkSample.m_iFlags & GC_SpectatorSample.FLAG_RAISED) != 0);
		UpdateNetworkSightPresentation();
		vector cameraTransform[4];
		BuildNetworkTransform(blend, cameraTransform);
		vector targetTransform[4];
		m_Target.GetWorldTransform(targetTransform);
		vector localPosition = cameraTransform[3].InvMultiply3(targetTransform);
		if (m_bNetworkIsADS)
		{
			BaseWeaponManagerComponent weaponManager = BaseWeaponManagerComponent.Cast(m_Target.FindComponent(BaseWeaponManagerComponent));
			vector sightTransform[4], modelCamera[4];
			float sightFOV;
			if (!weaponManager || !m_NetworkSightsWeapon || weaponManager.GetCurrentWeapon() != m_NetworkSightsWeapon
				|| weaponManager.GetCurrentSightsIndex() != m_iNetworkSightsIndex
				|| !weaponManager.GetCurrentSightsCameraTransform(sightTransform, sightFOV))
			{
				// Equipment replication can arrive after its camera sample. Wait for
				// that selected sight without applying its offset to a different optic.
				m_fNetworkSightWaitAge += timeSlice;
				if (m_fNetworkSightWaitAge > 2.0)
				{
					Print("GC | Spectator Camera | network ADS sight transform unavailable", LogLevel.WARNING);
					SetFreeMode();
				}
				return;
			}
			// Position follows this proxy's sight frame. Keep the owner's world
			// view rotation: a remote animation must not rotate an otherwise steady eye.
			Math3D.MatrixMultiply4(sightTransform, cameraTransform, modelCamera);
			localPosition = modelCamera[3];
		}
		m_fNetworkSightWaitAge = 0;

		float renderedFOV = Math.Lerp(m_fNetworkFromFOV, m_fNetworkToFOV, blend);
		float renderedPIPFOV = Math.Lerp(m_fNetworkFromPIPFOV, m_fNetworkToPIPFOV, blend);
		SetVerticalFOV(renderedFOV);
		// Convert only rotation into the native parent's frame. Position has
		// remained in model space throughout, including sight-relative ADS.
		Math3D.MatrixInvMultiply3(targetTransform, cameraTransform, cameraTransform);
		cameraTransform[3] = localPosition;
		SetLocalTransform(cameraTransform);
		// Commit this frame's view before the optic reads it. The manual camera's
		// component update ran before this network presentation update.
		ApplyTransform(timeSlice);
		m_bNetworkViewApplied = true;
		GetWorldCameraTransform(m_aNetworkLastWorldView);

		if (m_MirrorPIPSights && m_MirrorPIPSights.IsPIPEnabled())
			m_MirrorPIPSights.GC_UpdateSpectatorPIP(timeSlice, renderedPIPFOV,
				Math.Lerp(m_vNetworkFromOpticScales[0], m_NetworkSample.m_fOpticReticleScale, blend),
				Math.Lerp(m_vNetworkFromOpticScales[1], m_NetworkSample.m_fOpticEdgeScale, blend));
	}

	protected void UpdateNetworkSightPresentation()
	{
		if (!m_bNetworkIsADS || m_iNetworkSightsIndex < 0)
		{
			RestoreNetworkSightPresentation();
			return;
		}

		BaseWeaponManagerComponent weaponManager = BaseWeaponManagerComponent.Cast(m_Target.FindComponent(BaseWeaponManagerComponent));
		BaseWeaponComponent weapon;
		if (weaponManager)
			weapon = weaponManager.GetCurrentWeapon();
		if (!weapon || !weapon.GetSightsAt(m_iNetworkSightsIndex))
		{
			RestoreNetworkSightPresentation();
			return;
		}

		if (weapon != m_NetworkSightsWeapon || m_iNetworkSightsIndex != m_iNetworkPresentedSightsIndex)
		{
			RestoreNetworkSightPresentation();
			m_NetworkSightsWeapon = weapon;
			m_iNetworkPresentedSightsIndex = m_iNetworkSightsIndex;
			m_iNetworkPreviousSightsIndex = weaponManager.GetCurrentSightsIndex();
			if (m_iNetworkPreviousSightsIndex != m_iNetworkSightsIndex)
			{
				if (!weapon.SetSights(m_iNetworkSightsIndex))
				{
					m_NetworkSightsWeapon = null;
					m_iNetworkPresentedSightsIndex = -1;
					m_iNetworkPreviousSightsIndex = -1;
					return;
				}

				m_bNetworkSightsOverrideActive = true;
			}
		}

		if (!weapon.IsSightADSActive())
		{
			weapon.SightADSActivated();
			m_MirrorADSWeapon = weapon;
			m_bMirrorActivatedSight = true;
		}

		BaseSightsComponent sights = weapon.GetSightsAt(m_iNetworkSightsIndex);
		SCR_BaseVariableSightsFOVInfo variableSights = SCR_BaseVariableSightsFOVInfo.Cast(sights.GetFOVInfo());
		if (variableSights != m_NetworkVariableSights)
		{
			if (m_NetworkVariableSights && m_bNetworkZoomOverrideActive)
				SetNetworkVariableSightsIndex(m_NetworkVariableSights, m_iNetworkPreviousZoomIndex);

			m_NetworkVariableSights = variableSights;
			m_iNetworkPreviousZoomIndex = -1;
			m_bNetworkZoomOverrideActive = false;
			if (m_NetworkVariableSights)
				m_iNetworkPreviousZoomIndex = m_NetworkVariableSights.GetCurrentIndex();
		}

		if (m_NetworkVariableSights && m_iNetworkZoomIndex >= 0 && m_NetworkVariableSights.GetCurrentIndex() != m_iNetworkZoomIndex)
		{
			if (SetNetworkVariableSightsIndex(m_NetworkVariableSights, m_iNetworkZoomIndex))
				m_bNetworkZoomOverrideActive = true;
		}

		SCR_2DPIPSightsComponent pipSights = SCR_2DPIPSightsComponent.Cast(sights);
		if (pipSights && m_fNetworkPIPFOV > 0)
		{
			if (m_MirrorPIPSights != pipSights)
			{
				if (m_MirrorPIPSights && m_MirrorPIPSights.IsPIPEnabled())
					m_MirrorPIPSights.SetPIPEnabled(false);

				m_MirrorPIPSights = pipSights;
			}

			if (!pipSights.IsPIPEnabled())
				pipSights.SetPIPEnabled(true);

			CameraBase pipCamera = pipSights.GetPIPCamera();
			if (pipCamera)
				SetMirrorOverlayCamera(pipCamera);
		}
		else
		{
			if (m_MirrorPIPSights && m_MirrorPIPSights.IsPIPEnabled())
				m_MirrorPIPSights.SetPIPEnabled(false);

			m_MirrorPIPSights = null;
			SetMirrorOverlayCamera(null);
		}
	}

	protected bool SetNetworkVariableSightsIndex(SCR_BaseVariableSightsFOVInfo variableSights, int targetIndex)
	{
		if (!variableSights || targetIndex < 0 || targetIndex >= variableSights.GetCount())
			return false;

		int count = variableSights.GetCount();
		for (int i = 0; i < count && variableSights.GetCurrentIndex() != targetIndex; i++)
		{
			if (!variableSights.SetNext())
				break;
		}

		return variableSights.GetCurrentIndex() == targetIndex;
	}

	protected float GetNetworkInterpolationBlend()
	{
		return Math.Clamp(m_fNetworkInterpolationElapsed / m_fNetworkInterpolationDuration, 0.0, 1.0);
	}

	protected void BuildNetworkTransform(float blend, out vector cameraTransform[4])
	{
		vector forward = vector.Lerp(m_vNetworkFromForward, m_vNetworkToForward, blend);
		vector up = vector.Lerp(m_vNetworkFromUp, m_vNetworkToUp, blend);
		forward.Normalize();
		up.Normalize();
		Math3D.DirectionAndUpMatrix(forward, up, cameraTransform);
		cameraTransform[3] = vector.Lerp(m_vNetworkFromPosition, m_vNetworkToPosition, blend);
	}

	//! Remote character controllers do not expose their owner-local look input.
	//! The animated head and eye bones are the authoritative presentation that is
	//! actually available on a spectator proxy.
	protected bool GetEyeCameraTransform(Animation animation, vector targetTransform[4], out vector cameraTransform[4])
	{
		vector eyeBoneTransform[4];
		if (!animation.GetBoneMatrix(animation.GetBoneIndex("leftEye"), eyeBoneTransform))
			return false;

		vector eyeBoneWorldTransform[4];
		Math3D.MatrixMultiply4(targetTransform, eyeBoneTransform, eyeBoneWorldTransform);

		vector headBoneTransform[4];
		if (!animation.GetBoneMatrix(animation.GetBoneIndex("Head"), headBoneTransform))
			return false;

		vector headWorldTransform[4];
		Math3D.MatrixMultiply4(targetTransform, headBoneTransform, headWorldTransform);
		vector cameraAxisTransform[3] = { "1 0 0", "0 1 0", "0 0 -1" };
		Math3D.MatrixMultiply3(headWorldTransform, cameraAxisTransform, cameraTransform);
		cameraTransform[3] = eyeBoneWorldTransform[3];
		return true;
	}

	//! Reconstructs the remote first-person transform from state available on a
	//! non-owning proxy. The dynamic Camera/Head bone supplies only attachment
	//! position using the same offset and direct-bone mode as the stock first-person
	//! camera. The animated Head bone supplies the complete camera rotation so remote
	//! freelook follows the presented head instead of unavailable owner-local input.
	protected bool GetMirrorFirstPersonTransform(Animation animation, CharacterAnimationComponent characterAnimation, vector targetTransform[4], float timeSlice, out vector cameraTransform[4])
	{
		if (s_MirrorFPCameraTag == -1)
			s_MirrorFPCameraTag = GameAnimationUtils.RegisterAnimationTag("TagFPCamera");

		string anchorBoneName = "Head";
		if (characterAnimation.IsPrimaryTag(s_MirrorFPCameraTag))
			anchorBoneName = "Camera";

		TNodeId anchorBoneIndex = animation.GetBoneIndex(anchorBoneName);
		if (anchorBoneIndex == -1)
			return false;

		CharacterHeadAimingComponent headAiming = CharacterHeadAimingComponent.Cast(m_Target.FindComponent(CharacterHeadAimingComponent));
		if (!headAiming)
			return false;

		vector stockFirstPersonTransform[4];
		vector stockOffset = "0 0.03 -0.07";
		vector zeroRotation = vector.Zero;
		headAiming.GetLookTransformationLS(anchorBoneIndex, EDirectBoneMode.RelativePosition, stockOffset, zeroRotation, stockFirstPersonTransform);

		// Match CharacterCamera1stPerson's character-pitch composition before the
		// native camera pipeline attaches the result to the selected direct bone.
		vector characterPitch = vector.Zero;
		characterPitch[1] = m_Target.GetLocalYawPitchRoll()[1];
		vector characterPitchTransform[4];
		Math3D.AnglesToMatrix(characterPitch, characterPitchTransform);
		Math3D.MatrixMultiply4(characterPitchTransform, stockFirstPersonTransform, stockFirstPersonTransform);

		// CharacterCamera1stPerson returns this transform relative to its selected
		// direct bone. The native player-camera pipeline applies that bone later;
		// mirror mode must perform the same composition explicitly.
		vector anchorBoneTransform[4];
		if (!animation.GetBoneMatrix(anchorBoneIndex, anchorBoneTransform))
			return false;

		vector stockFirstPersonModelTransform[4];
		Math3D.MatrixMultiply4(anchorBoneTransform, stockFirstPersonTransform, stockFirstPersonModelTransform);

		vector stockLocalPosition = stockFirstPersonModelTransform[3];
		StabilizeMirrorLocalPosition(stockLocalPosition, timeSlice);
		cameraTransform[3] = targetTransform[3]
			+ targetTransform[0] * stockLocalPosition[0]
			+ targetTransform[1] * stockLocalPosition[1]
			+ targetTransform[2] * stockLocalPosition[2];
		return ApplyMirrorHeadRotation(animation, targetTransform, timeSlice, cameraTransform);
	}

	//! Filters only model-space animation displacement. Character world movement is
	//! composed afterward, so stabilization reduces proxy head bob without making
	//! the spectator camera trail behind the observed player.
	protected void StabilizeMirrorLocalPosition(inout vector localPosition, float timeSlice)
	{
		if (!m_bMirrorPositionStabilized || timeSlice <= 0)
		{
			m_vMirrorSmoothedLocalPosition = localPosition;
			m_bMirrorPositionStabilized = true;
		}
		else
		{
			float blend = Math.Clamp(timeSlice * MIRROR_POSITION_STABILIZATION_SPEED, 0.0, 1.0);
			m_vMirrorSmoothedLocalPosition = vector.Lerp(m_vMirrorSmoothedLocalPosition, localPosition, blend);
		}

		localPosition = m_vMirrorSmoothedLocalPosition;
	}

	//! Viewing direction intentionally comes from the animated Head bone in every
	//! mirror state. Remote owner-local look input is unavailable, while the filtered
	//! direction preserves visible freelook without inheriting the bone's animated roll.
	protected bool ApplyMirrorHeadRotation(Animation animation, vector targetTransform[4], float timeSlice, inout vector cameraTransform[4])
	{
		TNodeId headBoneIndex = animation.GetBoneIndex("Head");
		if (headBoneIndex == -1)
			return false;

		vector headBoneTransform[4];
		if (!animation.GetBoneMatrix(headBoneIndex, headBoneTransform))
			return false;

		vector cameraAxisTransform[3] = { "1 0 0", "0 1 0", "0 0 -1" };
		vector headCameraModelTransform[3];
		Math3D.MatrixMultiply3(headBoneTransform, cameraAxisTransform, headCameraModelTransform);

		vector localForward = headCameraModelTransform[2];
		if (!m_bMirrorRotationStabilized || timeSlice <= 0)
		{
			m_vMirrorSmoothedLocalForward = localForward;
			m_bMirrorRotationStabilized = true;
		}
		else
		{
			float blend = Math.Clamp(timeSlice * MIRROR_ROTATION_STABILIZATION_SPEED, 0.0, 1.0);
			m_vMirrorSmoothedLocalForward = vector.Lerp(m_vMirrorSmoothedLocalForward, localForward, blend);
			m_vMirrorSmoothedLocalForward.Normalize();
		}

		vector worldForward = targetTransform[0] * m_vMirrorSmoothedLocalForward[0]
			+ targetTransform[1] * m_vMirrorSmoothedLocalForward[1]
			+ targetTransform[2] * m_vMirrorSmoothedLocalForward[2];
		vector stableUp = targetTransform[1];
		if (Math.AbsFloat(vector.Dot(worldForward, stableUp)) > 0.98)
		{
			vector headWorldTransform[4];
			Math3D.MatrixMultiply4(targetTransform, headBoneTransform, headWorldTransform);
			stableUp = headWorldTransform[1];
		}

		vector stableRotation[4];
		Math3D.DirectionAndUpMatrix(worldForward, stableUp, stableRotation);
		cameraTransform[0] = stableRotation[0];
		cameraTransform[1] = stableRotation[1];
		cameraTransform[2] = stableRotation[2];
		return true;
	}

	//! Reconstructs the observed character's first-person presentation entirely on
	//! the spectator client. It reads the remote proxy's character and weapon state;
	//! it never sends input, changes possession, or publishes replicated state.
	protected void UpdateMirrorTransform(float timeSlice)
	{
		Animation animation = m_Target.GetAnimation();
		CharacterAnimationComponent characterAnimation = CharacterAnimationComponent.Cast(m_Target.FindComponent(CharacterAnimationComponent));
		CameraManager cameraManager = GetGame().GetCameraManager();
		if (!animation || !characterAnimation || !cameraManager)
		{
			SetFreeMode();
			return;
		}

		float mirrorFOV = cameraManager.GetFirstPersonFOV();
		bool isADS = characterAnimation.IsWeaponADSTag();
		if (isADS != m_bMirrorWasADS)
		{
			SCR_CharacterControllerComponent observedController = SCR_CharacterControllerComponent.Cast(m_Target.FindComponent(SCR_CharacterControllerComponent));
			m_bMirrorWasADS = isADS;
			m_bMirrorDiagnosticsLogged = false;
			m_bMirrorPositionStabilized = false;
			m_bMirrorRotationStabilized = false;
			m_bMirrorADSTransitionActive = false;
			m_fMirrorADSTransitionDuration = 0;
			if (m_bMirrorHasPresentation && observedController)
			{
				m_fMirrorADSTransitionDuration = observedController.GetADSTime();
				if (m_fMirrorADSTransitionDuration > 0)
				{
					m_bMirrorADSTransitionActive = true;
					m_fMirrorADSTransitionElapsed = 0;
					m_vMirrorADSTransitionStartPosition = m_vMirrorLastWorldPosition;
					m_fMirrorADSTransitionStartFOV = m_fMirrorLastFOV;
				}
			}

			PrintFormat("GC | Spectator Camera | mirror state changed: ads=%1 transition=%2 duration=%3 target=%4 player=%5", isADS, m_bMirrorADSTransitionActive, m_fMirrorADSTransitionDuration, m_Target, m_iTargetPlayerId);
		}

		vector cameraModelTransform[4];
		if (isADS)
		{
			BaseWeaponManagerComponent weaponManager = BaseWeaponManagerComponent.Cast(m_Target.FindComponent(BaseWeaponManagerComponent));
			BaseWeaponComponent weapon;
			if (weaponManager)
				weapon = weaponManager.GetCurrentWeapon();

			float sightsFOV;
			if (!weaponManager || !weapon || !weaponManager.GetCurrentSightsCameraTransform(cameraModelTransform, sightsFOV))
			{
				PrintFormat("GC | Spectator Camera | mirror ADS unavailable: target=%1 player=%2", m_Target, m_iTargetPlayerId, level: LogLevel.WARNING);
				SetFreeMode();
				return;
			}

			if (weapon != m_MirrorADSWeapon)
			{
				RestoreMirrorSightPresentation();
				m_MirrorADSWeapon = weapon;
			}

			if (!weapon.IsSightADSActive())
			{
				weapon.SightADSActivated();
				m_bMirrorActivatedSight = true;
				PrintFormat("GC | Spectator Camera | mirror sight activated: weapon=%1 target=%2 player=%3", weapon.GetOwner(), m_Target, m_iTargetPlayerId);
			}

			vector zeroingTransform[4];
			if (weapon.GetCurrentSightsZeroingTransform(zeroingTransform))
			{
				zeroingTransform[3] = -zeroingTransform[3];
				Math3D.MatrixMultiply4(cameraModelTransform, zeroingTransform, cameraModelTransform);
			}

			SightsComponent sights = weaponManager.GetCurrentSights();
			SCR_2DPIPSightsComponent pipSights = SCR_2DPIPSightsComponent.Cast(sights);
			if (pipSights)
			{
				// Stock CharacterCameraADS replaces the main-camera FOV for PiP
				// sights instead of applying the ordinary sight-FOV clamp.
				mirrorFOV = pipSights.GetMainCameraFOV();
				if (m_MirrorPIPSights != pipSights)
				{
					if (m_MirrorPIPSights && m_MirrorPIPSights.IsPIPEnabled())
						m_MirrorPIPSights.SetPIPEnabled(false);

					m_MirrorPIPSights = pipSights;
				}

				if (!pipSights.IsPIPEnabled())
					pipSights.SetPIPEnabled(true);

				SetMirrorOverlayCamera(pipSights.GetPIPCamera());
				cameraModelTransform[3] = cameraModelTransform[3] - pipSights.GetMainCameraOffset();
			}
			else
			{
				mirrorFOV = Math.Min(mirrorFOV, sightsFOV);
				if (m_MirrorPIPSights && m_MirrorPIPSights.IsPIPEnabled())
					m_MirrorPIPSights.SetPIPEnabled(false);

				m_MirrorPIPSights = null;
				SetMirrorOverlayCamera(null);
			}
		}
		else
		{
			RestoreMirrorSightPresentation();
			vector targetWorldTransform[4];
			m_Target.GetWorldTransform(targetWorldTransform);
			if (!GetMirrorFirstPersonTransform(animation, characterAnimation, targetWorldTransform, timeSlice, cameraModelTransform))
			{
				PrintFormat("GC | Spectator Camera | mirror first-person animation unavailable: target=%1 player=%2", m_Target, m_iTargetPlayerId, level: LogLevel.WARNING);
				SetFreeMode();
				return;
			}

			ApplyMirrorPresentation(cameraModelTransform, mirrorFOV, timeSlice, isADS);
			return;
		}

		vector targetWorldTransform[4];
		m_Target.GetWorldTransform(targetWorldTransform);
		vector stabilizedADSPosition = cameraModelTransform[3];
		StabilizeMirrorLocalPosition(stabilizedADSPosition, timeSlice);
		cameraModelTransform[3] = stabilizedADSPosition;
		vector cameraWorldTransform[4];
		Math3D.MatrixMultiply4(targetWorldTransform, cameraModelTransform, cameraWorldTransform);
		if (!ApplyMirrorHeadRotation(animation, targetWorldTransform, timeSlice, cameraWorldTransform))
		{
			SetFreeMode();
			return;
		}

		ApplyMirrorFocusFOV(mirrorFOV, timeSlice);

		ApplyMirrorPresentation(cameraWorldTransform, mirrorFOV, timeSlice, isADS);
	}

	//! Blends only camera position and FOV when an already-observed target changes
	//! ADS state. Head-derived rotation continues live throughout the transition.
	//! A newly selected target has no prior presentation and therefore snaps to its
	//! current state, including when it was already aiming before selection.
	protected void ApplyMirrorPresentation(inout vector cameraWorldTransform[4], float mirrorFOV, float timeSlice, bool isADS)
	{
		if (m_bMirrorADSTransitionActive)
		{
			m_fMirrorADSTransitionElapsed += timeSlice;
			float blend = Math.Clamp(m_fMirrorADSTransitionElapsed / m_fMirrorADSTransitionDuration, 0.0, 1.0);
			blend = blend * blend * (3.0 - 2.0 * blend);
			cameraWorldTransform[3] = vector.Lerp(m_vMirrorADSTransitionStartPosition, cameraWorldTransform[3], blend);
			mirrorFOV = Math.Lerp(m_fMirrorADSTransitionStartFOV, mirrorFOV, blend);
			if (blend >= 1.0)
				m_bMirrorADSTransitionActive = false;
		}

		SetVerticalFOV(mirrorFOV);
		SetTransform(cameraWorldTransform);
		ApplyTransform(timeSlice);
		m_vMirrorLastWorldPosition = cameraWorldTransform[3];
		m_fMirrorLastFOV = mirrorFOV;
		m_bMirrorHasPresentation = true;
		LogMirrorDiagnostics(cameraWorldTransform, isADS);
	}

	protected void ApplyMirrorFocusFOV(inout float mirrorFOV, float timeSlice)
	{
		SCR_PlayerController localPlayerController = SCR_PlayerController.Cast(GetGame().GetPlayerController());
		PlayerCamera localPlayerCamera;
		if (localPlayerController)
			localPlayerCamera = localPlayerController.GetPlayerCamera();
		if (localPlayerCamera)
			mirrorFOV = localPlayerCamera.GetFocusFOVScale(mirrorFOV, localPlayerController.GetFocusValue(1, timeSlice));
	}

	protected void LogMirrorDiagnostics(vector cameraTransform[4], bool isADS)
	{
		if (m_bMirrorDiagnosticsLogged)
			return;

		m_bMirrorDiagnosticsLogged = true;
		CameraManager cameraManager = GetGame().GetCameraManager();
		CameraBase currentCamera;
		CameraBase overlayCamera;
		if (cameraManager)
		{
			currentCamera = cameraManager.CurrentCamera();
			overlayCamera = cameraManager.GetOverlayCamera();
		}

		PrintFormat("GC | Spectator Camera | mirror diagnostics: ads=%1 current=%2 self=%3 overlay=%4 headHidden=%5 fov=%6", isADS, currentCamera, this, overlayCamera, m_EyeCameraHandler != null, GetVerticalFOV());
		PrintFormat("GC | Spectator Camera | mirror transform: x=%1 y=%2 z=%3 position=%4 target=%5 player=%6", cameraTransform[0], cameraTransform[1], cameraTransform[2], cameraTransform[3], m_Target, m_iTargetPlayerId);
	}

	protected bool IsEligibleTarget(IEntity target)
	{
		if (!SCR_ChimeraCharacter.Cast(target) || target.FindComponent(GC_LobbySpectatorBodyComponent))
			return false;

		if (IsTeamView())
		{
			PlayerController viewer = GetGame().GetPlayerController();
			int id = GetGame().GetPlayerManager().GetPlayerIdFromControlledEntity(target);
			return viewer && id > 0 && GC_LobbyManager.GetManager().GetSpectatorTarget(viewer.GetPlayerId(), id) == target;
		}

		SCR_CharacterControllerComponent characterController = SCR_CharacterControllerComponent.Cast(target.FindComponent(SCR_CharacterControllerComponent));
		if (!characterController || characterController.IsDead())
			return false;

		PlayerManager playerManager = GetGame().GetPlayerManager();
		return !playerManager || playerManager.GetPlayerIdFromControlledEntity(target) <= 0 || !characterController.IsUnconscious();
	}
}

//! Camera-mode context action registered only for the local spectator lifetime.
class GC_SpectatorCameraContextAction : GC_ContextMenuAction
{
	protected GC_SpectatorManualCamera m_Camera;
	protected GC_ESpectatorCameraMode m_eMode;
	protected string m_sLabel;

	void GC_SpectatorCameraContextAction(GC_SpectatorManualCamera camera, GC_ESpectatorCameraMode mode, string label)
	{
		m_Camera = camera;
		m_eMode = mode;
		m_sLabel = label;
	}

	override string GetGroupLabel(GC_ContextMenuContext context)
	{
		return "CAMERA";
	}

	override string GetLabel(GC_ContextMenuContext context)
	{
		return m_sLabel;
	}

	override bool IsVisible(GC_ContextMenuContext context)
	{
		return ResolveEligibleTarget(context) != null;
	}

	override bool CanExecute(GC_ContextMenuContext context)
	{
		return m_Camera && ResolveEligibleTarget(context) != null;
	}

	override void Execute(GC_ContextMenuContext context)
	{
		if (!m_Camera)
			return;

		IEntity target = ResolveEligibleTarget(context);
		if (target && m_Camera.TrySetMode(m_eMode, target))
		{
			GC_LobbyPlayerController viewer = GC_LobbyPlayerController.Cast(GetGame().GetPlayerController());
			if (viewer)
			{
				viewer.GC_CancelSpectatorPlayerJump();
				viewer.GC_SelectSpectatorPlayer(GC_LobbyPlayerController.GC_GetSpectatorEntityPlayer(target));
			}
		}
	}

	protected IEntity ResolveEligibleTarget(GC_ContextMenuContext context)
	{
		if (!context || !m_Camera)
			return null;

		if (m_Camera.IsTeamView())
		{
			PlayerController viewer = GetGame().GetPlayerController();
			if (!viewer || context.GetTargetType() != GC_EContextTargetType.PLAYER)
				return null;
			return GC_LobbyManager.GetManager().GetSpectatorTarget(viewer.GetPlayerId(), context.GetPlayerId());
		}

		if (m_eMode == GC_ESpectatorCameraMode.NETWORK && context.GetTargetType() != GC_EContextTargetType.PLAYER)
			return null;

		IEntity target;
		if (context.GetTargetType() == GC_EContextTargetType.PLAYER)
		{
			PlayerManager playerManager = GetGame().GetPlayerManager();
			if (playerManager)
				target = playerManager.GetPlayerControlledEntity(context.GetPlayerId());
		}
		else if (context.GetTargetType() == GC_EContextTargetType.ENTITY)
		{
			target = context.GetEntity();
		}

		if (!SCR_ChimeraCharacter.Cast(target) || target.FindComponent(GC_LobbySpectatorBodyComponent))
			return null;

		SCR_CharacterControllerComponent characterController = SCR_CharacterControllerComponent.Cast(target.FindComponent(SCR_CharacterControllerComponent));
		if (!characterController || characterController.IsDead())
			return null;

		PlayerManager playerManager = GetGame().GetPlayerManager();
		if (playerManager && playerManager.GetPlayerIdFromControlledEntity(target) > 0 && characterController.IsUnconscious())
			return null;

		return target;
	}
}
