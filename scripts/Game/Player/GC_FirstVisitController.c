//! Local presentation lasts at most one connection. Never gate a gameplay request on a tip.
modded class GC_LobbyPlayerController
{
	protected bool m_bGC_FirstVisit;
	protected bool m_bGC_ChoseFaction;
	protected bool m_bGC_RosterDismissed;
	protected float m_fGC_WelcomeRemaining = 10;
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
		if (!GC_LobbyGameMode.GetGameMode() || GetGame().GetPlayerController() != this || m_bGC_RosterDismissed || m_bGC_FirstVisit)
			return;
		m_bGC_FirstVisit = true;
		m_OnGC_FirstVisit.Invoke();
	}

	//------------------------------------------------------------------------------------------------
	bool GC_ShowRosterTips()
	{
		return m_bGC_FirstVisit && !m_bGC_RosterDismissed;
	}

	//------------------------------------------------------------------------------------------------
	bool GC_ChoseFaction()
	{
		return m_bGC_ChoseFaction;
	}

	//------------------------------------------------------------------------------------------------
	//! Only count time spent looking at the welcome, including across roster reopens.
	int GC_TickWelcome(float delta)
	{
		if (!GC_ShowRosterTips() || m_bGC_ChoseFaction || m_fGC_WelcomeRemaining <= 0)
			return 0;
		m_fGC_WelcomeRemaining = Math.Max(0, m_fGC_WelcomeRemaining - delta);
		return Math.Ceil(m_fGC_WelcomeRemaining);
	}

	//------------------------------------------------------------------------------------------------
	void GC_ContinueWelcome()
	{
		m_fGC_WelcomeRemaining = 0;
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

}
