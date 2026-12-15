#ifdef WORKBENCH
//! The engine rejects duplicate peers before creating a lobby player controller.
//! Mirror the stock launchers' enabled-profile numbering for this launch only.
class GC_PeerNames
{
	protected ref map<PeerConfig, string> m_Original = new map<PeerConfig, string>();
	protected ref map<PeerConfig, string> m_Launch = new map<PeerConfig, string>();

	//------------------------------------------------------------------------------------------------
	static GC_PeerNames Prepare(array<ref PeerConfig> peers, int delay, string login = "")
	{
		if (!peers || (peers.Count() < 2 && login.IsEmpty()) || !GetGame() || !GC_LobbyGameMode.Cast(GetGame().GetGameMode()))
			return null;

		GC_PeerNames names = new GC_PeerNames();
		names.Apply(peers, login);
		if (names.m_Original.IsEmpty())
			return null;

		thread RestoreAfterLaunch(names, delay);
		return names;
	}

	//------------------------------------------------------------------------------------------------
	protected string BaseName()
	{
		string name;
		PlayerController controller = GetGame().GetPlayerController();
		if (controller && GetGame().GetPlayerManager())
			name = GetGame().GetPlayerManager().GetPlayerName(controller.GetPlayerId());
		if (name.IsEmpty())
			name = SteamName();

		name.TrimInPlace();
		if (name.IsEmpty() || name.Contains("\"") || name.Contains("\\") || name.Contains("\r") || name.Contains("\n"))
			return "Player";

		return name;
	}

	//------------------------------------------------------------------------------------------------
	//! Edit mode has no player. Steam's local display name avoids using a Windows
	//! login or an online cache that may still contain a previous test alias.
	protected string SteamName()
	{
		string helper, profile;
		if (!Workbench.GetAbsolutePath("$GlobalConflictsLobbyDev:external/workbench/PeerName.js", helper) || !FileIO.FileExists(helper))
			return string.Empty;
		if (!Workbench.GetAbsolutePath("$profile:", profile))
			return string.Empty;

		string file = string.Format("GC_PeerName_%1_%2.txt", System.GetUnixTime(), Math.RandomInt(0, 1000000));
		ProcessHandle process = Workbench.RunProcess("wscript.exe //B //nologo //E:JScript \"" + helper + "\" \"" + profile + "/" + file + "\"");
		if (!process)
			return string.Empty;

		Workbench.WaitProcess(process, 1500);
		if (Workbench.IsRunningProcess(process))
			Workbench.KillProcess(process);
		else
			Workbench.FinishProcess(process);
		string path = "$profile:" + file;
		string name;
		if (!FileIO.FileExists(path))
			return string.Empty;

		FileHandle input = FileIO.OpenFile(path, FileMode.READ);
		if (input)
		{
			input.ReadLine(name);
			input.Close();
			FileIO.DeleteFile(path);
		}
		return name;
	}

	//------------------------------------------------------------------------------------------------
	protected void Apply(array<ref PeerConfig> peers, string login)
	{
		int index;
		string name;
		foreach (PeerConfig peer : peers)
		{
			if (!peer.Enabled)
				continue;

			index++;
			if (!peer.RplAutoJoin)
				continue;

			string args = peer.Params;
			args.ToLower();
			string extra;
			if (index > 1 && !args.Contains("-username"))
			{
				if (name.IsEmpty())
					name = BaseName();
				extra = string.Format(" -userName \"%1 (%2)\"", name, index);
			}
			if (!login.IsEmpty())
				extra += " -scrDefine GC_WORKBENCH_PEER_LOGIN -gcPeerPassword " + login;
			if (extra.IsEmpty())
				continue;

			m_Original.Set(peer, peer.Params);
			peer.Params += extra;
			m_Launch.Set(peer, peer.Params);
		}
	}

	//------------------------------------------------------------------------------------------------
	protected static void RestoreAfterLaunch(GC_PeerNames names, int delay)
	{
		ref GC_PeerNames keepAlive = names;
		Sleep(delay);
		keepAlive.Restore();
	}

	//------------------------------------------------------------------------------------------------
	void Restore()
	{
		foreach (PeerConfig peer, string args : m_Original)
		{
			if (peer && peer.Params == m_Launch.Get(peer))
				peer.Params = args;
		}
		m_Original.Clear();
		m_Launch.Clear();
	}
}

//! The stock tool has no launch event for adding server-only arguments or
//! preparing peer names. Keep both changes on its active direct-world config.
[BaseContainerProps()]
modded class DedicatedServerPluginCLI_Server
{
	//------------------------------------------------------------------------------------------------
	//! The server and auto-joining clients must compile the same scripts.
	//! Leave the whole launch alone if a peer supplies its own destination.
	protected bool GC_CanLoginPeers(array<ref PeerConfig> peers)
	{
		if (!peers)
			return false;

		bool found;
		foreach (PeerConfig peer : peers)
		{
			if (!peer.Enabled || !peer.RplAutoJoin)
				continue;

			string args = peer.Params;
			args.ToLower();
			if (args.Contains("-client") || args.Contains("-gcpeerpassword"))
				return false;

			found = true;
		}
		return found;
	}

	//------------------------------------------------------------------------------------------------
	override bool GetCLI(out string outParam, WorldEditorAPI api)
	{
		if (!super.GetCLI(outParam, api))
			return false;

		string current;
		api.GetWorldPath(current);
		if (m_World && current != m_World && !current.EndsWith(":" + m_World.GetPath()))
			return true;

		WorldEditor editor = Workbench.GetModule(WorldEditor);
		if (!editor || !GetGame() || !GC_LobbyGameMode.Cast(GetGame().GetGameMode()))
			return true;

		SCR_DedicatedServerPlugin plugin = SCR_DedicatedServerPlugin.Cast(editor.GetPlugin(SCR_DedicatedServerPlugin));
		if (!plugin)
			return true;

		// The stock plugin has no getters for its parameters or peer list.
		typename type = plugin.Type();
		bool runPeers, hasParams;
		string params;
		DedicatedServerPluginCLI config;
		array<ref PeerConfig> peers;
		for (int i, count = type.GetVariableCount(); i < count; i++)
		{
			string field = type.GetVariableName(i);
			if (field == "m_Config")
				type.GetVariableValue(plugin, i, config);
			else if (field == "m_sParams")
				hasParams = type.GetVariableValue(plugin, i, params);
			else if (field == "m_bRunPeers")
				type.GetVariableValue(plugin, i, runPeers);
			else if (field == "m_aPeersConfig")
				type.GetVariableValue(plugin, i, peers);
		}

		if (config != this || !runPeers)
			return true;

		// Direct-world servers can listen on every interface. Give only this
		// launch's auto-joining peers a fresh native login, never a saved password.
		params.ToLower();
		string login;
		if (hasParams && m_sAdminPassword.IsEmpty() && !params.Contains("-adminpassword")
			&& !params.Contains("-passwordadmin") && !params.Contains("-config") && GC_CanLoginPeers(peers))
			login = UUID.GenV4();

		if (GC_PeerNames.Prepare(peers, 1, login) && !login.IsEmpty())
			outParam += " -scrDefine GC_WORKBENCH_PEER_LOGIN -adminPassword " + login;
		return true;
	}
}

[WorkbenchPluginAttribute(name: "GC Peer Names", wbModules: { "WorldEditor" })]
class GC_PeerNameEvents : WorldEditorPlugin
{
	protected ref GC_PeerNames m_Pending;

	//------------------------------------------------------------------------------------------------
	override void OnGameModeStarted(string worldName, string gameMode, bool playFromCameraPos, vector cameraPosition, vector cameraAngles)
	{
		if (gameMode != "Server localhost + PeerTool")
			return;

		WorldEditor editor = Workbench.GetModule(WorldEditor);
		if (!editor)
			return;

		PeerPlugin plugin = PeerPlugin.Cast(editor.GetPlugin(PeerPlugin));
		if (plugin)
			m_Pending = GC_PeerNames.Prepare(plugin.PeersWindows, plugin.launchDelay * 1000 + 100);
	}

	//------------------------------------------------------------------------------------------------
	override void OnGameModeEnded()
	{
		if (m_Pending)
			m_Pending.Restore();
		m_Pending = null;
	}
}
#endif
