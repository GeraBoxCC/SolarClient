#include "Core.h"

#ifdef CC_BUILD_PLUGINS
#include "Game.h"
#include "Utils.h"
#include "Logger.h"
#include "String_.h"
#include "Chat.h"
#include "Platform.h"
#define INTERNAL_PLUGIN_HDR
#include "PluginAPI.h"

static void LoadPlugin(const cc_string* path, void* obj, int isDirectory) {
	void* lib;
	void* verSym;  /* EXPORT int Plugin_ApiVersion = GAME_API_VER; */
	void* compSym; /* EXPORT struct IGameComponent Plugin_Component = { (whatever) } */
	int ver;
	if (isDirectory) return;

	/* ignore accepted.txt, deskop.ini, .pdb files, etc */
	if (!String_CaselessEnds(path, &DynamicLib_Ext)) return;
	/* don't try to load 32 bit plugins on 64 bit OS or vice versa */
	if (sizeof(void*) == 4 && String_ContainsConst(path, "_64.")) return;
	if (sizeof(void*) == 8 && String_ContainsConst(path, "_32.")) return;

	lib = DynamicLib_Load2(path);
	if (!lib) { Logger_DynamicLibWarn("Cargando", path); return; }

	verSym  = DynamicLib_Get2(lib, "Plugin_ApiVersion");
	if (!verSym)  { Logger_DynamicLibWarn("Obteniendo version de", path); return; }
	compSym = DynamicLib_Get2(lib, "Plugin_Component");
	if (!compSym) { Logger_DynamicLibWarn("Iniciando", path); return; }

	ver = *((int*)verSym);
	if (ver < GAME_API_VER) {
		Chat_Add1("&cEl plugin %s esta desactualizado! Consigue una version mas reciente.", path);
		return;
	} else if (ver > GAME_API_VER) {
		Chat_Add1("&cTu juego es muy viejo para el plugin %s! Actualizalo.", path);
		return;
	}

	Game_AddComponent((struct IGameComponent*)compSym);
}

void Plugins_LoadAll(void) {
	static const cc_string dir = String_FromConst("plugins");
	cc_result res;

	Utils_EnsureDirectory("plugins");
	res = Directory_Enum(&dir, NULL, LoadPlugin);
	if (res) Logger_SysWarn(res, "Listando carpeta de plugins");
}
#else
void Plugins_LoadAll(void) { }
#endif