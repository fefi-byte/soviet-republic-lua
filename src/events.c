// events.c - the events the game has itself: epidemics, price jumps, earthquakes (included by part_b.c, 0.9.2)
// The game rolls them once a day (exe+0x4A9DA0: 1/1000, 1/200, 1/1200) and creates them in exe+0x4AB980; script commands of campaigns
// use exe+0x4ABD30. Active events are a list in the world, one entry of 0xAC bytes each, at most one per kind.
// How often they come is game_value("epidemics" | "price_events" | "earthquakes"), 0 = never.
#define W_EVENTS   0xD2E8          // vector: begin, end
#define W_EVON     0x5F4           // setting "global events": 0 off, 1 on, 2 with earthquakes
#define EV_SIZE    0xAC
enum { EV_KIND = 0x04, EV_DAY = 0x08, EV_YEAR = 0x0C, EV_DAYS = 0x10, EV_PEAK = 0x14, EV_MSG = 0x18, EV_STR = 0x1C, EV_RATE = 0x20, EV_X = 0x24, EV_Z = 0x28, EV_RES = 0x2C };
static const char* const kEvName[4] = { 0, "epidemic", "price", "earthquake" };
static void (*g_origEvRoll)(unsigned char* w, int kind, float strength);
static void (*g_origEvStart)(unsigned char* w, int kind, int days, int peak, float strength, int rate, float* pos);
static int SameWorld(void); static int g_evOk, g_evOwn;        // own = we are creating the event ourselves: no handlers
static int EvList(unsigned char* w, unsigned char** b)
{
    unsigned char** v = (unsigned char**)(w + W_EVENTS); if (!rd(v, 16) || !v[0] || v[1] <= v[0] || (v[1] - v[0]) % EV_SIZE || v[1] - v[0] > EV_SIZE * 64 || !rd(v[0], v[1] - v[0])) return 0;
    *b = v[0]; return (int)((v[1] - v[0]) / EV_SIZE);
}
static unsigned char* EvFind(int kind) { unsigned char* b; int n = EvList(World(), &b); for (int i = 0; i < n; ++i) if (*(int*)(b + i * EV_SIZE + EV_KIND) == kind) return b + i * EV_SIZE; return 0; }
static int EvKind(lua_State* s, int i)
{
    const char* n = luaL_checkstring(s, i); for (int k = 1; k < 4; ++k) if (!strcmp(n, kEvName[k])) return k;
    return luaL_error(s, "unknown event '%s' (epidemic, price, earthquake)", n);
}
static void EvRemove(unsigned char* e)
{
    unsigned char** v = (unsigned char**)(World() + W_EVENTS); int kind = *(int*)(e + EV_KIND);
    memmove(e, e + EV_SIZE, v[1] - (e + EV_SIZE)); v[1] -= EV_SIZE;
    if (kind != 1) return;
    int n; unsigned char* r = ResearchList(&n);                       // as the game does it at the end of an epidemic: the vaccine is only for this one
    for (int i = 0; r && i < n; ++i, r += RS_STRIDE) { int c = !strcmp((char*)r, "vaccination_citizen"); if (c || !strcmp((char*)r, "vaccine_development")) { *(float*)(r + 0x120) = 0; if (c) r[0x11C] = 0; } }
}
static void EvPush(lua_State* s, unsigned char* e)
{
    int kind = *(int*)(e + EV_KIND), el = Today() - (*(int*)(e + EV_YEAR) * 365 + *(int*)(e + EV_DAY));
    #define EF(name, v) do { lua_pushnumber(s, (double)(v)); lua_setfield(s, -2, name); } while (0)
    #define EI(name, v) do { lua_pushinteger(s, (v)); lua_setfield(s, -2, name); } while (0)
    lua_newtable(s); lua_pushstring(s, kEvName[kind]); lua_setfield(s, -2, "name"); EI("elapsed", el); EF("strength", *(float*)(e + EV_STR));
    if (kind != 3) { EI("days", *(int*)(e + EV_DAYS)); EI("peak", *(int*)(e + EV_PEAK)); EI("message_day", *(int*)(e + EV_MSG)); }
    if (kind == 1) EF("infection", *(float*)(e + EV_RATE));
    if (kind == 2) { lua_pushstring(s, (char*)(e + EV_RES)); lua_setfield(s, -2, "resource"); }
    if (kind == 3) { EF("radius", *(float*)(e + EV_RATE)); EF("x", *(float*)(e + EV_X)); EF("z", *(float*)(e + EV_Z)); }
}
// one number of the table at t; out of range = nearest allowed value
static double EvNum(lua_State* s, int t, const char* k, double before_, double lo, double hi)
{
    lua_getfield(s, t, k); double v = lua_isnumber(s, -1) ? lua_tonumber(s, -1) : before_; lua_pop(s, 1);
    if (!(v >= lo)) v = lo; return v > hi ? hi : v;
}
// fields of the table -> event. minMsg: first day on which the message can still come; message_day = -1: no message
static const char* EvTake(lua_State* s, int t, unsigned char* e, int minMsg)
{
    static const double lo[4] = { 0, 0, -0.95, 0.1 }, hi[4] = { 0, 1, 20, 10 }; int kind = *(int*)(e + EV_KIND);
    if (kind == 2) {
        lua_getfield(s, t, "resource"); const char* r = lua_tostring(s, -1);
        if (r) { unsigned char* q = Resource(r); if (!q || strlen(r) >= EV_SIZE - EV_RES) { lua_pop(s, 1); return "unknown resource"; }
            if (!(*(float*)(q + 0x78) > 0) && !(*(float*)(q + 0x7C) > 0)) { lua_pop(s, 1); return "this resource has no base price (only raw goods like oil or wood have one)"; } memset(e + EV_RES, 0, EV_SIZE - EV_RES); strcpy((char*)(e + EV_RES), r); }
        lua_pop(s, 1);
    }
    *(float*)(e + EV_STR) = (float)EvNum(s, t, "strength", *(float*)(e + EV_STR), lo[kind], hi[kind]);
    if (kind == 3) {
        *(float*)(e + EV_RATE) = (float)EvNum(s, t, "radius", *(float*)(e + EV_RATE), 10, 5000);
        *(float*)(e + EV_X) = (float)EvNum(s, t, "x", *(float*)(e + EV_X), -1e5, 1e5); *(float*)(e + EV_Z) = (float)EvNum(s, t, "z", *(float*)(e + EV_Z), -1e5, 1e5);
        return 0;
    }
    if (kind == 1) *(float*)(e + EV_RATE) = (float)EvNum(s, t, "infection", *(float*)(e + EV_RATE), 1, 100000);
    int days0 = *(int*)(e + EV_DAYS), days = (int)EvNum(s, t, "days", days0, 2, 360), msg = *(int*)(e + EV_MSG), pk = *(int*)(e + EV_PEAK);
    if (days != days0 && days0 > 0) { pk = (int)((double)pk * days / days0); msg = (int)((double)msg * days / days0); }      // other length: the course is stretched
    *(int*)(e + EV_DAYS) = days; *(int*)(e + EV_PEAK) = (int)EvNum(s, t, "peak", pk < 1 ? 1 : pk, 1, days - 1);              // the game divides by days - peak
    *(int*)(e + EV_MSG) = (int)EvNum(s, t, "message_day", msg, -1, days); if (*(int*)(e + EV_MSG) == 0) *(int*)(e + EV_MSG) = minMsg;
    return 0;
}
// the game has just added an event: on_game_event handlers may change or refuse it
static void EvNew(int kind)
{
    unsigned char* e = EvFind(kind); if (!e || !L || g_loadDir[0] || !SameWorld()) return;
    int was = g_onGame, rdb = RdBegin(), refused = 0; g_onGame = 1;
    lua_getfield(L, LUA_REGISTRYINDEX, "events"); lua_getfield(L, -1, "game_event"); int n = (int)lua_rawlen(L, -1);
    for (int i = 1; i <= n && !refused; ++i) {
        lua_rawgeti(L, -1, i); EvPush(L, e); lua_pushvalue(L, -1); lua_insert(L, -3);        // table stays below the function
        if (!Call(L, 1, 1, "on_game_event")) { lua_pop(L, 1); e = EvFind(kind); if (!e) break; continue; }
        e = EvFind(kind); refused = lua_isboolean(L, -1) && !lua_toboolean(L, -1); lua_pop(L, 1);
        if (!e) { lua_pop(L, 1); break; }                                                    // stopped by the handler itself
        if (!refused) { const char* er = EvTake(L, lua_gettop(L), e, 0); if (er) LOG("on_game_event: %s", er); }
        lua_pop(L, 1);
    }
    lua_pop(L, 2); if (refused && e) EvRemove(e);
    g_onGame = was; RdEnd(rdb);
}
static int EvCount(unsigned char* w) { unsigned char* b; return EvList(w, &b); }
static void EvRollDetour(unsigned char* w, int kind, float strength)
{
    unsigned ra = (unsigned)((unsigned char*)__builtin_return_address(0) - g_exe);
    if (kind >= 1 && kind <= 3 && ra >= 0x4A9DA0 && ra < 0x4A9E80 && g_gv[GV_EPID + (kind == 1 ? 0 : GV_PRICE - GV_EPID + kind - 2)].val <= 0) return;      // the daily roll, switched off
    EnterCriticalSection(&g_L); int n = EvCount(w); g_origEvRoll(w, kind, strength);
    if (kind >= 1 && kind <= 3 && !g_evOwn && EvCount(w) > n) EvNew(kind);
    LeaveCriticalSection(&g_L);
}
static void EvStartDetour(unsigned char* w, int kind, int days, int peak, float strength, int rate, float* pos)
{
    EnterCriticalSection(&g_L); int n = EvCount(w); g_origEvStart(w, kind, days, peak, strength, rate, pos);
    if (kind >= 1 && kind <= 3 && EvCount(w) > n) EvNew(kind);
    LeaveCriticalSection(&g_L);
}
static void EvInstall(void)
{
    static const unsigned char sR[17] = { 0x40,0x55, 0x56, 0x41,0x56, 0x48,0x8D,0x6C,0x24,0xF0, 0x48,0x81,0xEC,0x10,0x01,0x00,0x00 };
    static const unsigned char sS[15] = { 0x40,0x55, 0x57, 0x48,0x8D,0x6C,0x24,0xF8, 0x48,0x81,0xEC,0x08,0x01,0x00,0x00 };
    static const unsigned char s1[5] = { 0xB9,0xE8,0x03,0,0 }, s2[5] = { 0xB9,0xC8,0,0,0 }, s3[5] = { 0xB9,0xB0,0x04,0,0 };
    g_evOk = H->installInlineHook(g_exe + 0x4AB980, (void*)EvRollDetour, (void**)&g_origEvRoll, sR, sizeof sR, "lua game events") != 0;
    int c = g_evOk && H->installInlineHook(g_exe + 0x4ABD30, (void*)EvStartDetour, (void**)&g_origEvStart, sS, sizeof sS, "lua game events (campaign)") != 0;
    g_gv[GV_EPID].ok = g_evOk && GvSig(0x4A9E0D, s1, 5); g_gv[GV_PRICE].ok = g_evOk && GvSig(0x4A9E35, s2, 5); g_gv[GV_QUAKE].ok = g_evOk && GvSig(0x4A9E55, s3, 5);
    LOG("game events: %s", !g_evOk ? "NOT available" : c ? "available" : "available, those of campaign scripts not");
}
static int l_on_game_event(lua_State* s) { return AddEvent(s, "game_event"); }
// game_event_start(name [, fields]) -> event table, or nil and the reason. Fields that are not given are rolled as by the game
static int l_game_event_start(lua_State* s)
{
    int kind = EvKind(s, 1); if (!lua_isnoneornil(s, 2)) luaL_checktype(s, 2, LUA_TTABLE); NeedGame(s); unsigned char* w = World(); const char* er = 0;
    if (!g_evOk) er = "this version of the game is not supported"; else if (*(int*)(w + W_EVON) < (kind == 3 ? 2 : 1)) er = "switched off in the settings of this game"; else if (EvFind(kind)) er = "already running";
    if (!er) {
        g_evOwn = 1; g_origEvRoll(w, kind, -1); g_evOwn = 0; unsigned char* e = EvFind(kind);
        if (!e) er = "not started"; else {
            if (kind != 3 && *(int*)(e + EV_MSG) < 1) *(int*)(e + EV_MSG) = 1;                 // today's messages are already through
            if (lua_istable(s, 2)) er = EvTake(s, 2, e, 1);
            if (er) EvRemove(e); else { EvPush(s, e); return 1; }
        }
    }
    lua_pushnil(s); lua_pushstring(s, er); return 2;
}
static int l_game_event_stop(lua_State* s) { int kind = EvKind(s, 1); NeedGame(s); unsigned char* e = EvFind(kind); if (e) EvRemove(e); lua_pushboolean(s, e != 0); return 1; }
static int l_game_events(lua_State* s)
{
    unsigned char* b; int n = EvList(World(), &b); lua_newtable(s);
    for (int i = 0; i < n; ++i) { int k = *(int*)(b + i * EV_SIZE + EV_KIND); if (k < 1 || k > 3) continue; EvPush(s, b + i * EV_SIZE); lua_rawseti(s, -2, (int)lua_rawlen(s, -2) + 1); }
    return 1;
}
