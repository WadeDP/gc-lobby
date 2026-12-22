modded class GC_LobbyPlayerController
{
	protected ref array<GC_BabelComponent> m_aGC_FilteredSpeakers = {};

	//------------------------------------------------------------------------------------------------
	GC_BabelComponent GC_LocalBabel()
	{
		if (GetGame().GetPlayerController() != this || !GC_BabelComponent.InMatch())
			return null;

		return GC_BabelComponent.Find(GetControlledEntity());
	}

	//------------------------------------------------------------------------------------------------
	void GC_CycleLanguage()
	{
		if (GC_LocalBabel())
			Rpc(GC_RpcAsk_CycleLanguage);
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void GC_RpcAsk_CycleLanguage()
	{
		GC_BabelComponent speaker = GC_BabelComponent.Find(GetControlledEntity());
		if (speaker)
			speaker.Cycle(GetPlayerId());
	}

	//------------------------------------------------------------------------------------------------
	void GC_ReceiveLanguage(int playerId)
	{
		GC_BabelComponent listener = GC_LocalBabel();
		if (!listener || playerId == GetPlayerId())
			return;

		GC_BabelComponent speaker = GC_BabelComponent.Find(GetGame().GetPlayerManager().GetPlayerControlledEntity(playerId));
		if (!speaker)
			return;

		bool garble = GC_BabelComponent.NeedsFilter(listener.Languages(), speaker.Spoken());
		speaker.SetGarbled(garble);
		if (garble && !m_aGC_FilteredSpeakers.Contains(speaker))
			m_aGC_FilteredSpeakers.Insert(speaker);
		else if (!garble)
			m_aGC_FilteredSpeakers.RemoveItem(speaker);
	}

	//------------------------------------------------------------------------------------------------
	void GC_ClearLanguageMix()
	{
		foreach (GC_BabelComponent speaker : m_aGC_FilteredSpeakers)
		{
			if (speaker)
				speaker.SetGarbled(false);
		}
		m_aGC_FilteredSpeakers.Clear();
	}
}
