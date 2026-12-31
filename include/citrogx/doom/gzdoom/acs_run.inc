// Include in DLevelScript::RunScript after the state checks and stack setup.
// Continue the surrounding function at acs_native_done for cleanup.
	// Only the checked entry and resume offsets in this fixed package are executable.
	if (state == SCRIPT_Running && fmt == ACS_LittleEnhanced)
	{
		if (auto module = NativeACSModules.CheckKey(activeBehavior))
		{
			switch (*module)
			{
#include "lod_acs_native.inc"
			}
		}
	}
	if (state == SCRIPT_Running)
		I_Error("No native ACS entry for %s", ScriptPresentation(script).GetChars());
	goto acs_native_done;
acs_native_runaway:
	Printf ("Runaway %s terminated\n", ScriptPresentation(script).GetChars());
	state = SCRIPT_PleaseRemove;
