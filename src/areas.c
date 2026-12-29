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

// hide_city_stats("/my_hall"): a building of kind 39 shows picture, staff, power and so on, but not the tabs with statistics and diagrams of a town hall.
// The game draws the window of kind 39 with exe+0x7640C0. At 0x7650C9 the staff is done and the tabs begin, at 0x76567A they are over and the sections
// that all buildings have follow. For a hidden one the jump goes there, with the registers the skipped part would have restored. r15 = building.
static char g_noStats[8][64]; static int g_nNoStats, g_statsOk;
__attribute__((used)) static int StatsHidden(unsigned char* b)
{
    unsigned char* t = g_nNoStats && b ? *(unsigned char**)(b + B_TYPE) : 0;
    for (int i = 0; t && i < g_nNoStats; ++i) if (TypeFits(TName(t), g_noStats[i])) return 1;
    return 0;
}
static int l_hide_city_stats(lua_State* s)
{
    const char* p = luaL_checkstring(s, 1); int ok = g_statsOk && p[0] && strlen(p) < 64;
    if (ok) { int i = 0; while (i < g_nNoStats && strcmp(g_noStats[i], p)) ++i; if (i == g_nNoStats) { if (i == 8) ok = 0; else { strcpy(g_noStats[i], p); ++g_nNoStats; } } }
    lua_pushboolean(s, ok); return 1;
}
static void AreasInstall(void)
{
    static const unsigned char s0[16] = { 0x83,0xBE,0x60,0x02,0x00,0x00,0xFF, 0x75,0x07, 0x44,0x89,0xB6,0x60,0x02,0x00,0x00 },        // cmp [rsi+260h], -1; jne; mov [rsi+260h], r14d
        s1[25] = { 0x44,0x0F,0x28,0xBC,0x24,0xA0,0x0A,0x00,0x00, 0x44,0x0F,0x28,0x94,0x24,0xE0,0x0A,0x00,0x00, 0x4C,0x8B,0xB4,0x24,0x30,0x0B,0x00 },     // movaps xmm15, xmm10, mov r14 from the frame
        s2[14] = { 0x80,0x7C,0x24,0x68,0x00, 0x44,0x0F,0x28,0xA4,0x24,0xC0,0x0A,0x00,0x00 }, st[14] = { 0x4C,0x8B,0xDC, 0x55, 0x56, 0x57, 0x41,0x54, 0x41,0x57, 0x49,0x8D,0xAB,0x98 };
    DWORD old; unsigned char *m = (unsigned char*)H->allocNear(g_exe + 0x765000, 128), c[96]; int k = 0; void* fn = (void*)StatsHidden;
    if (m && VirtualProtect(m, 128, PAGE_EXECUTE_READWRITE, &old) && GvSig(0x7640C0, st, 14) && GvSig(0x7650C9, s0, 16) && GvSig(0x7653E7, s1, 25) && GvSig(0x76567A, s2, 14)) {
        #define AB(...) do { const unsigned char _b[] = { __VA_ARGS__ }; memcpy(c + k, _b, sizeof _b); k += sizeof _b; } while (0)
        #define AJ(rva) do { int _d = (int)(g_exe + (rva) - (m + k + 4)); memcpy(c + k, &_d, 4); k += 4; } while (0)
        AB(0x4C,0x89,0xF9, 0x48,0xB8); memcpy(c + k, &fn, 8); k += 8; AB(0xFF,0xD0, 0x85,0xC0, 0x75,0x12);                              // mov rcx, r15; call StatsHidden; test eax, eax; jne hidden
        AB(0x83,0xBE,0x60,0x02,0x00,0x00,0xFF, 0x0F,0x85); AJ(0x7650D9); AB(0xE9); AJ(0x7650D2);                                      // as in the game
        AB(0x44,0x0F,0x28,0xBC,0x24,0xA0,0x0A,0x00,0x00, 0x44,0x0F,0x28,0x94,0x24,0xE0,0x0A,0x00,0x00, 0x4C,0x8B,0xB4,0x24,0x30,0x0B,0x00,0x00, 0xE9); AJ(0x76567A);
        memcpy(m, c, k); long long d = m - (g_exe + 0x7650C9 + 5); int d4 = (int)d; unsigned char j[9] = { 0xE9, 0,0,0,0, 0x90,0x90,0x90,0x90 }; memcpy(j + 1, &d4, 4);
        g_statsOk = d == d4 && MedPoke(g_exe + 0x7650C9, j, 9);
    }
    LOG("town hall statistics: %s", g_statsOk ? "can be hidden" : "NOT available");
}
