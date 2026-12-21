[ComponentEditorProps(category: "GC Lobby/Mission", description: "Allow F8 driving from another seat in this vehicle. One AI driver life per vehicle.")]
class GC_AIDriverComponentClass : ScriptComponentClass
{
}

//! Place on the vehicle root. The game mode owns runtime overrides and driver lives.
class GC_AIDriverComponent : ScriptComponent
{
}
