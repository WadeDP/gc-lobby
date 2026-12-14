//! Positions count arguments after the command, starting at one.
class GC_ChatArguments
{
	static const string PM = "pm";

	//------------------------------------------------------------------------------------------------
	static int PlayerSlot(string command)
	{
		if (command == PM && SCR_Global.IsAdmin())
			return 1;

		return 0;
	}

	//------------------------------------------------------------------------------------------------
	//! A space terminates an argument only outside quotes. Double embedded quotes.
	//! Return the separator offset or -1 for an unfinished argument.
	static int Read(string input, out string token)
	{
		int end;
		if (!input.StartsWith("\""))
		{
			end = input.IndexOf(" ");
			token = input;
			if (end >= 0)
				token = input.Substring(0, end);

			return end;
		}

		int start = 1;
		while (start < input.Length())
		{
			end = input.IndexOfFrom(start, "\"");
			if (end < 0)
				break;

			if (end + 1 < input.Length() && input.Substring(end + 1, 1) == "\"")
			{
				start = end + 2;
				continue;
			}

			token = input.Substring(1, end - 1);
			token.Replace("\"\"", "\"");
			if (end + 1 < input.Length() && input.Substring(end + 1, 1) == " ")
				return end + 1;

			return -1;
		}

		token = input.Substring(1, input.Length() - 1);
		token.Replace("\"\"", "\"");
		return -1;
	}

	//------------------------------------------------------------------------------------------------
	static string Quote(string name)
	{
		if (!name.Contains(" ") && !name.Contains("\""))
			return name;

		name.Replace("\"", "\"\"");
		return "\"" + name + "\"";
	}

	//------------------------------------------------------------------------------------------------
	//! Stop parsing as soon as the command has no more player slots. Message text is opaque.
	static bool PlayerPrefix(string draft, string command, out string before, out string prefix)
	{
		int offset = draft.IndexOf(" ") + 1;
		if (!offset)
			return false;

		int slot = PlayerSlot(command);
		for (int position = 1; position <= slot; position++)
		{
			while (offset < draft.Length() && draft.Substring(offset, 1) == " ")
				offset++;

			int end = Read(draft.Substring(offset, draft.Length() - offset), prefix);
			if (end < 0)
			{
				if (position != slot)
					return false;

				before = draft.Substring(0, offset);
				prefix.ToLower();
				return true;
			}

			offset += end + 1;
		}

		return false;
	}

	//------------------------------------------------------------------------------------------------
	//! Never resolve an abbreviated or ambiguous display name to a private recipient.
	static int FindPlayer(string name)
	{
		if (name.IsEmpty())
			return 0;

		name.ToLower();
		PlayerManager players = GetGame().GetPlayerManager();
		array<int> ids = {};
		players.GetPlayers(ids);
		int match;
		foreach (int id : ids)
		{
			string candidate = players.GetPlayerName(id);
			candidate.ToLower();
			if (candidate != name)
				continue;

			if (match)
				return -1;

			match = id;
		}

		return match;
	}
}
