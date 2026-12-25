// Screens that the badge build leaves out. The callers still name their constructors, but no menu leads there:
// only the constructor symbol is needed, not the class.
#include <cstdlib>
extern "C" void s2_missing_screen(const char* name) { (void)name; abort(); }
#define GONE(id, sym) void gone_##id() __asm__(sym); void gone_##id() { s2_missing_screen(#id); }
GONE(lobby, "_ZN8dskLobbyC1Ev")
GONE(lan, "_ZN6dskLANC1Ev")
GONE(direct_ip, "_ZN11dskDirectIPC1Ev")
GONE(multiplayer, "_ZN14dskMultiPlayerC1Ev")
GONE(test, "_ZN7dskTestC1Ev")
GONE(play_replay, "_ZN12iwPlayReplayC1Ev")
GONE(map_debug, "_ZN10iwMapDebugC1ER13GameWorldViewb")
GONE(ai_debug, "_ZN9iwAIDebugC1ER13GameWorldViewRKSt6vectorIPK8AIPlayerSaIS5_EE")
GONE(map_generator, "_ZN14iwMapGeneratorC1ERN4rttr12mapGenerator11MapSettingsE")
GONE(random_map, "_ZN4rttr12mapGenerator15createRandomMapERKN5boost10filesystem4pathERKNS0_11MapSettingsE")
