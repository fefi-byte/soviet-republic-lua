// ---------------------------------------------------------------- mods in plugins\lua\mods and in workshop items
// A workshop item brings its Lua mods in <item>\plugins\lua\mods\<mod>\main.lua and its buildings as the game wants them: a folder per building
// beside workshopconfig.ini. The buildings are loaded by the game, nothing is copied. Items are looked for in
//   media_soviet\workshop_wip\<number>            items of your own, not published yet (first, so that you can work on a published one)
//   steamapps\workshop\content\784150\<number>   subscribed items
// A mod in plugins\lua\mods goes before both. lua.ini: [mods] <mod> = 0 switches one off. Used by tests/mods_test.c as well.
static char g_item[64][MAX_PATH]; static int g_nItem;                 // <item>\plugins\lua of the workshop items that bring mods
static struct { char name[48]; int item; } g_modAt[128]; static int g_nModAt;       // mod -> item, -1 = plugins\lua
static int IsDir(const char* p) { DWORD a = GetFileAttributesA(p); return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY); }
static int IsFile(const char* p) { DWORD a = GetFileAttributesA(p); return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY); }
static int Digits(const char* p) { if (!*p) return 0; for (; *p; ++p) if (*p < '0' || *p > '9') return 0; return 1; }
static void CutLast(char* p) { char* s = strrchr(p, '\\'); if (s) *s = 0; else *p = 0; }
static void ItemsScan(const char* content)                            // adds the items with mods in this folder
{
    char p[MAX_PATH * 2]; snprintf(p, sizeof p, "%s\\*", content); WIN32_FIND_DATAA fd; HANDLE h = FindFirstFileA(p, &fd); if (h == INVALID_HANDLE_VALUE) return; int a = g_nItem;
    do { if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || !Digits(fd.cFileName) || g_nItem >= 64) continue;
        snprintf(p, sizeof p, "%s\\%s\\plugins\\lua\\mods", content, fd.cFileName); if (strlen(p) >= MAX_PATH || !IsDir(p)) continue;
        CutLast(p); strcpy(g_item[g_nItem++], p);
    } while (FindNextFileA(h, &fd));
    FindClose(h); qsort(g_item[a], g_nItem - a, MAX_PATH, (int(*)(const void*, const void*))_stricmp);
}
static int ModAt(const char* name) { for (int i = 0; i < g_nModAt; ++i) if (!_stricmp(g_modAt[i].name, name)) return i; return -1; }
static const char* ModBase(const char* name) { int i = ModAt(name); return i >= 0 && g_modAt[i].item >= 0 ? g_item[g_modAt[i].item] : g_dir; }
// path below plugins\lua -> full path; "mods\<mod>\..." of a workshop mod leads into its item
static void LuaPath(char* out, size_t n, const char* rel)
{
    const char* base = g_dir;
    if (!_strnicmp(rel, "mods\\", 5)) { char m[48]; size_t k = strcspn(rel + 5, "\\"); if (k && k < sizeof m) { memcpy(m, rel + 5, k); m[k] = 0; base = ModBase(m); } }
    snprintf(out, n, "%s\\%s", base, rel);
}
// folders below <base>\mods with a main.lua; names of letters, digits, _ and -; a leading _ switches a mod off
static int g_modReport;
static int ModsIn(const char* base, int item, char names[][MAX_PATH], int n, int max)
{
    char pat[MAX_PATH * 2]; snprintf(pat, sizeof pat, "%s\\mods\\*", base); int a = n;
    WIN32_FIND_DATAA fd; HANDLE h = FindFirstFileA(pat, &fd); if (h == INVALID_HANDLE_VALUE) return n;
    do {
        const char* f = fd.cFileName; if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || f[0] == '.' || f[0] == '_' || n >= max) continue;
        int ok = strlen(f) < 48; for (const char* c = f; *c; ++c) if (!((*c >= 'a' && *c <= 'z') || (*c >= 'A' && *c <= 'Z') || (*c >= '0' && *c <= '9') || *c == '_' || *c == '-')) ok = 0;
        if (!ok) { if (g_modReport) LOG("mods/%s: folder name may only contain letters, digits, _ and - (max. 47) - skipped", f); continue; }
        snprintf(pat, sizeof pat, "%s\\mods\\%s\\main.lua", base, f); if (!IsFile(pat)) continue;
        int twice = 0; for (int i = 0; i < a; ++i) if (!_stricmp(names[i], f)) twice = 1;
        if (twice) { if (g_modReport) LOG("mod %s: also in %s - not used", f, base); continue; }
        if (!LuaIni("mods", f, 1)) { if (g_modReport) LOG("mod %s: switched off in lua.ini", f); continue; }
        int at = ModAt(f); if (at < 0) { if (g_nModAt >= 128) continue; at = g_nModAt; strcpy(g_modAt[at].name, f); g_modAt[at].item = item; ++g_nModAt; } else g_modAt[at].item = item;
        strcpy(names[n++], f);
    } while (FindNextFileA(h, &fd));
    FindClose(h); return n;
}
static int ModList(char names[][MAX_PATH], int max)
{
    int n = ModsIn(g_dir, -1, names, 0, max); for (int i = 0; i < g_nItem; ++i) n = ModsIn(g_item[i], i, names, n, max);
    qsort(names, n, MAX_PATH, (int(*)(const void*, const void*))_stricmp); return n;
}
static void ModsInit(void)                                            // once at the start
{
    char e[MAX_PATH], p[MAX_PATH * 2]; if (!GetModuleFileNameA((HMODULE)H->exeModule, e, sizeof e)) return; CutLast(e);
    if (!LuaIni("lua", "workshop_mods", 1)) return;
    snprintf(p, sizeof p, "%s\\media_soviet\\workshop_wip", e); ItemsScan(p);
    CutLast(e); CutLast(e); snprintf(p, sizeof p, "%s\\workshop\\content\\784150", e); ItemsScan(p);      // ...\steamapps\common\<game>
    for (int i = 0; i < g_nItem; ++i) LOG("workshop item with mods: %s", g_item[i]);
}
