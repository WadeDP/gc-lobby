//! Read compatibility for archived headers. Names and enum tokens are serialized.
//! Only m_GC_Catalog is authored by Create Mission Data.
[BaseContainerProps(visible: false, insertable: false)]
class GC_MissionMetadata
{
	[Attribute()]
	ref GC_ForceDefinition m_FriendlyForce;
	[Attribute()]
	ref GC_ForceDefinition m_OpposingForce;
	[Attribute("", UIWidgets.ComboBox, enums: ParamEnumArray.FromEnum(GC_ELegacyEra))]
	GC_ELegacyEra m_eEra;
	[Attribute("", UIWidgets.ComboBox, enums: ParamEnumArray.FromEnum(GC_ELegacyAsset))]
	ref array<GC_ELegacyAsset> m_eSpecialAssets;
	[Attribute()]
	ref GC_MissionGroupDefinition m_MissionGroup;
}

[BaseContainerProps(visible: false, insertable: false)]
class GC_ForceDefinition
{
	[Attribute()]
	string m_sFactionKey;
	[Attribute("", UIWidgets.ComboBox, enums: ParamEnumArray.FromEnum(GC_ELegacyForce))]
	GC_ELegacyForce m_eType;
}

[BaseContainerProps(visible: false, insertable: false)]
class GC_MissionGroupDefinition
{
	[Attribute()]
	string m_sGroupID;
	[Attribute("1")]
	float m_fGroupSimilarity;
}

enum GC_ELegacyEra
{
	ERA_OTHER,
	ERA_1970s,
	ERA_1980s,
	ERA_1990s,
	ERA_2000s,
	ERA_2010s,
	ERA_2020s,
	ERA_2030s
}

enum GC_ELegacyForce
{
	OTHER,
	LIGHT,
	MOTORIZED,
	MECHANIZED,
	ARMORED,
	AIRMOBILE,
	AIRBORNE,
	COMBINED
}

enum GC_ELegacyAsset
{
	UNDEFINED,
	TANKS,
	ATK_HELIS,
	MORTARS,
	ARTILLERY,
	DRONES,
	BOATS
}
