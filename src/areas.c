// areas.c - cities/areas of the game and the statistics in the window of a town hall (included by part_b.c, 0.16.0)
// World +0x103E8: vector of the areas (the names on the map, "Create city/area"). Area: +0x04 position, +0x10 name (UTF-16). Each building points to
// its area at +0x108. Names can be changed by the player and may occur twice, so the key is the position "x,z".
#define W_AREAS 0x103E8
#define B_AREA  0x108
static int AreaList(unsigned char*** out)
{
    unsigned char* v = World() + W_AREAS; if (!rd(v, 16)) return 0;
    unsigned char **a = *(unsigned char***)v, **e = *(unsigned char***)(v + 8); if (!a || e < a || e - a > 4096 || (e > a && !rd(a, (size_t)(e - a) * 8))) return 0;
    *out = a; return (int)(e - a);
}
static unsigned char* AreaOf(unsigned char* b)
{
    unsigned char* p = b && rd(b + B_AREA, 8) ? *(unsigned char**)(b + B_AREA) : 0, **a = 0; if (!p) return 0;
    for (int n = AreaList(&a), i = 0; i < n; ++i) if (a[i] == p) return rd(p, 0x120) ? p : 0;
    return 0;
}
static void AreaKey(unsigned char* p, char* out, int n) { snprintf(out, n, "%.0f,%.0f", *(float*)(p + 4), *(float*)(p + 12)); }
static void AreaName(unsigned char* p, char* out, int n) { wchar_t w[128]; memcpy(w, p + 0x10, sizeof w); w[127] = 0; out[0] = 0; WideCharToMultiByte(CP_UTF8, 0, w, -1, out, n, 0, 0); out[n - 1] = 0; }
static int InArea(unsigned char* b, const char* want)                   // key or name
{
    unsigned char* p = AreaOf(b); if (!p) return 0;
    char k[384]; AreaKey(p, k, sizeof k); if (!strcmp(k, want)) return 1;
    AreaName(p, k, sizeof k); return !strcmp(k, want);
}
// areas() -> list of { key, name, x, z, buildings }
static int l_areas_(lua_State* s)
{
    unsigned char **a = 0, **b; int n = AreaList(&a), m = Buildings(&b); lua_newtable(s);
    for (int i = 0, c = 0; i < n; ++i) {
        if (!a[i] || !rd(a[i], 0x120)) continue; char k[384]; int z = 0; for (int j = 0; j < m; ++j) if (rd(b[j] + B_AREA, 8) && *(unsigned char**)(b[j] + B_AREA) == a[i] && TypeOf(b[j])) ++z;
        lua_newtable(s); AreaKey(a[i], k, sizeof k); lua_pushstring(s, k); lua_setfield(s, -2, "key"); AreaName(a[i], k, sizeof k); lua_pushstring(s, k); lua_setfield(s, -2, "name");
        lua_pushnumber(s, *(float*)(a[i] + 4)); lua_setfield(s, -2, "x"); lua_pushnumber(s, *(float*)(a[i] + 12)); lua_setfield(s, -2, "z"); lua_pushinteger(s, z); lua_setfield(s, -2, "buildings");
        lua_rawseti(s, -2, ++c); }
    return 1;
}
static int l_areas(lua_State* s) { int g = RdBegin(), r = l_areas_(s); RdEnd(g); return r; }

// hide_city_stats("/my_hall"): a building of kind 39 shows staff, power and so on, but not the statistics and diagrams of a town hall.
// The game draws them with exe+0x7640C0(game, window, 0), called at exe+0x720D78 only for kind 39; window +0x240 = building.
static char g_noStats[8][64]; static int g_nNoStats, g_statsOk;
static void (*g_cityStats)(void*, unsigned char*, char);
static void CityStats(void* a, unsigned char* win, char f)
{
    unsigned char* b = g_nNoStats ? *(unsigned char**)(win + 0x240) : 0, *t = b ? *(unsigned char**)(b + B_TYPE) : 0;
    for (int i = 0; t && i < g_nNoStats; ++i) if (TypeFits(TName(t), g_noStats[i])) return;
    g_cityStats(a, win, f);
}
static int l_hide_city_stats(lua_State* s)
{
    const char* p = luaL_checkstring(s, 1); int ok = g_statsOk && p[0] && strlen(p) < 64;
    if (ok) { int i = 0; while (i < g_nNoStats && strcmp(g_noStats[i], p)) ++i; if (i == g_nNoStats) { if (i == 8) ok = 0; else { strcpy(g_noStats[i], p); ++g_nNoStats; } } }
    lua_pushboolean(s, ok); return 1;
}
static void AreasInstall(void)
{
    static const unsigned char st[14] = { 0x4C,0x8B,0xDC, 0x55, 0x56, 0x57, 0x41,0x54, 0x41,0x57, 0x49,0x8D,0xAB,0x98 }; DWORD old;
    unsigned char* m = (unsigned char*)H->allocNear(g_exe + 0x720000, 32); g_cityStats = (void*)(g_exe + 0x7640C0);
    g_statsOk = m && VirtualProtect(m, 32, PAGE_EXECUTE_READWRITE, &old) && GvSig(0x7640C0, st, 14) && CalCall(0x720D78, 0x7640C0, m, (void*)CityStats);
    LOG("town hall statistics: %s", g_statsOk ? "can be hidden" : "NOT available");
}
