[ComponentEditorProps(category: "GC Lobby/Voice", description: "Opt this character into Babel. Use GC_Babel.acp on its VoN component.")]
class GC_BabelComponentClass : ScriptComponentClass
{
}

class GC_BabelComponent : ScriptComponent
{
	[Attribute("", UIWidgets.Auto, "Complete language list for this unit, first spoken by default. Leave empty to inherit from its faction.")]
	protected ref array<string> m_aLanguages;

	[RplProp(onRplName: "OnLanguageChanged")]
	protected string m_sSelected;

	protected int m_iSignal = -1;
	protected float m_fMarker = -1;
	protected float m_fReleaseAt;

	// Native VonStream copies only a fixed set of sender signals. Preserve the
	// vehicle flag within 0.001 of its endpoint on this listener only.
	protected static const float ON_FOOT = 0.001;
	protected static const float IN_VEHICLE = 0.999;

	// OnReceive marks packet arrival, not playback completion. Keep the wet path
	// through GC_Babel.acp's 293 + 239 + 323 ms taps, modulation and buffering.
	protected static const int PLAYBACK_TAIL_MS = 1400;

	//------------------------------------------------------------------------------------------------
	static GC_BabelComponent Find(IEntity body)
	{
		if (!body || body.FindComponent(GC_LobbySpectatorBodyComponent))
			return null;

		return GC_BabelComponent.Cast(body.FindComponent(GC_BabelComponent));
	}

	//------------------------------------------------------------------------------------------------
	static bool InMatch()
	{
		GC_LobbyManager manager = GC_LobbyManager.GetManager();
		return manager && manager.GetLobbyPhase() == SCR_EGameModeState.GAME;
	}

	//------------------------------------------------------------------------------------------------
	array<string> Languages()
	{
		if (m_aLanguages && !m_aLanguages.IsEmpty())
			return m_aLanguages;

		FactionAffiliationComponent affiliation = FactionAffiliationComponent.Cast(GetOwner().FindComponent(FactionAffiliationComponent));
		if (!affiliation)
			return null;

		SCR_Faction faction = SCR_Faction.Cast(affiliation.GetAffiliatedFaction());
		if (!faction)
			return null;

		return faction.GC_GetLanguages();
	}

	//------------------------------------------------------------------------------------------------
	//! Empty and duplicate entries never become selectable languages.
	static string Resolve(array<string> languages, string selected, bool advance)
	{
		if (!languages)
			return string.Empty;

		string first;
		bool found;
		foreach (int index, string language : languages)
		{
			if (language.IsEmpty() || languages.Find(language) != index)
				continue;

			if (first.IsEmpty())
				first = language;

			if (language == selected)
			{
				if (!advance)
					return language;

				found = true;
			}
			else if (found)
				return language;
		}

		return first;
	}

	//------------------------------------------------------------------------------------------------
	string Spoken()
	{
		return Resolve(Languages(), m_sSelected, false);
	}

	//------------------------------------------------------------------------------------------------
	string NextLanguage()
	{
		return Resolve(Languages(), Spoken(), true);
	}

	//------------------------------------------------------------------------------------------------
	static bool NeedsFilter(array<string> known, string spoken)
	{
		return !spoken.IsEmpty() && known && !known.Contains(spoken) && !Resolve(known, string.Empty, false).IsEmpty();
	}

	//------------------------------------------------------------------------------------------------
	void Cycle(int playerId)
	{
		if (!Replication.IsServer() || !InMatch() || playerId <= 0
			|| GetGame().GetPlayerManager().GetPlayerControlledEntity(playerId) != GetOwner())
			return;

		string next = NextLanguage();
		if (next.IsEmpty() || next == Spoken())
			return;

		m_sSelected = next;
		Replication.BumpMe();
		OnLanguageChanged();
	}

	//------------------------------------------------------------------------------------------------
	protected void OnLanguageChanged()
	{
		PlayerController local = GetGame().GetPlayerController();
		if (!local || local.GetControlledEntity() != GetOwner() || !InMatch())
			return;

		SCR_ChatPanelManager chat = SCR_ChatPanelManager.GetInstance();
		if (chat)
			chat.GC_ShowLobbyNotice("Speaking", Spoken(), "gameMechanics");
	}

	//------------------------------------------------------------------------------------------------
	//! Apply only to a remote opted-in character. Skip markers from other systems.
	void SetGarbled(bool enabled)
	{
		if (!enabled)
		{
			ReleaseMarker();
			return;
		}

		SignalsManagerComponent signals = SignalsManagerComponent.Cast(GetOwner().FindComponent(SignalsManagerComponent));
		if (!signals)
			return;

		if (m_iSignal < 0)
			m_iSignal = signals.AddOrFindSignal("IsInPlayerVehicle");
		if (m_iSignal < 0)
			return;

		float value = signals.GetSignalValue(m_iSignal);
		bool pending = m_fMarker >= 0;
		if (value == 0)
			m_fMarker = ON_FOOT;
		else if (value == 1)
			m_fMarker = IN_VEHICLE;
		else if (!pending || value != m_fMarker)
			return;

		signals.SetSignalValue(m_iSignal, m_fMarker);
		m_fReleaseAt = GetGame().GetWorld().GetWorldTime() + PLAYBACK_TAIL_MS;
		if (!pending)
			GetGame().GetCallqueue().CallLater(ExpireMarker, PLAYBACK_TAIL_MS);
	}

	//------------------------------------------------------------------------------------------------
	protected void ExpireMarker()
	{
		if (m_fMarker < 0)
			return;

		float remaining = m_fReleaseAt - GetGame().GetWorld().GetWorldTime();
		if (remaining > 0 && InMatch())
			GetGame().GetCallqueue().CallLater(ExpireMarker, Math.Ceil(remaining));
		else
			ReleaseMarker();
	}

	//------------------------------------------------------------------------------------------------
	protected void ReleaseMarker()
	{
		if (m_fMarker < 0)
			return;

		GetGame().GetCallqueue().Remove(ExpireMarker);
		SignalsManagerComponent signals = SignalsManagerComponent.Cast(GetOwner().FindComponent(SignalsManagerComponent));
		if (signals && signals.GetSignalValue(m_iSignal) == m_fMarker)
			signals.SetSignalValue(m_iSignal, Math.Round(m_fMarker));

		m_fMarker = -1;
	}
}
