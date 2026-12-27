// ---------------------------------------------------------------- 0.9.7: mods from the Steam workshop, buildings from the mod folder
// Mods are looked for in plugins\lua\mods and in every subscribed workshop item: <item>\plugins\lua\mods\<mod>\main.lua. A mod in plugins\lua\mods
// goes before one of the same name from the workshop. lua.ini: [mods] <mod> = 0 switches one off.
// Buildings: mods\<mod>\media_soviet\workshop_wip\<number>\ is copied to media_soviet\workshop_wip\<number>\ of the game before the game reads
// this folder. The copy has the file _lua_mod.txt with the name of the mod. Only folders with this file are ever changed; when the mod is gone the
// folder is moved to media_soviet\workshop_wip_off. Used by tests/buildings_test.c as well.
#define BLD_MARK "_lua_mod.txt"
static char g_item[64][MAX_PATH]; static int g_nItem;                 // <item>\plugins\lua of the workshop items that bring mods
static struct { char name[48]; int item; } g_modAt[128]; static int g_nModAt;       // mod -> item, -1 = plugins\lua
static int IsDir(const char* p) { DWORD a = GetFileAttributesA(p); return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY); }
static int IsFile(const char* p) { DWORD a = GetFileAttributesA(p); return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY); }
static int Digits(const char* p) { if (!*p) return 0; for (; *p; ++p) if (*p < '0' || *p > '9') return 0; return 1; }
static void CutLast(char* p) { char* s = strrchr(p, '\\'); if (s) *s = 0; else *p = 0; }
static void ItemsScan(const char* content)                            // ...\steamapps\workshop\content\784150
{
    char p[MAX_PATH * 2]; snprintf(p, sizeof p, "%s\\*", content); WIN32_FIND_DATAA fd; HANDLE h = FindFirstFileA(p, &fd); if (h == INVALID_HANDLE_VALUE) return;
    do { if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || !Digits(fd.cFileName) || g_nItem >= 64) continue;
        snprintf(p, sizeof p, "%s\\%s\\plugins\\lua\\mods", content, fd.cFileName); if (strlen(p) >= MAX_PATH || !IsDir(p)) continue;
        CutLast(p); strcpy(g_item[g_nItem++], p);
    } while (FindNextFileA(h, &fd));
    FindClose(h); qsort(g_item, g_nItem, MAX_PATH, (int(*)(const void*, const void*))_stricmp);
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

static int SameFile(const char* a, const char* b)                     // size and time of the last change (a copy keeps it; 2 s for FAT)
{
    WIN32_FILE_ATTRIBUTE_DATA x, y; if (!GetFileAttributesExA(a, GetFileExInfoStandard, &x) || !GetFileAttributesExA(b, GetFileExInfoStandard, &y)) return 0;
    long long s = (long long)(((unsigned long long)x.ftLastWriteTime.dwHighDateTime << 32 | x.ftLastWriteTime.dwLowDateTime) - ((unsigned long long)y.ftLastWriteTime.dwHighDateTime << 32 | y.ftLastWriteTime.dwLowDateTime));
    return x.nFileSizeLow == y.nFileSizeLow && x.nFileSizeHigh == y.nFileSizeHigh && s < 20000000 && s > -20000000;
}
static int SameText(const char* a, const char* b)                     // contents without line ends
{
    char *x = ReadAll(a), *y = ReadAll(b); int same = x && y; const char *p = x, *q = y;
    while (same) { while (*p == '\r') ++p; while (*q == '\r') ++q; if (*p != *q) same = 0; if (!*p || !*q) break; ++p; ++q; }
    free(x); free(y); return same;
}
static void CopyTree(const char* from, const char* to, int* copied, int* failed)
{
    if (!IsDir(to) && !CreateDirectoryA(to, 0)) { ++*failed; return; }
    char a[MAX_PATH * 2], b[MAX_PATH * 2]; snprintf(a, sizeof a, "%s\\*", from); WIN32_FIND_DATAA fd; HANDLE h = FindFirstFileA(a, &fd); if (h == INVALID_HANDLE_VALUE) return;
    do { if (!strcmp(fd.cFileName, ".") || !strcmp(fd.cFileName, "..")) continue;
        snprintf(a, sizeof a, "%s\\%s", from, fd.cFileName); snprintf(b, sizeof b, "%s\\%s", to, fd.cFileName);
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) CopyTree(a, b, copied, failed);
        else if (!SameFile(a, b)) { if (IsFile(b)) SetFileAttributesA(b, FILE_ATTRIBUTE_NORMAL); if (CopyFileA(a, b, FALSE)) ++*copied; else ++*failed; }
    } while (FindNextFileA(h, &fd));
    FindClose(h);
}
static int BldMark(const char* dir, char* mod)                        // name of the mod in _lua_mod.txt, 0 = not our copy
{
    char p[MAX_PATH * 2]; snprintf(p, sizeof p, "%s\\" BLD_MARK, dir); char* t = ReadAll(p); if (!t) return 0;
    int ok = sscanf(t, "mod = %47[A-Za-z0-9_-]", mod) == 1; free(t); return ok;
}
static int MoveOff(const char* wip, const char* id)                   // out of the way, never deleted
{
    char a[MAX_PATH * 2], b[MAX_PATH * 2]; SYSTEMTIME t; GetLocalTime(&t);
    snprintf(b, sizeof b, "%s_off", wip); CreateDirectoryA(b, 0); snprintf(a, sizeof a, "%s\\%s", wip, id);
    for (int i = 0; i < 20; ++i) { snprintf(b, sizeof b, "%s_off\\%s-%04d%02d%02d-%02d%02d%02d-%d", wip, id, t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond, i); if (!IsDir(b)) break; }
    if (MoveFileA(a, b)) { LOG("buildings %s: folder moved to %s", id, b); return 1; }
    LOG("buildings %s: could not move the folder (%lu)", id, GetLastError()); return 0;
}
static void BuildingsSync(const char* wip, const char* content)       // wip = <game>\media_soviet\workshop_wip
{
    static char m[64][MAX_PATH]; int k = ModList(m, 64); static char ids[128][24]; int n = 0;
    char p[MAX_PATH * 2], q[MAX_PATH * 2], from[MAX_PATH * 2], to[MAX_PATH * 2], who[48];
    for (int i = 0; i < k; ++i) {
        snprintf(from, sizeof from, "%s\\mods\\%s\\media_soviet\\workshop_wip", ModBase(m[i]), m[i]); snprintf(p, sizeof p, "%s\\*", from);
        WIN32_FIND_DATAA fd; HANDLE h = FindFirstFileA(p, &fd); if (h == INVALID_HANDLE_VALUE) continue;
        do { const char* id = fd.cFileName; if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || !Digits(id) || strlen(id) > 20 || n >= 128) continue;
            int twice = 0; for (int j = 0; j < n; ++j) twice |= !strcmp(ids[j], id); if (twice) { LOG("buildings %s: also in mod %s - not used", id, m[i]); continue; }
            snprintf(p, sizeof p, "%s\\%s\\workshopconfig.ini", from, id); if (!IsFile(p)) { LOG("buildings %s of mod %s: workshopconfig.ini is missing - not used", id, m[i]); continue; }
            strcpy(ids[n++], id);
            snprintf(q, sizeof q, "%s\\%s\\workshopconfig.ini", content, id); if (IsFile(q)) { LOG("buildings %s: the workshop item is subscribed, copy of mod %s not needed", id, m[i]); --n; continue; }
            snprintf(to, sizeof to, "%s\\%s", wip, id);
            if (IsDir(to) && !BldMark(to, who)) {      // not our copy: an older one put there by hand has the same workshopconfig.ini
                snprintf(q, sizeof q, "%s\\workshopconfig.ini", to);
                if (!SameText(p, q)) { LOG("buildings %s: %s is not from mod %s - left alone, the buildings of the mod are not used", id, to, m[i]); continue; }
                if (!MoveOff(wip, id)) continue;
            }
            int c = 0, f = 0; snprintf(p, sizeof p, "%s\\%s", from, id); if (!IsDir(wip)) CreateDirectoryA(wip, 0); CreateDirectoryA(to, 0);
            snprintf(q, sizeof q, "%s\\" BLD_MARK, to);
            HANDLE w = CreateFileA(q, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
            if (w != INVALID_HANDLE_VALUE) { char t[400]; DWORD d; int l = snprintf(t, sizeof t, "mod = %s\r\nThis folder is a copy made by LuaApiWaR.dll. The original is in the folder of the mod; changes here are lost.\r\nWithout the mod the folder is moved to workshop_wip_off.\r\n", m[i]); WriteFile(w, t, (DWORD)l, &d, NULL); CloseHandle(w); } else ++f;
            CopyTree(p, to, &c, &f);
            if (f) LOG("buildings %s of mod %s: %d files could not be written to %s", id, m[i], f, to);
            else if (c) LOG("buildings %s of mod %s: %d files copied to %s", id, m[i], c, to);
            else LOG("buildings %s of mod %s: up to date", id, m[i]);
        } while (FindNextFileA(h, &fd));
        FindClose(h);
    }
    static char gone[64][24]; int g = 0; snprintf(p, sizeof p, "%s\\*", wip); WIN32_FIND_DATAA fd; HANDLE h = FindFirstFileA(p, &fd); if (h == INVALID_HANDLE_VALUE) return;
    do { const char* id = fd.cFileName; if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || !Digits(id) || strlen(id) > 20 || g >= 64) continue;
        snprintf(to, sizeof to, "%s\\%s", wip, id); if (!BldMark(to, who)) continue;
        int here = 0; for (int j = 0; j < n; ++j) here |= !strcmp(ids[j], id); if (!here) { LOG("buildings %s: mod %s is gone or no longer brings them", id, who); strcpy(gone[g++], id); }
    } while (FindNextFileA(h, &fd));
    FindClose(h); for (int i = 0; i < g; ++i) MoveOff(wip, gone[i]);
}
// Up to 0.9 lua.dll wrote the building of Exhaust Filters into the game itself (mark von-lua-dll.txt). With the subscription it would be there twice.
static void OldFilterCopy(const char* wip, const char* content)
{
    char p[MAX_PATH * 2]; snprintf(p, sizeof p, "%s\\3856890137\\von-lua-dll.txt", wip); if (!IsFile(p)) return;
    snprintf(p, sizeof p, "%s\\3856890137\\filterwerkstatt\\building.ini", content);
    if (IsFile(p)) { LOG("Exhaust Filters is subscribed - the copy of its building made by an older lua.dll is moved away"); MoveOff(wip, "3856890137"); }
    else LOG("the filter workshop is still a copy made by an older lua.dll - please subscribe to Exhaust Filters (3856890137), it will not be updated any more");
}
static void ModsInit(void)                                            // once, before the game reads its workshop items
{
    char e[MAX_PATH], c[MAX_PATH * 2], w[MAX_PATH * 2]; if (!GetModuleFileNameA((HMODULE)H->exeModule, e, sizeof e)) return; CutLast(e);
    snprintf(w, sizeof w, "%s\\media_soviet\\workshop_wip", e);
    CutLast(e); CutLast(e); snprintf(c, sizeof c, "%s\\workshop\\content\\784150", e);      // ...\steamapps\common\<game>
    if (LuaIni("lua", "workshop_mods", 1)) { ItemsScan(c); for (int i = 0; i < g_nItem; ++i) LOG("workshop item with mods: %s", g_item[i]); }
    if (LuaIni("lua", "copy_buildings", 1)) { BuildingsSync(w, c); OldFilterCopy(w, c); }
}
