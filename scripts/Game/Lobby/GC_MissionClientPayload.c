//! Only typed UI fields may cross the server-to-client boundary. Never forward website JSON.
class GC_MissionClientPayload
{
	protected static void CopyText(JsonLoadContext source, JsonSaveContext target, string field)
	{
		string value;
		if (!source.ReadValue(field, value))
			return;
		if (field == "thumbnail" && (value.Contains(":") || value.Contains("..") || value.Contains("\\") || value.StartsWith("/")))
			return;
		target.WriteValue(field, value);
	}

	//------------------------------------------------------------------------------------------------
	protected static bool IsScenario(string path)
	{
		if (!path.StartsWith("{") || path.IndexOf("}Missions/") != 17 || !path.EndsWith(".conf")
			|| path.Contains("..") || path.Contains(":") || path.Contains("\\"))
			return false;
		for (int i = 1; i <= 16; i++)
		{
			if (!"0123456789abcdefABCDEF".Contains(path.Substring(i, 1)))
				return false;
		}
		return true;
	}

	//------------------------------------------------------------------------------------------------
	static string Mission(JsonLoadContext source, string kind, string expectedId = "")
	{
		string id;
		if (!source.ReadValue("id", id) || !GC_MissionServerConnection.IsRequestId(id))
			return "";
		if (!expectedId.IsEmpty() && id != expectedId)
			return "";

		JsonSaveContext target = new JsonSaveContext();
		target.WriteValue("id", id);
		CopyText(source, target, "name");
		CopyText(source, target, "tags");
		if (kind != "detail")
		{
			int minimum, maximum;
			if (source.ReadValue("minPlayers", minimum))
				target.WriteValue("minPlayers", minimum);
			if (source.ReadValue("maxPlayers", maximum))
				target.WriteValue("maxPlayers", maximum);
		}
		if (kind != "query")
		{
			CopyText(source, target, "description");
			CopyText(source, target, "thumbnail");
		}
		if (kind == "vote")
		{
			// Only forward GUID-qualified mission headers for local preview lookup.
			string scenario;
			if (source.ReadValue("scenario", scenario) && IsScenario(scenario))
				target.WriteValue("scenario", scenario);
			CopyText(source, target, "missionType");
			CopyText(source, target, "author");
			CopyText(source, target, "mods");
			CopyText(source, target, "plays");
			CopyText(source, target, "lastPlayed");
		}
		else if (kind == "query" || kind == "detail")
		{
			bool available;
			source.ReadValue("available", available);
			target.WriteValue("available", available);
			if (kind == "detail")
				CopyText(source, target, "addons");
		}
		else
			return "";
		return target.SaveToString();
	}

	//------------------------------------------------------------------------------------------------
	static string Admin(string payload, string action, string mission, string launchId)
	{
		JsonLoadContext source = new JsonLoadContext(false);
		if (!source.LoadFromString(payload))
			return "";
		if (action == "detail")
			return Mission(source, action, mission);

		JsonSaveContext target = new JsonSaveContext();
		if (action == "launch")
		{
			string requestId, state;
			launchId.ToLower();
			if (!source.ReadValue("requestId", requestId) || requestId != launchId || !source.ReadValue("status", state))
				return "";
			if (state != "queued" && state != "running" && state != "completed" && state != "failed")
				return "";
			target.WriteValue("status", state);
		}
		else if (action == "query")
		{
			array<string> rows = {};
			int next;
			if (!source.ReadValue("rows", rows) || rows.Count() > 25 || !source.ReadValue("nextOffset", next))
				return "";
			foreach (int index, string row : rows)
			{
				JsonLoadContext item = new JsonLoadContext(false);
				if (!item.LoadFromString(row))
					return "";
				string clean = Mission(item, "query");
				if (clean.IsEmpty())
					return "";
				rows[index] = clean;
			}
			target.WriteValue("rows", rows);
			target.WriteValue("nextOffset", next);
		}
		else
			return "";
		return target.SaveToString();
	}
}
