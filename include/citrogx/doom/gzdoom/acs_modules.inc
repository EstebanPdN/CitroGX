// Include once after the GZDoom behavior types are available.
// Match before the loader decrypts or unescapes any strings. Cache only the
// generated module index, never a pointer into a different level's data.
static TMap<FBehavior *, int> NativeACSModules;

static int MatchNativeACS(const uint8_t *bytes, int length)
{
#define LOD3DS_ACS_MATCH
#include "lod_acs_native.inc"
#undef LOD3DS_ACS_MATCH
	return 0;
}
