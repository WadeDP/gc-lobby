modded class GC_LobbyGameMode
{
	[Attribute("0", UIWidgets.ComboBox, "Late arrivals may join their squad on their first deployment only. Respawning or changing roles ends eligibility. Manual gives 60 seconds. Automatic tries immediately. Off disables teleporting.", enums: {ParamEnum("Manual", "0"), ParamEnum("Automatic", "1"), ParamEnum("Off", "2")}, category: "Join in progress")]
	protected GC_EJipMode m_eJipMode;

	[Attribute(uiwidget: UIWidgets.Auto, desc: "Faction keys allowed to use JIP. Empty means all factions.", category: "Join in progress")]
	protected ref array<FactionKey> m_aJipFactions;

	[Attribute("0", UIWidgets.EditBox, "Seconds after mission start when JIP closes for everyone. Zero disables the cutoff.", category: "Join in progress", params: "0 inf 1")]
	protected int m_iJipDenySeconds;

	[Attribute("120", UIWidgets.EditBox, "Seconds after match start before JIP opens. Roles taken during the first two minutes before opening are part of initial deployment. Zero opens immediately.", category: "Join in progress", params: "0 inf 1")]
	protected int m_iJipOpenSeconds;

	protected ref GC_JipSystem m_Jip;

	//------------------------------------------------------------------------------------------------
	GC_JipSystem GetJip()
	{
		return m_Jip;
	}

	//------------------------------------------------------------------------------------------------
	GC_EJipMode GetJipMode()
	{
		return m_eJipMode;
	}

	//------------------------------------------------------------------------------------------------
	//! Policy remains server-owned. Existing eligibility and cutoff rules are not reset.
	bool SetJipMode(GC_EJipMode mode)
	{
		if (!Replication.IsServer() || GC_LobbyGameMode.GetGameMode() != this || !GC_JipSystem.IsValidMode(mode))
			return false;
		if (m_eJipMode == mode)
			return true;
		m_eJipMode = mode;
		if (m_Jip)
			m_Jip.WindowChanged();
		return true;
	}

	//------------------------------------------------------------------------------------------------
	int GetJipDenySeconds()
	{
		return m_iJipDenySeconds;
	}

	int GetJipOpenSeconds()
	{
		return m_iJipOpenSeconds;
	}

	//------------------------------------------------------------------------------------------------
	bool IsJipFactionAllowed(string key)
	{
		return !m_aJipFactions || m_aJipFactions.IsEmpty() || m_aJipFactions.Contains(key);
	}

	//------------------------------------------------------------------------------------------------
	override void EOnInit(IEntity owner)
	{
		super.EOnInit(owner);
		if (SCR_Global.IsEditMode() || !Replication.IsServer())
			return;
		m_Jip = new GC_JipSystem();
		m_Jip.Start(this);
	}

	//------------------------------------------------------------------------------------------------
	override protected void OnGameStateChanged()
	{
		super.OnGameStateChanged();
		if (m_Jip && GetState() != SCR_EGameModeState.GAME)
			m_Jip.WindowChanged();
	}

	//------------------------------------------------------------------------------------------------
	void ~GC_LobbyGameMode()
	{
		if (m_Jip && GetGame())
			m_Jip.Stop();
	}
}
