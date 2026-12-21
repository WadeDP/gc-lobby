[ComponentEditorProps(category: "GC Lobby/Mission", description: "Local proximity or solid wall for setup/AO polygons. Maximum 60 polygon points.")]
class GC_BoundaryWallComponentClass : ScriptComponentClass
{
}

class GC_BoundaryWallComponent : ScriptComponent
{
	[Attribute("1", UIWidgets.CheckBox, "Show the boundary to affected players.", category: "Boundary wall"), RplProp(onRplName: "ClearMesh")]
	protected bool m_bEnabled;
	[Attribute("0", UIWidgets.CheckBox, "Solid color around the entire perimeter. Ignores range, height and color alpha.", category: "Boundary wall"), RplProp(onRplName: "ClearMesh")]
	protected bool m_bSolid;
	[Attribute("0", UIWidgets.CheckBox, "Add physical collision to a solid setup wall. Allow two metres inside each edge for clearance. Does not apply to AO limits.", category: "Boundary wall"), RplProp(onRplName: "ClearMesh")]
	protected bool m_bBlockMovement;
	[Attribute("10", UIWidgets.EditBox, "Show only wall portions within this horizontal radius of the player, in meters.", params: "1 100", category: "Boundary wall"), RplProp(onRplName: "ClearMesh")]
	protected float m_fRange;
	[Attribute("3", UIWidgets.EditBox, "Visible wall height centered at the local view altitude, in meters. Polygon elevation is ignored.", params: "0.5 20", category: "Boundary wall"), RplProp(onRplName: "ClearMesh")]
	protected float m_fHeight;
	[Attribute("0.578 0 0 0.35", UIWidgets.ColorPicker, "Wall color; alpha is maximum opacity at the boundary.", category: "Boundary wall")]
	protected ref Color m_Color;
	[RplProp(onRplName: "ClearMesh")]
	protected int m_iColor;
	[RplProp(onRplName: "ClearMesh")]
	protected ref array<vector> m_aPolygon = {};
	[RplProp()]
	protected ref array<RplId> m_aAudience = {};
	protected ref map<int, RplId> m_mAudiencePlayers = new map<int, RplId>();
	protected ref array<vector> m_aSolidPolygon = {};
	protected GC_SetupZoneEntity m_Setup;
	protected GC_AOLimitEntity m_AO;
	protected GC_BoundaryRuntime m_Runtime;
	protected IEntity m_Wall;
	protected ref array<IEntity> m_aBarriers = {};
	protected ref array<vector> m_aBarrierPolygon = {};
	protected ref Material m_Material;
	protected ref Resource m_Mesh;
	protected vector m_aVertices[2040]; // 60 edges * 17 columns * 2 vertices
	protected int m_iVisibleColumns;
	protected vector m_vLastVisualPosition;
	protected bool m_bPositionValid;
	protected bool m_bFailed;
	protected float m_fOpacity = -1;
	protected float m_fMaximumOpacity;
	protected float m_fVisualElapsed;
	protected static int s_iMaterialSerial;

	//------------------------------------------------------------------------------------------------
	//! Trusted server configuration. Leaves the authored polygon and setup return policy intact.
	bool Configure(bool enabled, float range, float height, int color, bool solid = false, bool blockMovement = false)
	{
		if (!Replication.IsServer() || range < 1 || range > 100 || height < 0.5 || height > 20)
			return false;
		m_bEnabled = enabled;
		m_bSolid = solid;
		m_bBlockMovement = blockMovement;
		m_fRange = range;
		m_fHeight = height;
		m_iColor = color;
		m_Color = Color.FromInt(color);
		ClearMesh();
		Replication.BumpMe();
		RefreshAuthority();
		return true;
	}

	//------------------------------------------------------------------------------------------------
	void RefreshAuthority()
	{
		if (!Replication.IsServer())
			return;
		m_mAudiencePlayers.Clear();
		GC_LobbyGameMode mode = GC_LobbyGameMode.GetGameMode();
		array<RplId> audience = {};
		array<vector> polygon = {};
		// Dedicated and listen servers need collision even when there is no local player.
		if (m_Setup)
		{
			array<vector> perimeter = {};
			if (m_bEnabled && m_bSolid && m_bBlockMovement && mode && mode.GetState() == SCR_EGameModeState.GAME && m_Setup.IsEvaluating())
				m_Setup.GetBoundaryPolygon(perimeter);
			SetBarriers(perimeter);
		}
		// Only AO geometry is shared. A setup wall uses its viewer's owner-only polygon.
		if (m_AO)
			m_AO.GetMapPolygon(polygon);
		if (m_bEnabled && mode && mode.GetState() == SCR_EGameModeState.GAME && (m_Setup || polygon.Count() >= 3))
		{
			array<int> players = {};
			PlayerManager manager = GetGame().GetPlayerManager();
			manager.GetPlayers(players);
			foreach (int playerId : players)
			{
				RplId id = ResolveAudienceBody(playerId);
				if (id != RplId.Invalid())
				{
					audience.Insert(id);
					m_mAudiencePlayers.Set(playerId, id);
				}
			}
		}
		bool changed = audience.Count() != m_aAudience.Count();
		if (!changed)
		{
			// Native player order is retained; a reorder may resend once but needs no nested membership scan.
			foreach (int audienceIndex, RplId id : audience)
				changed = changed || m_aAudience[audienceIndex] != id;
		}
		bool geometryChanged = polygon.Count() != m_aPolygon.Count();
		if (!geometryChanged)
		{
			foreach (int index, vector point : polygon)
				geometryChanged = geometryChanged || point != m_aPolygon[index];
		}
		if (geometryChanged)
		{
			m_aPolygon.Copy(polygon);
			ClearMesh();
		}
		if (changed)
			m_aAudience.Copy(audience);
		if (changed || geometryChanged)
			Replication.BumpMe();
	}

	//------------------------------------------------------------------------------------------------
	//! Targeted eligibility refresh after authority observes this body.
	void RefreshPlayer(int playerId)
	{
		if (!Replication.IsServer())
			return;
		RplId previous = RplId.Invalid();
		m_mAudiencePlayers.Find(playerId, previous);
		RplId current = RplId.Invalid();
		GC_LobbyGameMode mode = GC_LobbyGameMode.GetGameMode();
		if (m_bEnabled && mode && mode.GetState() == SCR_EGameModeState.GAME && (m_Setup || m_aPolygon.Count() >= 3))
			current = ResolveAudienceBody(playerId);
		if (current == previous)
			return;
		m_aAudience.RemoveItem(previous);
		m_mAudiencePlayers.Remove(playerId);
		if (current != RplId.Invalid())
		{
			m_aAudience.Insert(current);
			m_mAudiencePlayers.Set(playerId, current);
		}
		Replication.BumpMe();
	}

	//------------------------------------------------------------------------------------------------
	//! Explicit removal does not depend on the disconnecting controller's lifetime.
	void ForgetPlayer(int playerId)
	{
		RplId previous;
		if (!Replication.IsServer() || !m_mAudiencePlayers.Find(playerId, previous))
			return;
		m_mAudiencePlayers.Remove(playerId);
		m_aAudience.RemoveItem(previous);
		Replication.BumpMe();
	}

	//------------------------------------------------------------------------------------------------
	//! One eligibility policy for configuration rebuilds and targeted observations.
	protected RplId ResolveAudienceBody(int playerId)
	{
		GC_LobbyPlayerController controller = GC_LobbyPlayerController.Cast(GetGame().GetPlayerManager().GetPlayerController(playerId));
		if (!controller)
			return RplId.Invalid();
		IEntity body = controller.GetPlayingCharacter();
		if (!body)
			return RplId.Invalid();
		bool applies;
		GC_LobbyFreezeComponent freeze = GC_LobbyFreezeComponent.GetInstance();
		if (m_Setup)
			applies = controller.GC_GetSetupZone() == m_Setup;
		else if (m_AO && !(freeze && freeze.AffectsPlayer(playerId)))
			applies = m_AO.AppliesTo(playerId, body, CompartmentAccessComponent.GetVehicleIn(body));
		if (applies)
			return Replication.FindItemId(body);
		return RplId.Invalid();
	}

	//------------------------------------------------------------------------------------------------
	protected void ClearMesh()
	{
		if (m_Wall)
			SCR_EntityHelper.DeleteEntityAndChildren(m_Wall);
		m_Wall = null;
		if (!Replication.IsServer())
			ClearBarriers();
		m_Material = null;
		m_Mesh = null;
		m_aSolidPolygon.Clear();
		m_bPositionValid = false;
		m_bFailed = false;
		m_fOpacity = -1;
	}

	//------------------------------------------------------------------------------------------------
	protected bool CreateWall(array<vector> polygon)
	{
		// Match the supported polygon limit with a bounded geometry buffer.
		if (polygon.Count() > 60)
		{
			PrintFormat("GC | Boundary wall | maximum 60 points exceeded: %1", GetOwner().GetName(), level: LogLevel.ERROR);
			return false;
		}
		Color color = Color.FromInt(m_iColor);
		m_fMaximumOpacity = color.A();
		map<string, string> parameters = new map<string, string>();
		// Match vanilla VirtualArea.emat, with a private material for color/fading.
		// MatCommon receives linear RGB. Keep the opaque surface close to the UI swatch.
		if (m_bSolid)
			parameters.Set("Color", string.Format("%1 %2 %3 1", Math.Pow(color.R(), 2.7), Math.Pow(color.G(), 2.7), Math.Pow(color.B(), 2.7)));
		else
			parameters.Set("Color", string.Format("%1 %2 %3 1", color.R(), color.G(), color.B()));
		parameters.Set("Cull", "none");
		parameters.Set("CastShadow", "0");
		parameters.Set("ReceiveShadow", "0");
		if (!m_bSolid)
		{
			parameters.Set("Sort", "translucent");
			parameters.Set("AlphaTest", "0.01");
			parameters.Set("AlphaMul", m_fMaximumOpacity.ToString());
			parameters.Set("BlendMode", "AlphaBlend");
			parameters.Set("AlbedoMap", "{930D6120C56C73C9}Assets/Editor/VirtualArea/VirtualArea_01.edds");
		}
		parameters.Set("DisablePrexposure", "1");
		s_iMaterialSerial++;
		m_Material = Material.Create("GC_BoundaryWall_" + s_iMaterialSerial.ToString(), "MatCommon", parameters);
		if (!m_Material)
			return false;
		vector origin = polygon[0];
		BaseWorld world = GetOwner().GetWorld();
		EntitySpawnParams spawn = new EntitySpawnParams();
		spawn.TransformMode = ETransformMode.WORLD;
		spawn.Transform[3] = origin;
		m_Wall = GetGame().SpawnEntity(GenericEntity, world, spawn);
		if (!m_Wall)
			return false;
		return true;
	}

	//------------------------------------------------------------------------------------------------
	protected bool UpdateWallMesh(vector position, array<vector> polygon)
	{
		float uvs[4080];
		int indices[5760];
		int vertexCount, indexCount;
		vector origin = position;
		float radiusSq = m_fRange * m_fRange;
		for (int edge; edge < polygon.Count(); edge++)
		{
			vector first = polygon[edge];
			if (m_bSolid)
			{
				// Share the two vertices at each corner, including the closing seam.
				// Extend well beyond playable terrain above and below the viewer.
				first[1] = origin[1];
				m_aVertices[vertexCount] = first - origin - vector.Up * 4096;
				m_aVertices[vertexCount + 1] = first - origin + vector.Up * 4096;
				int next = ((edge + 1) % polygon.Count()) * 2;
				indices[indexCount++] = vertexCount;
				indices[indexCount++] = next;
				indices[indexCount++] = vertexCount + 1;
				indices[indexCount++] = vertexCount + 1;
				indices[indexCount++] = next;
				indices[indexCount++] = next + 1;
				vertexCount += 2;
				continue;
			}

			vector delta = polygon[(edge + 1) % polygon.Count()] - first;
			vector horizontal = delta;
			horizontal[1] = 0;
			vector relative = position - first;
			relative[1] = 0;
			float lengthSq = horizontal.LengthSq();
			if (lengthSq <= 0.0001)
				continue;

			float center = vector.Dot(relative, horizontal) / lengthSq;
			float perpendicularSq = Math.Max(0, relative.LengthSq() - center * center * lengthSq);
			if (perpendicularSq >= radiusSq)
				continue;

			float halfSpan = Math.Sqrt((radiusSq - perpendicularSq) / lengthSq);
			float start = Math.Max(0, center - halfSpan);
			float end = Math.Min(1, center + halfSpan);
			if (end <= start)
				continue;

			int edgeStart = vertexCount;
			for (int column = 0; column <= 16; column++)
			{
				vector point = first + delta * (start + (end - start) * column / 16.0);
				vector distance = point - position;
				distance[1] = 0;
				float fraction = Math.Clamp(1 - distance.Length() / m_fRange, 0, 1);
				float fade = fraction * fraction * (3 - 2 * fraction);
				// A local vertical band follows the view, independent of terrain and authored elevation.
				point[1] = origin[1] - m_fHeight * 0.5;
				m_aVertices[vertexCount] = point - origin;
				m_aVertices[vertexCount + 1] = point - origin + vector.Up * m_fHeight;
				// Sample the vanilla vertical gradient, avoiding its final wrap row.
				// The transparent top and distant columns both use V=0.
				uvs[vertexCount * 2] = 0.5;
				uvs[vertexCount * 2 + 1] = fade * 0.9;
				uvs[vertexCount * 2 + 2] = 0.5;
				uvs[vertexCount * 2 + 3] = 0;
				vertexCount += 2;
			}
			for (int strip = 0; strip < 16; strip++)
			{
				int vertex = edgeStart + strip * 2;
				indices[indexCount++] = vertex;
				indices[indexCount++] = vertex + 2;
				indices[indexCount++] = vertex + 1;
				indices[indexCount++] = vertex + 1;
				indices[indexCount++] = vertex + 2;
				indices[indexCount++] = vertex + 3;
			}
		}
		if (vertexCount == 0)
			return false;

		// In-place mesh edits retain stale rendered geometry in Workbench 1.8.
		// Replace only the clipped mesh, keeping the entity and material alive.
		string materialName;
		m_Material.GetName(materialName);
		int vertexCounts[1] = {vertexCount};
		int indexCounts[1] = {indexCount};
		string materials[1] = {materialName};
		Resource resource = MeshObject.Create(1, vertexCounts, indexCounts, materials, 0);
		if (!resource || !resource.GetResource())
		{
			m_bFailed = true;
			PrintFormat("GC | Boundary wall | mesh unavailable: %1", GetOwner().GetName(), level: LogLevel.ERROR);
			return false;
		}
		MeshObject mesh = resource.GetResource().ToMeshObject();
		mesh.UpdateVerts(0, m_aVertices, uvs);
		mesh.UpdateIndices(0, indices);
		m_Wall.SetObject(mesh, "");
		m_Mesh = resource;
		m_Wall.SetOrigin(origin);
		m_Wall.Update();
		m_iVisibleColumns = vertexCount / 2;
		m_vLastVisualPosition = position;
		m_bPositionValid = true;
		return true;
	}

	//------------------------------------------------------------------------------------------------
	protected void ClearBarriers()
	{
		foreach (IEntity barrier : m_aBarriers)
		{
			if (barrier)
				SCR_EntityHelper.DeleteEntityAndChildren(barrier);
		}
		m_aBarriers.Clear();
		m_aBarrierPolygon.Clear();
	}

	//------------------------------------------------------------------------------------------------
	//! Native static bodies stop character movement and camera sweeps. Clients construct
	//! only their own private setup perimeter. No shared setup coordinates are replicated.
	protected void SetBarriers(array<vector> polygon)
	{
		if (GC_MapPolygon.SamePoints(m_aBarrierPolygon, polygon))
			return;
		ClearBarriers();
		if (polygon.Count() < 3 || polygon.Count() > 60)
			return;

		for (int i; i < polygon.Count(); i++)
		{
			if (!CreateBarrier(polygon[i], polygon[(i + 1) % polygon.Count()]))
			{
				ClearBarriers();
				PrintFormat("GC | Setup collision unavailable: %1", GetOwner().GetName(), level: LogLevel.ERROR);
				return;
			}
		}
		m_aBarrierPolygon.Copy(polygon);
	}

	//------------------------------------------------------------------------------------------------
	protected bool CreateBarrier(vector first, vector second)
	{
		BaseWorld world = GetOwner().GetWorld();
		vector direction = second - first;
		direction[1] = 0;
		float length = direction.Length();
		if (length < 0.001)
			return true;
		vector center = (first + second) * 0.5;
		center[1] = world.GetSurfaceY(center[0], center[2]);
		EntitySpawnParams spawn = new EntitySpawnParams();
		spawn.TransformMode = ETransformMode.WORLD;
		Math3D.AnglesToMatrix(Vector(direction.ToYaw(), 0, 0), spawn.Transform);
		spawn.Transform[3] = center;
		IEntity barrier = GetGame().SpawnEntity(GenericEntity, world, spawn);
		if (!barrier)
			return false;
		m_aBarriers.Insert(barrier);

		// The inner face stops prone bodies before the red surface. Overlap at corners.
		PhysicsGeom box = PhysicsGeom.CreateBox(Vector(4, 128, length + 4));
		if (!box)
			return false;
		int layers = EPhysicsLayerDefs.CharCollide | EPhysicsLayerDefs.Character | EPhysicsLayerDefs.Camera;
		ref PhysicsGeomDef shapes[] = {PhysicsGeomDef("Setup", box, "{7898C33735EFBBB0}Common/Materials/Game/Core/default.gamemat", layers)};
		Physics body = Physics.CreateStaticEx(barrier, shapes);
		if (!body)
			return false;
		// A meshless entity otherwise retains point bounds and is skipped by sweeps.
		barrier.SetFlags(EntityFlags.ACTIVE | EntityFlags.STATIC | EntityFlags.TRACEABLE);
		body.SetActive(ActiveState.ACTIVE);
		barrier.Update();
		return true;
	}

	//------------------------------------------------------------------------------------------------
	override void EOnFrame(IEntity owner, float timeSlice)
	{
		// Bound proximity/material work independently of the client's rendering FPS.
		m_fVisualElapsed += timeSlice;
		if (m_fVisualElapsed < 0.033)
			return;
		m_fVisualElapsed = 0;
		if (!m_bEnabled)
		{
			if (m_Wall || m_Material)
				ClearMesh();
			return;
		}
		GC_LobbyGameMode mode = GC_LobbyGameMode.GetGameMode();
		GC_LobbyPlayerController controller = GC_LobbyPlayerController.Cast(GetGame().GetPlayerController());
		IEntity character;
		if (controller)
			character = controller.GetControlledEntity();
		array<vector> polygon = m_aPolygon;
		if (m_Setup && controller)
			polygon = controller.GC_GetSetupPolygon();
		bool visible = m_bEnabled && mode && mode.GetState() == SCR_EGameModeState.GAME
			&& character && SCR_AIDamageHandling.IsAlive(character) && polygon && polygon.Count() >= 3
			&& m_aAudience.Contains(Replication.FindItemId(character));
		if (visible && m_Setup)
			visible = controller.GC_SetupActive();
		if (!visible)
		{
			if (m_Wall || m_Material)
				ClearMesh();
			return;
		}
		if (m_bSolid)
		{
			if (!Replication.IsServer() && m_Setup && m_bBlockMovement && !GC_MapPolygon.SamePoints(polygon, m_aSolidPolygon))
				SetBarriers(polygon);
			// Setup polygons arrive on the controller separately from this component.
			if (m_bFailed || (m_Wall && GC_MapPolygon.SamePoints(polygon, m_aSolidPolygon)))
				return;
			if ((!m_Wall && !CreateWall(polygon)) || !UpdateWallMesh(character.GetOrigin(), polygon))
			{
				ClearMesh();
				m_bFailed = true;
				PrintFormat("GC | Solid boundary wall unavailable: %1", owner.GetName(), level: LogLevel.ERROR);
				return;
			}
			m_aSolidPolygon.Copy(polygon);
			m_fOpacity = 1;
			m_Wall.SetFlags(EntityFlags.VISIBLE);
			return;
		}
		vector position = character.GetOrigin();
		position[1] = 0;
		float distanceSq = m_fRange * m_fRange;
		for (int i; i < polygon.Count(); i++)
		{
			vector first = polygon[i];
			vector second = polygon[(i + 1) % polygon.Count()];
			first[1] = 0;
			second[1] = 0;
			distanceSq = Math.Min(distanceSq, Math3D.PointLineSegmentDistanceSqr(position, first, second));
		}
		float fraction = 1 - Math.Sqrt(distanceSq) / m_fRange;
		if (!m_Wall && fraction > 0 && !m_bFailed)
		{
			m_bFailed = !CreateWall(polygon);
			if (m_bFailed)
				PrintFormat("GC | Boundary wall | mesh unavailable: %1", owner.GetName(), level: LogLevel.ERROR);
		}
		if (!m_Wall || m_bFailed)
			return;
		float opacity = m_fMaximumOpacity * fraction * fraction * (3 - 2 * fraction);
		m_fOpacity = opacity;
		if (fraction <= 0)
			m_Wall.ClearFlags(EntityFlags.VISIBLE);
		else
		{
			vector camera[4];
			owner.GetWorld().GetCurrentCamera(camera);
			position[1] = camera[3][1];
			vector horizontalMovement = position - m_vLastVisualPosition;
			horizontalMovement[1] = 0;
			if (!m_bPositionValid || horizontalMovement.LengthSq() > 0.01)
			{
				if (!UpdateWallMesh(position, polygon))
				{
					m_Wall.ClearFlags(EntityFlags.VISIBLE);
					return;
				}
			}
			// Altitude-only movement repositions the existing mesh instead of rebuilding it.
			vector origin = m_Wall.GetOrigin();
			if (Math.AbsFloat(origin[1] - position[1]) > 0.01)
			{
				origin[1] = position[1];
				m_Wall.SetOrigin(origin);
				m_Wall.Update();
			}
			m_Wall.SetFlags(EntityFlags.VISIBLE);
		}
	}

	//------------------------------------------------------------------------------------------------
	protected void Initialize()
	{
		if (SCR_Global.IsEditMode() || !GC_LobbyGameMode.GetGameMode())
			return;
		IEntity owner = GetOwner();
		m_Setup = GC_SetupZoneEntity.Cast(owner);
		m_AO = GC_AOLimitEntity.Cast(owner);
		if (!m_Setup && !m_AO)
			return;
		if (Replication.IsServer())
		{
			m_fRange = Math.Clamp(m_fRange, 1, 100);
			m_fHeight = Math.Clamp(m_fHeight, 0.5, 20);
			m_iColor = m_Color.PackToInt();
			Replication.BumpMe();
			m_Runtime = GC_LobbyGameMode.GetGameMode().GetBoundaries();
			m_Runtime.RegisterWall(this);
		}
		if (!System.IsConsoleApp())
			SetEventMask(owner, EntityEvent.FRAME);
	}

	//------------------------------------------------------------------------------------------------
	override void OnPostInit(IEntity owner)
	{
		super.OnPostInit(owner);
		if (!SCR_Global.IsEditMode())
			GetGame().GetCallqueue().CallLater(Initialize, 0);
	}

	//------------------------------------------------------------------------------------------------
	override void OnDelete(IEntity owner)
	{
		if (GetGame())
		{
			GetGame().GetCallqueue().Remove(Initialize);
		}
		if (m_Runtime)
			m_Runtime.UnregisterWall(this);
		ClearBarriers();
		ClearMesh();
		super.OnDelete(owner);
	}
}
