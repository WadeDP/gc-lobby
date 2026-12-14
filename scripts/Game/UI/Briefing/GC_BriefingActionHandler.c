//! Executes validated non-rendering actions emitted by briefing interaction tags.
class GC_BriefingActionHandler
{
	protected static const string ACTION_DEBUG_PRINT = "debug_print";

	static void Execute(string actionId)
	{
		switch (actionId)
		{
			case ACTION_DEBUG_PRINT:
				Print("GC | Briefing action clicked");
				break;

			default:
				PrintFormat("GC | Unsupported briefing action: %1", actionId);
				break;
		}
	}
}
