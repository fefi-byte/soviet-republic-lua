// mods_test.c : checks src/mods_find.c (mods from workshop items) in an empty folder. Windows or Wine: mods_test.exe <folder>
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
#include "../src/mods_find.c"
static char R[MAX_PATH], content[MAX_PATH], wip[MAX_PATH]; static int bad;
static void Put(const char* rel, const char* text)
{
    char p[MAX_PATH * 2]; snprintf(p, sizeof p, "%s\\%s", R, rel); for (char* c = p + 3; *c; ++c) if (*c == '\\') { *c = 0; CreateDirectoryA(p, 0); *c = '\\'; }
    HANDLE f = CreateFileA(p, GENERIC_WRITE, 0, 0, CREATE_ALWAYS, 0, 0); DWORD w; WriteFile(f, text, (DWORD)strlen(text), &w, 0); CloseHandle(f);
}
static int Has(const char* rel, const char* text) { char p[MAX_PATH * 2]; snprintf(p, sizeof p, "%s\\%s", R, rel); char* t = ReadAll(p); int ok = text ? t && !strcmp(t, text) : t != 0; free(t); return ok; }
static void Check(const char* what, int ok) { printf("%s  %s\n", ok ? "ok   " : "WRONG", what); if (!ok) { ++bad; puts(g_log); } }
static void Run(void) { g_log[0] = 0; g_nItem = 0; ItemsScan(wip); ItemsScan(content); }
int main(int c, char** v)
{
    if (c < 2) return 2; GetFullPathNameA(v[1], MAX_PATH, R, 0); CreateDirectoryA(R, 0);
    snprintf(g_dir, sizeof g_dir, "%s\\loader\\plugins\\lua", R); snprintf(content, sizeof content, "%s\\content", R); snprintf(wip, sizeof wip, "%s\\game\\workshop_wip", R);
    #define M "loader\\plugins\\lua\\mods\\"
    #define I "content\\111\\plugins\\lua\\mods\\"
    #define O "game\\workshop_wip\\222\\plugins\\lua\\mods\\"
    static char m[64][MAX_PATH]; char p[MAX_PATH * 2];
    Put(M "alpha\\main.lua", ""); Put(I "alpha\\main.lua", ""); Put(I "beta\\main.lua", ""); Put(I "gamma\\main.lua", ""); Put(O "gamma\\main.lua", ""); Put("content\\333\\house\\building.ini", ""); Put("content\\abc\\plugins\\lua\\mods\\no\\main.lua", "");
    Run(); int n = ModList(m, 64); Check("three mods from three places", n == 3 && !strcmp(m[0], "alpha") && !strcmp(m[1], "beta") && !strcmp(m[2], "gamma"));
    Check("loader folder first", !strcmp(ModBase("alpha"), g_dir)); Check("own item before the subscribed one", strstr(ModBase("gamma"), "workshop_wip\\222") != 0); Check("subscribed item", strstr(ModBase("beta"), "content\\111") != 0);
    LuaPath(p, sizeof p, "mods\\beta\\main.lua"); Check("path of a workshop mod", IsFile(p)); LuaPath(p, sizeof p, "research"); Check("path of the loader folder", !strncmp(p, g_dir, strlen(g_dir)));
    g_off = 1; Check("switched off in lua.ini", ModList(m, 64) == 2); g_off = 0;
    puts(bad ? "FAILED" : "all passed"); return bad != 0;
}
