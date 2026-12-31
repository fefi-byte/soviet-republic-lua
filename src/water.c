// water.c - waterworks: a treatment plant with a well of its own that supplies the buildings around it (included by part_b.c)
// water_supply{ type = "/free_waterworks", raw_quality = 0.9 }: buildings of this type ($TYPE_WATER_TREATMENT) stay what they are for the game: window,
// workers, power, chemicals, quality. In addition
//   - their first water storage (raw water) is always full,
//   - clean water from the last one goes to all buildings with water supply within 250 m, as from a water substation (exe+0x1A62E0),
//   - (cesspit, below) needs no waterworks
//   - the "show connections" button for water and the lines with the distance are there as for a substation (exe+0x465C30, 0x736B33).
#define ST_KIND   0x90             // storage: 15 = water network, two entries: clean water, waste water
#define ST_CAP    0x8C
#define W_CLEAN   0xC428
#define W_DIRTY   0xC430
#define T_WATER   0xA48            // number of the water storage in a building type, -1 = no water supply
#define T_SEWAGE  0xA4C            // number of the waste water storage in a building type, -1 = none
#define T_FILL    0xA42            // 1 = is filled up completely by a substation, otherwise to 10 %
#define B_SUPPLY  0x133D           // supplied by a substation; the tick clears it (exe+0x154E1B), 2 = supplied by us, stays
#define B_PRESS   0x10A8
#define WREACH    250.0f           // same as the substation (exe+0x9523A8), a square like there
typedef struct { char type[64]; float quality; } WaterDef;
static WaterDef g_wd[4]; static int g_nwd; static unsigned char* g_wType[4];                      // building type of each entry, read by the stub
static struct { unsigned char* b; int k, first, n; } g_wb[64]; static int g_nwb; static unsigned char* g_wc[16384]; static int g_nwc; static double g_wNow; static DWORD g_wList; static int g_wOk;
static float (*g_wMove)(float, void*, void*, float, char, float);
static char g_cpType[8][64]; static int g_ncp; static unsigned char* g_cpB[4096]; static int g_ncpB; static DWORD g_cpList;     // cesspit{}: types and their buildings
static void WaterClear(void) { for (int i = 0; i < g_nwc; ++i) if (IsBuilding(g_wc[i]) && g_wc[i][B_SUPPLY] == 2) g_wc[i][B_SUPPLY] = 0; g_nwb = g_nwc = 0; }
static void WaterReset(void) { g_ncp = g_ncpB = 0; g_cpList = 0; g_nwd = g_nwb = g_nwc = 0; g_wNow = 0; g_wList = 0; memset(g_wType, 0, sizeof g_wType); }
static int Consumer(unsigned char* t) { return t && rd(t + T_WATER, 4) && *(int*)(t + T_WATER) >= 0 && *(int*)(t + T_KIND) != 0x61; }
static int WaterDefOf(unsigned char* t) { for (int k = 0; k < g_nwd; ++k) if (t && g_wType[k] == t) return k; return -1; }
static void WaterLists(void)                                                                      // once a second: our buildings and whom they reach
{
    unsigned char *tb = *(unsigned char**)(g_exe + 0xA30AF0), *te = *(unsigned char**)(g_exe + 0xA30AF8);
    for (int k = 0; k < g_nwd; ++k) { g_wType[k] = 0; size_t l = strlen(g_wd[k].type); for (unsigned char* t = tb; t && t < te; t += 0xE98) { const char* n = TName(t); size_t ln = strlen(n); if (ln >= l && !strcmp(n + ln - l, g_wd[k].type)) { g_wType[k] = t; break; } } }
    WaterClear();
    for (int i = 0; i < g_nsorted && g_nwb < 64; ++i) { int k = WaterDefOf(TypeOf(g_sorted[i])); if (k >= 0 && !UnderConstruction(g_sorted[i])) { g_wb[g_nwb].b = g_sorted[i]; g_wb[g_nwb].first = g_wb[g_nwb].n = 0; g_wb[g_nwb++].k = k; } }
    for (int j = 0; j < g_nwb; ++j) { float x = 0, z = 0; Pos(g_wb[j].b, &x, &z); g_wb[j].first = g_nwc;
        for (int i = 0; i < g_nsorted && g_nwc < 16384; ++i) { unsigned char* b = g_sorted[i]; if (!Consumer(TypeOf(b)) || !rd(b + 0x604, 4) || *(float*)(b + 0x604) < 1) continue; float bx = 0, bz = 0; Pos(b, &bx, &bz); if (fabsf(bx - x) <= WREACH && fabsf(bz - z) <= WREACH) g_wc[g_nwc++] = b; }
        g_wb[j].n = g_nwc - g_wb[j].first; }
}
// cesspit{ type = "/barrack" }: waste water of these buildings seeps away, no sewer needed
static void CesspitTick(void)
{
    if (!g_ncp) return;
    if (!g_cpList || GetTickCount() - g_cpList > 1000) { g_cpList = GetTickCount() | 1; g_ncpB = 0;
        for (int i = 0; i < g_nsorted && g_ncpB < 4096; ++i) { unsigned char* t = TypeOf(g_sorted[i]); if (!t || !rd(t + T_SEWAGE, 4) || *(int*)(t + T_SEWAGE) < 0) continue; const char* n = TName(t); size_t ln = strlen(n);
            for (int k = 0; k < g_ncp; ++k) { size_t l = strlen(g_cpType[k]); if (ln >= l && !strcmp(n + ln - l, g_cpType[k])) { g_cpB[g_ncpB++] = g_sorted[i]; break; } } } }
    for (int i = 0; i < g_ncpB; ++i) { unsigned char* b = g_cpB[i]; if (!IsBuilding(b)) continue; int k = *(int*)(TypeOf(b) + T_SEWAGE);
        unsigned char** sv = (unsigned char**)(b + B_STORAGES); if (!rd(sv, 16) || !sv[0] || sv[1] <= sv[0] || (k + 1) * (long long)ST_STRIDE > sv[1] - sv[0] || !rd(sv[0] + k * ST_STRIDE, ST_STRIDE)) continue;
        unsigned char* st = sv[0] + k * ST_STRIDE; unsigned char** v = (unsigned char**)st; if ((unsigned)(*(int*)(st + ST_KIND) - 15) > 1 || v[1] - v[0] != 32 || !rd(v[0], 32)) continue;           // 15 water, 16 waste water
        *(float*)(v[0] + 8) = 0; *(float*)(v[0] + 24) = 0; }
}
static int l_cesspit(lua_State* s)
{
    luaL_checktype(s, 1, LUA_TTABLE); lua_getfield(s, 1, "type"); const char* t = lua_tostring(s, -1); if (!t || !t[0] || strlen(t) >= sizeof g_cpType[0]) return luaL_error(s, "cesspit: type = end of a building type is missing");
    int k = 0; while (k < g_ncp && strcmp(g_cpType[k], t)) ++k; if (k == 8) return luaL_error(s, "cesspit: at most 8 types"); if (k == g_ncp) strcpy(g_cpType[g_ncp++], t); g_cpList = 0; lua_pushboolean(s, 1); return 1;
}
static void WaterTick(unsigned char* w)
{
    CesspitTick();
    if (!g_nwd || !g_wOk) return;
    double now = (*(int*)(w + W_YEAR) * 365.0 + *(int*)(w + W_DAY)) * 60.0 + *(float*)(w + 0x5C4), dt = (now - g_wNow) * g_dayLen; g_wNow = now;      // 60 units per day, more with a longer calendar
    if (!g_wList || GetTickCount() - g_wList > 1000) { g_wList = GetTickCount() | 1; WaterLists(); }
    if (dt <= 0 || dt > 60) return;                                                   // paused, just loaded, date changed
    unsigned char* clean = *(unsigned char**)(w + W_CLEAN), *dirty = *(unsigned char**)(w + W_DIRTY); static unsigned turn; ++turn;
    for (int j = 0; j < g_nwb; ++j) {
        unsigned char* b = g_wb[j].b; if (!IsBuilding(b)) continue;
        unsigned char** sv = (unsigned char**)(b + B_STORAGES); if (!rd(sv, 16) || !sv[0] || sv[1] <= sv[0] || sv[1] - sv[0] > ST_STRIDE * 64 || !rd(sv[0], sv[1] - sv[0])) continue;
        for (unsigned char* st = sv[0]; st < sv[1]; st += ST_STRIDE) {                // raw water
            unsigned char** v = (unsigned char**)st; if (*(int*)(st + ST_KIND) != 15 || v[1] - v[0] != 32 || !rd(v[0], 32) || *(unsigned char**)v[0] != clean || *(unsigned char**)(v[0] + 16) != dirty) continue;
            float *c = (float*)(v[0] + 8), *d = (float*)(v[0] + 24), cap = *(float*)(st + ST_CAP), q = g_wd[g_wb[j].k].quality; *c = cap * q; *d = cap * (1 - q); break; }
        float moved = 0;
        for (int i = 0; i < g_wb[j].n; ++i) {                                         // everyone in turn first, so that the water is shared when it is short
            unsigned char* q = g_wc[g_wb[j].first + (i + turn) % g_wb[j].n], *t; if (!IsBuilding(q) || !(t = TypeOf(q))) continue;
            q[B_SUPPLY] = 2; if (*(float*)(q + B_PRESS) < 1) *(float*)(q + B_PRESS) = 1;
            float a = (float)dt * 0.4f; moved += g_wMove(a, b + B_STORAGES, q + B_STORAGES, a, 0, t[T_FILL] ? 1.0f : 0.1f); }
        *(float*)(b + 0x1308) += moved; *(float*)(b + 0x130C) += moved * 60;       // flow shown in the window ("Processing water"), counted as for a substation
    }
}
// ---- "show connections": +0x18 building, +0x20 building type, +0x30 position, +0x88 list of { building, position, distance, finished, vector }
typedef struct { unsigned char* b; float pos[3], dist; char done; void* v[3]; } WaterLink;
static void (*g_origLinks)(unsigned char*); static void (*g_addLink)(void*, WaterLink*);
static void LinksDetour(unsigned char* o)
{
    unsigned char* b = *(unsigned char**)(o + 0x18), *t = b ? *(unsigned char**)(b + B_TYPE) : *(unsigned char**)(o + 0x20);
    EnterCriticalSection(&g_L); int k = WaterDefOf(t), c = k < 0 && g_nwb && Consumer(t);
    if (k >= 0) {                                             // ours: the game looks at a copy of the type that says "water substation"
        static unsigned char copy[0xE98]; unsigned char* t0 = *(unsigned char**)(o + 0x20); memcpy(copy, t, sizeof copy); *(int*)(copy + T_KIND) = 0x5B;
        *(unsigned char**)(o + 0x18) = 0; *(unsigned char**)(o + 0x20) = copy; g_origLinks(o); *(unsigned char**)(o + 0x18) = b; *(unsigned char**)(o + 0x20) = t0;
    } else g_origLinks(o);
    if (c) for (int j = 0; j < g_nwb; ++j) {                  // a consumer: our waterworks as well
        WaterLink l; memset(&l, 0, sizeof l); float *p = (float*)(o + 0x30), x = 0, z = 0; if (!IsBuilding(g_wb[j].b)) continue; Pos(g_wb[j].b, &x, &z);
        if (fabsf(x - p[0]) > WREACH || fabsf(z - p[2]) > WREACH) continue;
        l.b = g_wb[j].b; float tmp[4], *q = g_getPos(l.b + B_NODE, tmp); if (!q) continue; memcpy(l.pos, q, 12); l.dist = sqrtf((x - p[0]) * (x - p[0]) + (z - p[2]) * (z - p[2])); l.done = 1; g_addLink(o + 0x88, &l); }
    LeaveCriticalSection(&g_L);
}
static int Jump5(unsigned char* site, int n, unsigned char* to)
{
    DWORD old; if (!VirtualProtect(site, n, PAGE_EXECUTE_READWRITE, &old)) return 0; int rel = (int)(to - (site + 5)); site[0] = 0xE9; memcpy(site + 1, &rel, 4); for (int i = 5; i < n; ++i) site[i] = 0x90;
    VirtualProtect(site, n, old, &old); FlushInstructionCache(GetCurrentProcess(), site, n); return 1;
}
static void WaterInstall(void)
{
    static const unsigned char sL[19] = { 0x48,0x8B,0xC4,0x55,0x41,0x56,0x41,0x57,0x48,0x8D,0x68,0xA1,0x48,0x81,0xEC,0xC0,0x00,0x00,0x00 };
    static const unsigned char sI[19] = { 0x49,0x8B,0x84,0x24,0x18,0x03,0x00,0x00,0x66,0x0F,0x6E,0x80,0x48,0x0A,0x00,0x00,0x0F,0x5B,0xC0 };
    static const unsigned char sR[12] = { 0xC6,0x82,0x3D,0x13,0x00,0x00,0x00,0x48,0x8B,0x44,0x24,0x40 };
    unsigned char *icon = g_exe + 0x736B33, *reset = g_exe + 0x154E1B, *c; int k = 0;
    if (!g_getPos || !rd(icon, 19) || memcmp(icon, sI, 19) || !rd(reset, 12) || memcmp(reset, sR, 12)) { LOG("water supply: the game looks different - water_supply off"); return; }
    c = (unsigned char*)H->allocNear(g_exe + 0x450000, 256); if (!c) return;
    g_wMove = (void*)(g_exe + 0x1A2EC0); g_addLink = (void*)(g_exe + 0x46E820); unsigned long long a;
    #define WB(...) do { const unsigned char _b[] = { __VA_ARGS__ }; memcpy(c + k, _b, sizeof _b); k += sizeof _b; } while (0)
    #define WJ(to) do { WB(0xE9); int _r = (int)((to) - (c + k + 4)); memcpy(c + k, &_r, 4); k += 4; } while (0)
    WB(0x49,0x8B,0x84,0x24,0x18,0x03,0x00,0x00, 0x51, 0x48,0xB9); a = (unsigned long long)g_wType; memcpy(c + k, &a, 8); k += 8;      // mov rax, [r12+318]; push rcx; mov rcx, g_wType
    for (int i = 0; i < 4; ++i) WB(0x48,0x3B,0x41,(unsigned char)(8 * i), 0x74, (unsigned char)(6 * (3 - i) + 6));                     // cmp rax, [rcx+8i]; je ours
    WB(0x59); WJ(icon + 8); WB(0x59); WJ(g_exe + 0x736B62);                                                                            // pop rcx; on as before / ours: button shown
    unsigned char* r2 = c + k; WB(0x80,0xBA,0x3D,0x13,0x00,0x00,0x02, 0x74,0x07, 0xC6,0x82,0x3D,0x13,0x00,0x00,0x00); WJ(reset + 7);    // cmp byte [rdx+133D], 2; je; mov byte, 0
    if (!H->installInlineHook(g_exe + 0x465C30, (void*)LinksDetour, (void**)&g_origLinks, sL, sizeof sL, "lua water links")) { LOG("water supply: list of connections not hooked - water_supply off"); return; }
    g_wOk = Jump5(icon, 8, c) && Jump5(reset, 7, r2);
}
static int l_water_supply(lua_State* s)
{
    luaL_checktype(s, 1, LUA_TTABLE); WaterDef q; memset(&q, 0, sizeof q); lua_getfield(s, 1, "type"); const char* t = lua_tostring(s, -1);
    if (!t || !t[0] || strlen(t) >= sizeof q.type) return luaL_error(s, "water_supply: type = end of a building type is missing"); strcpy(q.type, t); lua_pop(s, 1);
    q.quality = NeedNum(s, 1, "raw_quality", 0.9f, 0, 1); if (!g_wOk) { lua_pushboolean(s, 0); return 1; } lua_pushboolean(s, 1); g_wList = 0;
    for (int k = 0; k < g_nwd; ++k) if (!strcmp(g_wd[k].type, q.type)) { g_wd[k] = q; return 1; }
    if (g_nwd == 4) return luaL_error(s, "water_supply: at most 4 types"); g_wd[g_nwd++] = q; return 1;
}
// water_supply_info() -> list of { building, supplied = number, raw, clean, dirty (m3 in the storages) }
static int l_water_supply_info(lua_State* s)
{
    lua_newtable(s);
    for (int j = 0; j < g_nwb; ++j) { if (!IsBuilding(g_wb[j].b)) continue; lua_newtable(s); PushB(s, g_wb[j].b); lua_setfield(s, -2, "building"); lua_pushinteger(s, g_wb[j].n); lua_setfield(s, -2, "supplied");
        unsigned char** sv = (unsigned char**)(g_wb[j].b + B_STORAGES); double raw = -1, c = 0, d = 0;
        for (unsigned char* st = sv[0]; st < sv[1]; st += ST_STRIDE) { unsigned char** v = (unsigned char**)st; if (*(int*)(st + ST_KIND) != 15 || v[1] - v[0] != 32) continue; if (raw < 0) raw = *(float*)(v[0] + 8) + *(float*)(v[0] + 24); c = *(float*)(v[0] + 8); d = *(float*)(v[0] + 24); }
        lua_pushnumber(s, raw); lua_setfield(s, -2, "raw"); lua_pushnumber(s, c); lua_setfield(s, -2, "clean"); lua_pushnumber(s, d); lua_setfield(s, -2, "dirty"); lua_rawseti(s, -2, (int)lua_rawlen(s, -2) + 1); }
    return 1;
}
