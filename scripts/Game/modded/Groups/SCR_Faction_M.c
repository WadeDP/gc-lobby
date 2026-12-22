modded class SCR_Faction
{
	[Attribute("", UIWidgets.Auto, "Babel languages for participating characters. First is the default. Use matching names across factions.", category: "GC Lobby")]
	protected ref array<string> m_aGC_Languages;

	//------------------------------------------------------------------------------------------------
	array<string> GC_GetLanguages()
	{
		return m_aGC_Languages;
	}

	//------------------------------------------------------------------------------------------------
	override SCR_EntityCatalog GetFactionEntityCatalogOfType(EEntityCatalogType catalogType, bool printNotFound = true)
	{
		// Native catalog fallback searches request warnings even when a faction can omit the catalog in GC Lobby.
		if (printNotFound && GC_LobbyGameMode.GetGameMode())
			printNotFound = false;

		return super.GetFactionEntityCatalogOfType(catalogType, printNotFound);
	}
}
