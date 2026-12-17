#ifdef WORKBENCH
//! Explicit frame benchmark. Runs only when started by the local Workbench test.
modded class GC_LobbyManager
{
	//------------------------------------------------------------------------------------------------
	string IndexCheck(int action)
	{
		GC_LobbyGameMode mode = GC_LobbyGameMode.GetGameMode();
		if (!mode || RplSession.Mode() != RplMode.None)
			return "offline only";
		return mode.IndexCheck(action);
	}
}

modded class GC_LobbyGameMode
{
	protected ref GC_ItemCatalogue m_IndexCheck;
	protected float m_IndexStarted;
	protected float m_IndexFirst;
	protected float m_IndexCPU;
	protected int m_IndexFrames;
	protected int m_IndexSlow;
	protected int m_IndexStalls;
	protected int m_IndexInspected;
	protected int m_IndexPortable;
	protected int m_IndexDuration;
	protected bool m_IndexActive;
	protected bool m_IndexLowHeadroom;
	protected int m_IndexDuplicates;

	//------------------------------------------------------------------------------------------------
	string IndexCheck(int action)
	{
		if (action == 3)
		{
			if (m_GearCatalogue)
				return m_GearCatalogue.Metrics();
			return "inventory index not started";
		}
		if ((action == 1 || action == 4) && !m_IndexActive)
		{
			m_IndexCheck = new GC_ItemCatalogue();
			m_IndexLowHeadroom = action == 4;
			m_IndexDuplicates = 0;
			m_IndexFirst = -1;
			m_IndexFrames = 0;
			m_IndexCPU = 0;
			m_IndexSlow = 0;
			m_IndexStalls = 0;
			m_IndexInspected = 0;
			m_IndexPortable = 0;
			m_IndexDuration = 0;
			m_IndexActive = true;
			Print("GC_IndexChecks start");
			m_IndexStarted = System.GetTickCount();
			m_IndexCheck.Start();
		}
		if (!m_IndexCheck)
			return "idle";
		if (action == 2 && m_IndexCheck.IsFinished())
		{
			FileHandle file = FileIO.OpenFile("$profile:GC_IndexChecks.tsv", FileMode.WRITE);
			if (!file)
				return "file unavailable";
			m_IndexCheck.IndexExport(file);
			file.Close();
		}
		return m_IndexCheck.Metrics() + string.Format(" portable=%1 vehicles=%2 first10=%3 frames=%4 cpu=%5 over16=%6 over50=%7 wall=%8", m_IndexPortable, m_IndexCheck.GetVehicles().Count(), m_IndexFirst, m_IndexFrames, m_IndexCPU, m_IndexSlow, m_IndexStalls, m_IndexDuration) + " duplicateAdvances=" + m_IndexDuplicates;
	}

	//------------------------------------------------------------------------------------------------
	override void EOnFrame(IEntity owner, float timeSlice)
	{
		super.EOnFrame(owner, timeSlice);
		if (!m_IndexActive)
			return;
		float start = System.GetTickCount();
		if (m_IndexLowHeadroom)
			timeSlice = 0.033;
		m_IndexCheck.TickFrame(timeSlice);
		int processed = m_IndexCheck.IndexProcessed();
		m_IndexCheck.TickFrame(timeSlice);
		if (processed != m_IndexCheck.IndexProcessed())
			m_IndexDuplicates++;
		float used = System.GetTickCount() - start;
		m_IndexCPU += used;
		m_IndexFrames++;
		if (used > 16)
			m_IndexSlow++;
		if (used > 50)
			m_IndexStalls++;
		while (m_IndexInspected < m_IndexCheck.Count())
		{
			if (m_IndexCheck.Get(m_IndexInspected++).m_bPortable)
				m_IndexPortable++;
		}
		m_IndexDuration = System.GetTickCount() - m_IndexStarted;
		if (m_IndexFirst < 0 && m_IndexPortable >= 10)
			m_IndexFirst = m_IndexDuration;
		if (m_IndexCheck.IsFinished())
		{
			m_IndexActive = false;
			Print("GC_IndexChecks end " + IndexCheck(0));
		}
	}
}

modded class GC_ItemCatalogue
{
	//------------------------------------------------------------------------------------------------
	int IndexProcessed()
	{
		return m_iProcessed;
	}

	//------------------------------------------------------------------------------------------------
	void IndexExport(FileHandle file)
	{
		foreach (ResourceName prefab : m_aPending)
			file.WriteLine("scanned\t" + prefab);
		foreach (GC_ItemCatalogueEntry item : m_aItems)
		{
			string kind = "other";
			if (item.m_bPortable)
				kind = "gear";
			file.WriteLine(kind + "\t" + item.m_sPrefab + "\t" + item.m_sCategory + "\t" + item.m_sName + "\t" + item.m_sSource);
		}
		for (int i; i < GetVehicles().Count(); i++)
			file.WriteLine("vehicle\t" + GetVehicles().Get(i).m_sPrefab);
		foreach (ResourceName failed : m_aFailedResources)
			file.WriteLine("failed\t" + failed);
	}
}
#endif
