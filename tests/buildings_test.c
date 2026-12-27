// buildings_test.c : checks src/buildings.c (mods from workshop items, copies of buildings) in an empty folder. Windows or Wine: buildings_test.exe <folder>
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
static char g_log[65536]; static int g_off;
static void Log(const char* f, ...) { va_list a; va_start(a, f); size_t n = strlen(g_log); vsnprintf(g_log + n, sizeof g_log - n - 2, f, a); strcat(g_log, "\n"); va_end(a); }
#define LOG Log
static int ConfigInt(const char* i, const char* s, const char* k, int d) { return g_off && !strcmp(s, "mods") && !strcmp(k, "beta") ? 0 : d; }
static struct { int (*configInt)(const char*, const char*, const char*, int); void* exeModule; } g_host = { ConfigInt, 0 }, *H = &g_host;
static char g_dir[MAX_PATH];
static int LuaIni(const char* s, const char* k, int d) { return ConfigInt("lua.ini", s, k, d); }
static char* ReadAll(const char* p)
{
    HANDLE f = CreateFileA(p, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL); if (f == INVALID_HANDLE_VALUE) return 0;
    DWORD n = GetFileSize(f, NULL), r = 0; char* t = (char*)malloc(n + 1); ReadFile(f, t, n, &r, NULL); t[r] = 0; CloseHandle(f); return t;
}
#include "../src/buildings.c"
static char R[MAX_PATH], content[MAX_PATH], wip[MAX_PATH]; static int bad;
static void Put(const char* rel, const char* text)
{
    char p[MAX_PATH * 2]; snprintf(p, sizeof p, "%s\\%s", R, rel); for (char* c = p + 3; *c; ++c) if (*c == '\\') { *c = 0; CreateDirectoryA(p, 0); *c = '\\'; }
    HANDLE f = CreateFileA(p, GENERIC_WRITE, 0, 0, CREATE_ALWAYS, 0, 0); DWORD w; WriteFile(f, text, (DWORD)strlen(text), &w, 0); CloseHandle(f);
}
static int Has(const char* rel, const char* text) { char p[MAX_PATH * 2]; snprintf(p, sizeof p, "%s\\%s", R, rel); char* t = ReadAll(p); int ok = text ? t && !strcmp(t, text) : t != 0; free(t); return ok; }
static void Check(const char* what, int ok) { printf("%s  %s\n", ok ? "ok   " : "WRONG", what); if (!ok) { ++bad; puts(g_log); } }
static void Run(void) { g_log[0] = 0; g_nItem = 0; ItemsScan(content); BuildingsSync(wip, content); }
static void Remove(const char* rel) { char p[MAX_PATH * 2], q[MAX_PATH * 2]; static int n; snprintf(p, sizeof p, "%s\\%s", R, rel); snprintf(q, sizeof q, "%s\\removed%d", R, n++); if (!MoveFileA(p, q)) printf("could not move %s\n", p); }
int main(int c, char** v)
{
    if (c < 2) return 2; GetFullPathNameA(v[1], MAX_PATH, R, 0); CreateDirectoryA(R, 0);
    snprintf(g_dir, sizeof g_dir, "%s\\loader\\plugins\\lua", R); snprintf(content, sizeof content, "%s\\content", R); snprintf(wip, sizeof wip, "%s\\game\\workshop_wip", R);
    #define M "loader\\plugins\\lua\\mods\\"
    #define I "content\\111\\plugins\\lua\\mods\\"
    #define W "\\media_soviet\\workshop_wip\\"
    Put(M "alpha\\main.lua", ""); Put(M "alpha" W "91\\workshopconfig.ini", "id 91\n"); Put(M "alpha" W "91\\house\\building.ini", "one");
    Put(I "beta\\main.lua", ""); Put(I "beta" W "92\\workshopconfig.ini", "id 92\n"); Put(I "beta" W "92\\mill\\building.ini", "two");
    Put(I "alpha\\main.lua", ""); Put("game\\x", "");
    static char m[64][MAX_PATH]; char p[MAX_PATH * 2];
    Run(); int n = ModList(m, 64); Check("two mods, alpha from the loader folder", n == 2 && !strcmp(m[0], "alpha") && !strcmp(m[1], "beta") && !strcmp(ModBase("alpha"), g_dir));
    LuaPath(p, sizeof p, "mods\\beta\\main.lua"); Check("path of a workshop mod", strstr(p, "content\\111\\plugins\\lua\\mods\\beta\\main.lua") && IsFile(p));
    LuaPath(p, sizeof p, "research"); Check("path of the loader folder", !strncmp(p, g_dir, strlen(g_dir)));
    Check("buildings copied", Has("game\\workshop_wip\\91\\house\\building.ini", "one") && Has("game\\workshop_wip\\92\\mill\\building.ini", "two") && Has("game\\workshop_wip\\92\\_lua_mod.txt", 0));
    Run(); Check("second start copies nothing", strstr(g_log, "91 of mod alpha: up to date") && strstr(g_log, "92 of mod beta: up to date"));
    Put(I "beta" W "92\\mill\\building.ini", "two, new"); Run(); Check("update of the mod", Has("game\\workshop_wip\\92\\mill\\building.ini", "two, new") && strstr(g_log, "92 of mod beta: 1 files"));
    Put("game\\workshop_wip\\93\\workshopconfig.ini", "somebody else"); Put("game\\workshop_wip\\93\\a\\building.ini", "keep"); Put(M "alpha" W "93\\workshopconfig.ini", "id 93"); Put(M "alpha" W "93\\a\\building.ini", "no");
    Run(); Check("foreign folder untouched", Has("game\\workshop_wip\\93\\a\\building.ini", "keep") && !Has("game\\workshop_wip\\93\\_lua_mod.txt", 0) && strstr(g_log, "left alone"));
    Put("game\\workshop_wip\\94\\workshopconfig.ini", "id 94\r\n"); Put("game\\workshop_wip\\94\\a\\building.ini", "old"); Put(M "alpha" W "94\\workshopconfig.ini", "id 94\n"); Put(M "alpha" W "94\\a\\building.ini", "new");
    Run(); Check("older copy by hand replaced, old one kept", Has("game\\workshop_wip\\94\\a\\building.ini", "new") && Has("game\\workshop_wip\\94\\_lua_mod.txt", 0) && strstr(g_log, "94: folder moved"));
    g_off = 1; Run(); Check("mod switched off: buildings moved away", !Has("game\\workshop_wip\\92\\workshopconfig.ini", 0) && ModList(m, 64) == 1); g_off = 0;
    Run(); Check("mod on again", Has("game\\workshop_wip\\92\\mill\\building.ini", "two, new"));
    Put("content\\92\\workshopconfig.ini", "real item"); Run(); Check("real workshop item goes first", !Has("game\\workshop_wip\\92\\workshopconfig.ini", 0) && strstr(g_log, "is subscribed")); Remove("content\\92");
    Run(); Remove("content\\111"); Run(); Check("item unsubscribed", !Has("game\\workshop_wip\\92\\workshopconfig.ini", 0) && Has("game\\workshop_wip\\91\\house\\building.ini", "one") && Has("game\\workshop_wip\\93\\a\\building.ini", "keep"));
    #define F "game\\workshop_wip\\3856890137\\"
    Put(F "von-lua-dll.txt", ""); Put(F "filterwerkstatt\\building.ini", "x"); g_log[0] = 0; OldFilterCopy(wip, content); Check("old filter workshop kept without the subscription", Has(F "filterwerkstatt\\building.ini", "x"));
    Put("content\\3856890137\\filterwerkstatt\\building.ini", "x"); OldFilterCopy(wip, content); Check("... and moved away with it", !Has(F "filterwerkstatt\\building.ini", 0));
    Put(F "filterwerkstatt\\building.ini", "own"); OldFilterCopy(wip, content); Check("folder without mark untouched", Has(F "filterwerkstatt\\building.ini", "own"));
    puts(bad ? "FAILED" : "all passed"); return bad != 0;
}
