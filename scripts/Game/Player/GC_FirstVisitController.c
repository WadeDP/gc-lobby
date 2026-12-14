//! Local presentation lasts at most one connection. Never gate a gameplay request on a tip.
modded class GC_LobbyPlayerController
{
	protected bool m_bGC_FirstVisit;
	protected bool m_bGC_ChoseFaction;
	protected bool m_bGC_RosterDismissed;
	protected bool m_bGC_GuideDone;
	ref ScriptInvoker m_OnGC_FirstVisit = new ScriptInvoker();

	//------------------------------------------------------------------------------------------------
	void GC_OfferFirstVisit()
	{
		if (!Replication.IsServer() || !GC_LobbyGameMode.GetGameMode())
			return;
		if (GetGame().GetPlayerController() == this)
			GC_RpcDoFirstVisit();
		else
			Rpc(GC_RpcDoFirstVisit);
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Owner)]
	protected void GC_RpcDoFirstVisit()
	{
		if (!GC_LobbyGameMode.GetGameMode() || GetGame().GetPlayerController() != this || m_bGC_GuideDone || m_bGC_FirstVisit)
			return;
		m_bGC_FirstVisit = true;
		m_OnGC_FirstVisit.Invoke();
	}

	//------------------------------------------------------------------------------------------------
	bool GC_ShowRosterTips()
	{
		return m_bGC_FirstVisit && !m_bGC_GuideDone && !m_bGC_RosterDismissed;
	}

	//------------------------------------------------------------------------------------------------
	bool GC_ChoseFaction()
	{
		return m_bGC_ChoseFaction;
	}

	//------------------------------------------------------------------------------------------------
	void GC_NoticeFactionChoice()
	{
		m_bGC_ChoseFaction = true;
	}

	//------------------------------------------------------------------------------------------------
	void GC_DismissRosterTips()
	{
		m_bGC_RosterDismissed = true;
	}

	//------------------------------------------------------------------------------------------------
	void GC_FinishGuide()
	{
		m_bGC_GuideDone = true;
	}

	//------------------------------------------------------------------------------------------------
	//! Keep the ordinary JIP timer and retries independent of the walkthrough.
	bool GC_ShowJoinTip()
	{
		return m_bGC_FirstVisit && !m_bGC_GuideDone;
	}
}
