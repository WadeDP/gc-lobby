//! Server-owned original location for an administrator-created slot.
//! Character movement and group recentering never change this anchor.
class GC_SlotSpawnPoint
{
	protected vector m_vOrigin;
	protected vector m_vAngles;
	protected bool m_bSnapToTerrain;

	//------------------------------------------------------------------------------------------------
	void GC_SlotSpawnPoint(vector origin, vector angles, bool snapToTerrain = false)
	{
		m_vOrigin = origin;
		m_vAngles = angles;
		m_bSnapToTerrain = snapToTerrain;
	}

	//------------------------------------------------------------------------------------------------
	bool ShouldSnapToTerrain()
	{
		return m_bSnapToTerrain;
	}

	//------------------------------------------------------------------------------------------------
	EntitySpawnParams CreateParams()
	{
		EntitySpawnParams params = new EntitySpawnParams();
		params.TransformMode = ETransformMode.WORLD;
		Math3D.AnglesToMatrix(m_vAngles, params.Transform);
		params.Transform[3] = m_vOrigin;
		return params;
	}
}
