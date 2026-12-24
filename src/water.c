// water.c - buildings with a water source of their own (included by part_b.c)
// water_source{ type = "/free_waterworks", per_day = 65, quality = 0.99, uses = { chemicals = 0.0026 } }: every finished building of this type gets water into its own water storage,
// spread evenly over the day. "uses" = tonnes per m3 of water, taken from the building; if one is missing there is no water.
// Meant for water substations ($TYPE_WATER_ENDSTATION): the game itself then passes the water on to all buildings
// in reach (exe+0x1A62E0) and shows the connected ones when placing it.
#define ST_KIND   0x90             // storage: 15 = water network, two entries: clean water, waste water
#define ST_CAP    0x8C
#define W_CLEAN   0xC428
#define W_DIRTY   0xC430
typedef struct { char type[64]; float perDay, quality; int n; char res[4][32]; float t[4]; } WaterSrc;
static WaterSrc g_ws[8]; static int g_nws; static struct { unsigned char* b; int k; } g_wb[256]; static int g_nwb; static double g_wNow; static DWORD g_wList;
static void WaterReset(void) { g_nws = g_nwb = 0; g_wNow = 0; g_wList = 0; }
static void WaterTick(unsigned char* w)
{
    if (!g_nws) return;
    double now = (*(int*)(w + W_YEAR) * 365.0 + *(int*)(w + W_DAY)) * 60.0 + *(float*)(w + 0x5C4), dt = now - g_wNow; g_wNow = now;      // 60 units per day
    if (!g_wList || GetTickCount() - g_wList > 1000) { g_wList = GetTickCount() | 1; g_nwb = 0;
        for (int i = 0; i < g_nsorted && g_nwb < 256; ++i) { unsigned char* t = TypeOf(g_sorted[i]); if (!t || *(int*)(t + T_KIND) == 2) continue; const char* n = TName(t); size_t ln = strlen(n);
            for (int k = 0; k < g_nws; ++k) { size_t l = strlen(g_ws[k].type); if (ln >= l && !strcmp(n + ln - l, g_ws[k].type)) { g_wb[g_nwb].b = g_sorted[i]; g_wb[g_nwb++].k = k; break; } } } }
    if (dt <= 0 || dt > 60) return;                                                   // paused, just loaded, date changed
    unsigned char* clean = *(unsigned char**)(w + W_CLEAN), *dirty = *(unsigned char**)(w + W_DIRTY);
    for (int i = 0; i < g_nwb; ++i) {
        unsigned char* b = g_wb[i].b; const WaterSrc* q = &g_ws[g_wb[i].k]; if (!IsBuilding(b) || UnderConstruction(b)) continue;
        unsigned char** sv = (unsigned char**)(b + B_STORAGES); if (!rd(sv, 16) || !sv[0] || sv[1] <= sv[0] || sv[1] - sv[0] > ST_STRIDE * 64 || !rd(sv[0], sv[1] - sv[0])) continue;
        for (unsigned char* st = sv[0]; st < sv[1]; st += ST_STRIDE) {
            unsigned char** v = (unsigned char**)st; if (*(int*)(st + ST_KIND) != 15 || v[1] - v[0] != 32 || !rd(v[0], 32) || *(unsigned char**)v[0] != clean || *(unsigned char**)(v[0] + 16) != dirty) continue;
            float *c = (float*)(v[0] + 8), *d = (float*)(v[0] + 24), room = *(float*)(st + ST_CAP) - *c - *d, add = (float)(q->perDay * dt / 60); if (add > room) add = room;
            unsigned char* rec[4]; for (int k = 0; k < q->n; ++k) { Amt a = { rec[k] = Resource(q->res[k]), 0, 0 }; if (a.rec) ForSlots(b, SumFn, &a); if (a.sum < add * q->t[k]) add = (float)(a.sum / q->t[k]); }
            if (!(add > 0)) break;
            for (int k = 0; k < q->n; ++k) { Amt a = { rec[k], add * q->t[k], 0 }; ForSlots(b, TakeFn, &a); ConsumedAdd(b, rec[k], add * q->t[k]); }
            *c += add * q->quality; *d += add * (1 - q->quality); break; }
    }
}
static int l_water_source(lua_State* s)
{
    luaL_checktype(s, 1, LUA_TTABLE); WaterSrc q; memset(&q, 0, sizeof q); lua_getfield(s, 1, "type"); const char* t = lua_tostring(s, -1);
    if (!t || !t[0] || strlen(t) >= sizeof q.type) return luaL_error(s, "water_source: type = end of a building type is missing"); strcpy(q.type, t); lua_pop(s, 1);
    q.perDay = NeedNum(s, 1, "per_day", 50, 0, 10000); q.quality = NeedNum(s, 1, "quality", 0.99f, 0, 1);
    lua_getfield(s, 1, "uses"); if (lua_istable(s, -1)) { int u = lua_gettop(s); lua_pushnil(s); while (lua_next(s, u)) { const char* r = lua_type(s, -2) == LUA_TSTRING ? lua_tostring(s, -2) : 0; double t = lua_tonumber(s, -1); lua_pop(s, 1);
        if (!r || strlen(r) > 31 || !(t >= 0) || t > 100) return luaL_error(s, "water_source: uses = { resource = tonnes per m3 }"); if (!Resource(r)) return luaL_error(s, "water_source: unknown resource '%s'", r); if (t == 0) continue;
        if (q.n == 4) return luaL_error(s, "water_source: at most 4 resources in uses"); strcpy(q.res[q.n], r); q.t[q.n++] = (float)t; } } lua_settop(s, 1);
    for (int k = 0; k < g_nws; ++k) if (!strcmp(g_ws[k].type, q.type)) { g_ws[k] = q; return 0; }
    if (g_nws == 8) return luaL_error(s, "water_source: at most 8 types"); g_ws[g_nws++] = q; g_wList = 0; return 0;
}
