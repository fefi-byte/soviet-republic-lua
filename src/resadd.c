// ---------------------------------------------------------------- 0.7.1: resource_add (goods from Lua)
// resources.dll reads plugins\resources.ini with CreateFileA when the game starts. Lua gives it plugins\lua\_resources.ini instead: the text of the
// real file plus the entries from resources\*.lua and mods\<mod>\resources\*.lua. The real file is never changed.
// The loader gets the same version for its warning "resource missing" (section [list]).
#include "resource_add_lua.h"
static char g_resDir[MAX_PATH];                                        // folder of resources.dll with resources.ini
static char g_goodsIni[MAX_PATH * 2]; static int g_nGoodsFiles, g_goodsOk, g_goodsRead;
static struct { char name[32], picture_[32]; } g_goodsPic[64]; static int g_nGoodsPic;
static char g_modDir[64][MAX_PATH]; static int g_nModDir;            // mods with their own media_soviet folder
static int GoodsFiles(char names[][MAX_PATH], int max)
{
    int n = FindInto("resources", names, 0, max); static char m[64][MAX_PATH]; int k = ModList(m, 64); char rel[MAX_PATH];
    for (int i = 0; i < k; ++i) { snprintf(rel, sizeof rel, "mods\\%s\\resources", m[i]); n = FindInto(rel, names, n, max); }
    return n;
}
static void ModDirs(void)
{
    static char m[64][MAX_PATH]; int k = ModList(m, 64), n = 0; char p[MAX_PATH * 2];
    for (int i = 0; i < k; ++i) { snprintf(p, sizeof p, "%s\\mods\\%s\\media_soviet", ModBase(m[i]), m[i]); DWORD a = GetFileAttributesA(p);
        if (a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY)) strcpy(g_modDir[n++], m[i]); }
    g_nModDir = n;
}
static char g_goodsNames[64][MAX_PATH];
static void GoodsFind(void) { ModDirs(); g_nGoodsFiles = GoodsFiles(g_goodsNames, 64); }      // once at the start
static void GoodsMerge(void)                                          // resources.dll has just been loaded: g_resDir is its folder
{
    char (*names)[MAX_PATH] = g_goodsNames; int n = g_nGoodsFiles; if (!n) return;
    char p[MAX_PATH * 2]; snprintf(p, sizeof p, "%s\\resources.ini", g_resDir); char* before_ = ReadAll(p);
    lua_State* s = luaL_newstate(); if (!s) { free(before_); return; }
    luaL_requiref(s, "_G", luaopen_base, 1); luaL_requiref(s, "table", luaopen_table, 1); luaL_requiref(s, "string", luaopen_string, 1);
    luaL_requiref(s, "math", luaopen_math, 1); luaL_requiref(s, "utf8", luaopen_utf8, 1); lua_settop(s, 0);
    Harden(s);
    lua_pushcfunction(s, l_log); lua_setglobal(s, "log"); lua_pushcfunction(s, l_log); lua_setglobal(s, "print");
    lua_pushboolean(s, 0); lua_setglobal(s, "WR_LIVE"); lua_pushstring(s, VERSION); lua_setglobal(s, "WRSR_LUA_VERSION");
    if (luaL_loadbufferx(s, (const char*)kResourceAdd, sizeof kResourceAdd, "=resource_add", "t") != LUA_OK) LOG("resource_add: %s", lua_tostring(s, -1));
    else if (DefRun(s, "resource_add", 0)) {
        for (int i = 0; i < n; ++i) {
            LuaPath(p, sizeof p, names[i]);
            if (luaL_loadfilex(s, p, "t") != LUA_OK) { LOG("%s: %s", names[i], lua_tostring(s, -1)); lua_pop(s, 1); continue; }
            DefRun(s, names[i], 0); lua_settop(s, 0);
        }
        lua_getglobal(s, "__resource_merge"); lua_pushstring(s, before_ ? before_ : "");
        if (CountedCall(s, 1, 3, 200000000) != LUA_OK) LOG("resources: %s", lua_tostring(s, -1));
        else {
            for (int i = 1; lua_rawgeti(s, 2, i) == LUA_TSTRING; ++i) { LOG("resources: %s", lua_tostring(s, -1)); lua_pop(s, 1); } lua_settop(s, 3);
            lua_pushnil(s);
            while (lua_next(s, 3)) { const char* a = lua_tostring(s, -2), *b = lua_tostring(s, -1);
                if (a && b && g_nGoodsPic < 64 && strlen(a) < 32 && strlen(b) < 32) { strcpy(g_goodsPic[g_nGoodsPic].name, a); strcpy(g_goodsPic[g_nGoodsPic++].picture_, b); } lua_pop(s, 1); }
            size_t l = 0; const char* fresh_v = lua_isstring(s, 1) ? lua_tolstring(s, 1, &l) : 0;
            if (fresh_v) {
                snprintf(g_goodsIni, sizeof g_goodsIni, "%s\\_resources.ini", g_dir); DWORD w = 0;
                HANDLE f = CreateFileA(g_goodsIni, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
                if (f != INVALID_HANDLE_VALUE) { g_goodsOk = WriteFile(f, fresh_v, (DWORD)l, &w, NULL) && w == l; CloseHandle(f); }
                if (!g_goodsOk) LOG("resources: could not write %s", g_goodsIni);
            }
        }
    }
    lua_close(s); free(before_);
}
static int IsGoodsIni(const char* p) { return p && g_goodsOk && strlen(p) >= 13 && EndsPath(p, "resources.ini") && !EndsPath(p, "_resources.ini"); }
typedef HANDLE (WINAPI* t_CreateFileA)(LPCSTR, DWORD, DWORD, LPSECURITY_ATTRIBUTES, DWORD, DWORD, HANDLE); static t_CreateFileA g_origGoodsOpen;
static HANDLE WINAPI GoodsOpen(LPCSTR p, DWORD a, DWORD sh, LPSECURITY_ATTRIBUTES sa, DWORD c, DWORD fl, HANDLE t)
{
    if (IsGoodsIni(p) && !(a & GENERIC_WRITE)) { p = g_goodsIni; g_goodsRead = 1; }
    return g_origGoodsOpen(p, a, sh, sa, c, fl, t);
}
static void GoodsHook(HMODULE m, const wchar_t* path_)                // resources.dll has just been loaded, not started yet
{
    WideCharToMultiByte(CP_ACP, 0, path_, -1, g_resDir, sizeof g_resDir, 0, 0); g_resDir[sizeof g_resDir - 1] = 0; CutLast(g_resDir);
    if (!g_resDir[0]) snprintf(g_resDir, sizeof g_resDir, "%s", H->pluginDir);
    GoodsMerge();
    if (g_goodsOk && !H->patchIat(m, "KERNEL32.dll", "CreateFileA", (void*)GoodsOpen, (void**)&g_origGoodsOpen, "lua resources.ini")) LOG("resources: resources.dll reads its file differently - resource_add off");
}
static void GoodsCheck(void)                                          // all plugins are loaded
{
    if (g_nGoodsFiles && !g_goodsRead) LOG("resources: resources.dll is not running (tesmioloader.ini: [plugins] resources=1) - goods from resource_add are missing");
}
// file the game does not find: from mods\<mod>\media_soviet\..., otherwise for new goods the picture of another good
static const char* ModFile(const char* p, char* buf, size_t n)
{
    if (!p || (!g_nModDir && !g_nGoodsPic)) return 0; const char* r = 0;
    for (const char* c = p; *c; ++c) if (!_strnicmp(c, "media_soviet", 12) && (c[12] == '/' || c[12] == '\\')) r = c + 13;
    if (!r || strstr(r, "..")) return 0; const char* e = strrchr(r, '.');
    if (!e || (_stricmp(e, ".png") && _stricmp(e, ".dds") && _stricmp(e, ".nmf") && _stricmp(e, ".mtl"))) return 0;
    for (int i = 0; i < g_nModDir; ++i) { snprintf(buf, n, "%s\\mods\\%s\\media_soviet\\%s", ModBase(g_modDir[i]), g_modDir[i], r); if (GetFileAttributesA(buf) != INVALID_FILE_ATTRIBUTES) return buf; }
    if (!_strnicmp(r, "resources", 9) && (r[9] == '/' || r[9] == '\\') && !_stricmp(e, ".png"))
        for (int i = 0; i < g_nGoodsPic; ++i) { size_t k = strlen(g_goodsPic[i].name);
            if ((size_t)(e - r - 10) == k && !_strnicmp(r + 10, g_goodsPic[i].name, k)) { snprintf(buf, n, "%.*sresources/%s.png", (int)(r - p), p, g_goodsPic[i].picture_); return buf; } }
    return 0;
}
static int l_resource_caption(lua_State* s)                          // __resource_caption(good, text_id[, rouble, dollar]): price only as long as the game has none (the price rule only acts from the next economy tick)
{
    unsigned char* r = Resource(luaL_checkstring(s, 1)); int id = (int)luaL_checkinteger(s, 2);
    if (r) { *(int*)(r + 0x40) = id; float rub = (float)luaL_optnumber(s, 3, 0), usd = (float)luaL_optnumber(s, 4, 0);
        if (rub > 0 && *(float*)(r + 0x5C) <= 0) { *(float*)(r + 0x5C) = rub; *(float*)(r + 0x64) = rub * (0.95f / 1.05f); }
        if (usd > 0 && *(float*)(r + 0x58) <= 0) { *(float*)(r + 0x58) = usd; *(float*)(r + 0x60) = usd * (0.95f / 1.05f); } }
    lua_pushboolean(s, r != 0); return 1;
}
