modded class GC_LobbyPlayerController
{
	protected float m_fGC_LastJipPress = -1000;
	protected float m_fGC_LastJipRequest = -10000;
	protected string m_sGC_JipMessage;
	protected RplId m_GC_JipOfferCharacter = RplId.Invalid();
	protected RplId m_GC_JipMovingCharacter = RplId.Invalid();
	protected vector m_vGC_JipDestination;
	protected int m_iGC_JipChecks;
	protected InputManager m_GC_JipInput;
	protected bool m_bGC_JipAuto;
	protected int m_iGC_JipOffer;
	protected WorldTimestamp m_GC_JipDeadline;
	protected Widget m_GC_JipPopup;
	protected static const ResourceName GC_JIP_LAYOUT = "{6B020A1000000005}UI/layouts/Mission/Lobby_Jip.layout";
	protected vector m_vGC_JipStart;

	//------------------------------------------------------------------------------------------------
	override protected void OnInit(IEntity owner)
	{
		super.OnInit(owner);
		if (!GetGame().InPlayMode() || RplSession.Mode() == RplMode.Dedicated || !GC_LobbyGameMode.GetGameMode())
			return;
		m_GC_JipInput = GetGame().GetInputManager();
		if (m_GC_JipInput)
			m_GC_JipInput.AddActionListener("GC_Jip", EActionTrigger.DOWN, GC_OnJipPressed);
	}

	//------------------------------------------------------------------------------------------------
	void GC_OnJipPressed()
	{
		if (GetGame().GetPlayerController() != this || !GC_LobbyGameMode.GetGameMode()
			|| m_iGC_JipOffer <= 0 || !GetControlledEntity() || GetGame().GetMenuManager().IsAnyMenuOpen()
			|| Replication.FindItemId(GetControlledEntity()) != m_GC_JipOfferCharacter)
			return;
		float now = GetGame().GetWorld().GetWorldTime();
		if (now - m_fGC_LastJipPress <= 400)
		{
			m_fGC_LastJipPress = -1000;
			GC_FinishGuide();
			GC_RequestJip();
		}
		else
			m_fGC_LastJipPress = now;
	}

	//------------------------------------------------------------------------------------------------
	void GC_RequestJip()
	{
		if (GetGame().GetPlayerController() != this)
			return;
		if (Replication.IsServer())
			GC_RpcAskJip(m_iGC_JipOffer);
		else
			Rpc(GC_RpcAskJip, m_iGC_JipOffer);
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void GC_RpcAskJip(int offer)
	{
		GC_LobbyGameMode mode = GC_LobbyGameMode.GetGameMode();
		if (!Replication.IsServer() || !mode || !mode.GetJip())
			return;
		float now = GetGame().GetWorld().GetWorldTime();
		if (now - m_fGC_LastJipRequest < 1000)
			return;
		m_fGC_LastJipRequest = now;
		mode.GetJip().Request(this, offer);
	}

	//------------------------------------------------------------------------------------------------
	void GC_SendJipMessage(string message)
	{
		GC_SendJipOffer(message, RplId.Invalid(), false, null, 0);
	}

	//------------------------------------------------------------------------------------------------
	void GC_SendJipOffer(string message, RplId character, bool automatic, WorldTimestamp deadline, int offer)
	{
		if (!Replication.IsServer())
			return;
		if (GetGame().GetPlayerController() == this)
			GC_RpcDoJipMessage(message, character, automatic, deadline, offer);
		else
			Rpc(GC_RpcDoJipMessage, message, character, automatic, deadline, offer);
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Owner)]
	protected void GC_RpcDoJipMessage(string message, RplId character, bool automatic, WorldTimestamp deadline, int offer)
	{
		if (GetGame().GetPlayerController() != this || !GC_LobbyGameMode.GetGameMode())
			return;
		GC_HideJipPopup();
		if (message == "#GC-Jip_Arrived" || message == "#GC-Jip_Expired" || message == "#GC-Jip_Unverified")
			GC_FinishGuide();
		m_sGC_JipMessage = message;
		m_GC_JipOfferCharacter = character;
		m_bGC_JipAuto = automatic;
		m_GC_JipDeadline = deadline;
		m_iGC_JipOffer = offer;
		m_fGC_LastJipPress = -1000;
		if (!deadline)
		{
			ChimeraWorld world = GetGame().GetWorld();
			m_GC_JipDeadline = world.GetServerTimestamp().PlusSeconds(5);
		}
		GetGame().GetCallqueue().Remove(GC_PresentJipMessage);
		if (!message.IsEmpty())
			GetGame().GetCallqueue().CallLater(GC_PresentJipMessage, 50);
	}

	//------------------------------------------------------------------------------------------------
	protected void GC_HideJipPopup()
	{
		if (m_GC_JipPopup)
			m_GC_JipPopup.SetVisible(false);
		m_GC_JipPopup = null;
	}

	//------------------------------------------------------------------------------------------------
	protected void GC_PresentJipMessage()
	{
		GC_LobbyGameMode mode = GC_LobbyGameMode.GetGameMode();
		ChimeraWorld world = GetGame().GetWorld();
		int seconds = Math.Ceil(m_GC_JipDeadline.DiffSeconds(world.GetServerTimestamp()));
		if (!mode || mode.GetState() == SCR_EGameModeState.POSTGAME || GetGame().GetPlayerController() != this || seconds <= 0)
		{
			GC_HideJipPopup();
			m_iGC_JipOffer = 0;
			return;
		}
		IEntity character = GetControlledEntity();
		if (mode.GetState() != SCR_EGameModeState.GAME || ArmaReforgerLoadingAnim.IsOpen()
			|| !character || GetGame().GetMenuManager().FindMenuByPreset(ChimeraMenuPreset.GC_Lobby_SlottingMenu)
			|| (m_GC_JipOfferCharacter.IsValid() && Replication.FindItemId(character) != m_GC_JipOfferCharacter))
		{
			GC_HideJipPopup();
			GetGame().GetCallqueue().CallLater(GC_PresentJipMessage, 500);
			return;
		}
		if (m_bGC_JipAuto)
		{
			m_bGC_JipAuto = false;
			GC_RequestJip();
			return;
		}

		GetGame().GetCallqueue().CallLater(GC_PresentJipMessage, 500);
		if (!m_GC_JipPopup)
		{
			SCR_HUDManagerComponent hud = SCR_HUDManagerComponent.GetHUDManager();
			if (!hud)
				return;
			SCR_InfoDisplay display = hud.FindInfoDisplayByResourceName(GC_JIP_LAYOUT);
			if (!display || !display.GetRootWidget())
				return;
			m_GC_JipPopup = display.GetRootWidget().FindAnyWidget("JipNotice");
			if (!m_GC_JipPopup)
				return;
			m_GC_JipPopup.SetVisible(true);
		}
		RichTextWidget message = RichTextWidget.Cast(m_GC_JipPopup.FindAnyWidget("JipMessage"));
		string actionLabel = "#GC-Jip_Prompt";
		if (m_sGC_JipMessage == "#GC-Jip_Offer" && GC_ShowJoinTip())
		{
			actionLabel = "#GC-Guide_Jip";
			message.SetText("#GC-Guide_Help");
		}
		else
			message.SetText(m_sGC_JipMessage);
		RichTextWidget prompt = RichTextWidget.Cast(m_GC_JipPopup.FindAnyWidget("JipAction"));
		if (m_iGC_JipOffer > 0)
			prompt.SetText(WidgetManager.Translate(actionLabel, "<action name='GC_Jip'/>", seconds.ToString()));
		else
			prompt.SetText("#GC-Jip_Title");
	}

	//------------------------------------------------------------------------------------------------
	void GC_DispatchJip(RplId character, vector position, ECharacterStance stance)
	{
		if (!Replication.IsServer() || !GC_LobbyGameMode.GetGameMode())
			return;
		GetGame().GetCallqueue().Remove(GC_ObserveJip);
		m_GC_JipMovingCharacter = character;
		m_vGC_JipDestination = position;
		m_vGC_JipStart = GetControlledEntity().GetOrigin();
		m_iGC_JipChecks = 0;
		if (GetGame().GetPlayerController() == this)
			GC_RpcDoJipTeleport(character, position, stance);
		else
			Rpc(GC_RpcDoJipTeleport, character, position, stance);
		GetGame().GetCallqueue().CallLater(GC_ObserveJip, 500);
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Owner)]
	protected void GC_RpcDoJipTeleport(RplId expectedCharacter, vector position, ECharacterStance stance)
	{
		GC_LobbyGameMode mode = GC_LobbyGameMode.GetGameMode();
		ChimeraCharacter character = ChimeraCharacter.Cast(GetControlledEntity());
		if (!mode || mode.GetState() != SCR_EGameModeState.GAME || GetGame().GetPlayerController() != this
			|| !character || Replication.FindItemId(character) != expectedCharacter
			|| character.GetRootParent() != character || CompartmentAccessComponent.GetVehicleIn(character))
			return;
		CharacterControllerComponent control = character.GetCharacterController();
		if (!control || control.IsDead() || control.IsUnconscious())
			return;
		SCR_Global.TeleportPlayer(GetPlayerId(), position);
		control.SetStanceChange(SCR_AIStanceHandling.ConvertStanceToStanceChange(stance));
	}

	//------------------------------------------------------------------------------------------------
	protected void GC_ObserveJip()
	{
		if (!Replication.IsServer() || !GC_LobbyGameMode.GetGameMode())
			return;
		IEntity character = GetControlledEntity();
		if (character && Replication.FindItemId(character) == m_GC_JipMovingCharacter)
		{
			if (vector.DistanceSq(character.GetOrigin(), m_vGC_JipDestination) <= 9)
			{
				GC_LobbyGameMode.GetGameMode().GetJip().CompleteMove(this, m_GC_JipMovingCharacter, "#GC-Jip_Arrived");
				return;
			}
			if (++m_iGC_JipChecks < 10)
			{
				GetGame().GetCallqueue().CallLater(GC_ObserveJip, 500);
				return;
			}
		}
		string outcome = "#GC-Jip_Unverified";
		if (character && Replication.FindItemId(character) == m_GC_JipMovingCharacter
			&& vector.DistanceSq(character.GetOrigin(), m_vGC_JipStart) < 1)
			outcome = "#GC-Jip_MoveFailed";
		GetGame().GetCallqueue().Remove(GC_ObserveJip);
		GC_LobbyGameMode.GetGameMode().GetJip().CompleteMove(this, m_GC_JipMovingCharacter, outcome);
	}

	//------------------------------------------------------------------------------------------------
	override void ShutdownLobbyPresentation()
	{
		GC_HideJipPopup();
		GC_StopJipPresentation();
		super.ShutdownLobbyPresentation();
	}

	//------------------------------------------------------------------------------------------------
	protected void GC_StopJipPresentation()
	{
		if (GetGame())
		{
			GetGame().GetCallqueue().Remove(GC_PresentJipMessage);
			GetGame().GetCallqueue().Remove(GC_ObserveJip);
			if (m_GC_JipInput)
				m_GC_JipInput.RemoveActionListener("GC_Jip", EActionTrigger.DOWN, GC_OnJipPressed);
		}
		m_iGC_JipOffer = 0;
		m_GC_JipInput = null;
		m_sGC_JipMessage = string.Empty;
		m_GC_JipOfferCharacter = RplId.Invalid();
		m_GC_JipMovingCharacter = RplId.Invalid();
		m_bGC_JipAuto = false;
		m_fGC_LastJipPress = -1000;
	}

	//------------------------------------------------------------------------------------------------
	void ~GC_LobbyPlayerController()
	{
		GC_StopJipPresentation();
	}
}
