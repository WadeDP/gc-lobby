//! Worlds without a chat entity still need the engine's command transport.
//! Never provide a public channel or forward text sent to this fallback.
class GC_AdminCommandChannel : BaseChatChannel
{
	//------------------------------------------------------------------------------------------------
	override bool IsAvailable(BaseChatComponent sender)
	{
		return false;
	}

	//------------------------------------------------------------------------------------------------
	override bool ProcessMessage(BaseChatComponent sender, string message, bool isAuthority)
	{
		return false;
	}

	//------------------------------------------------------------------------------------------------
	override bool IsDelivering(BaseChatComponent sender, BaseChatComponent receiver)
	{
		return false;
	}
}
