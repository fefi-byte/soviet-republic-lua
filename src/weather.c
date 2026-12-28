// weather.c - rain, snow and temperature (included by part_b.c, 0.13.0)
// The game decides both in two functions that run in every frame, with the clock of the day at world+0x5C4 (0..60, one second at normal speed each):
//   exe+0x3527F0 sky: a cycle of 13 days (day % 13: 6 sunset, 7-8 night, 9 sunrise). Rain is the sky "overcast1" (world+0xEA0 = 3). It is rolled at the
//                beginning of a day, only in the days 0-5 of the cycle and not in winter: 1 in 8 (tropics in the rainy season 1 in 2), and ends at clock 40.
//   exe+0x5F7970 seasons, snow, temperature, particles: snow = world+0xE50 is 1 while world+0xE54 runs down; rolled again after 30-50 in winter: 1 in 8
//                (Siberia 1 in 3). While it snows, all roads get 30 of 255 snow ten times a day (exe+0x44F240). Drops of rain fall at clock 10-40 only.
//                Temperature = world+0xE58, moves by 1 degree per second towards +0xE5C, which is rolled again when +0xE60 has run down.
// game_value: "rain", "snow" = how often (1 = as in the game), "temperature" = degrees added. weather_start keeps rain or snow going until a given moment;
// none of it is in the save of the game, so mods.lua keeps the moment in data.__weather.
enum { WX_CLOCK = 0x5C4, WX_FORCE = 0x5C8, WX_SEASONS = 0x5E8, WX_DAYNIGHT = 0x5EC, WX_ROADNEW = 0x60C, WX_SEASON = 0xE4C, WX_SNOW = 0xE50, WX_SNOWT = 0xE54, WX_TEMP = 0xE58, WX_TEMPTO = 0xE5C, WX_TEMPT = 0xE60,
    WX_SKY = 0xEA0, WX_NIGHT = 0xEA4, WX_FIXED = 0x10C0 };
static void (*g_origSky)(unsigned char* w, char init); static void (*g_origSeason)(unsigned char* w, char init);
static float* g_wxClock;                    // near the exe: the clock the drops of rain look at
static struct { double rain, snow; int rainOn, snowOn, rainStop, snowStop, seen; float temp; int ok, drops; } g_wx = { .seen = -1 };      // rain, snow: until when
static float WF(unsigned char* w, int o) { return *(float*)(w + o); }
static int WI(unsigned char* w, int o) { return *(int*)(w + o); }
static double WxNow(unsigned char* w) { return (double)WI(w, W_YEAR) * 365 + WI(w, W_DAY) + WF(w, WX_CLOCK) / 60.0; }
#ifdef WX_TEST                              // tests/weather_test.c
static void TestSky(unsigned char* w, int to); static int WxClimate(void) { return g_climate; }
#else
static int WxClimate(void) { unsigned char* p = *(unsigned char**)(g_exe + 0x9DDC88); if (!rd(p + 0xF78, 8)) return 0; p = *(unsigned char**)(p + 0xF78); return rd(p + 0x8EC, 4) ? *(int*)(p + 0x8EC) : 0; }
#endif
static int WxWinter(unsigned char* w) { return WI(w, WX_SEASONS) && WI(w, WX_SEASON) == 3; }
static int WxSnowLand(void) { int c = WxClimate(); return c != 1 && c != 2 && c != 4; }                 // desert, tropics and dry land never get snow
static void WxSky(unsigned char* w, int to)
{
    #ifdef WX_TEST
    TestSky(w, to);
    #else
    ((void (*)(unsigned char*, int, int, float))(g_exe + 0x352C50))(w, to, -1, 0.001f);                 // fades within 15 seconds
    #endif
    *(int*)(w + 0x5C0) = 0; *(int*)(w + WX_SKY) = to;
}
static void SkyDetour(unsigned char* w, char init)
{
    if (init) { g_wx.rain = g_wx.snow = 0; g_wx.rainOn = g_wx.snowOn = g_wx.rainStop = g_wx.snowStop = 0; }
    float clock = WF(w, WX_CLOCK); if (g_wxClock) *g_wxClock = clock;
    if (init || w[WX_FIXED]) { g_origSky(w, init); return; }
    int phase = WI(w, W_DAY) % 13, daytime = phase < 6 || phase > 10 || !WI(w, WX_DAYNIGHT);
    if (g_wx.rainStop) { g_wx.rainStop = 0; g_wx.rain = 0; if (WI(w, WX_SKY) == 3 && !g_wx.rainOn) { WxSky(w, 0); return; } }
    if (g_wx.rain > WxNow(w) && !WxWinter(w) && daytime) {
        if (WI(w, WX_SKY) != 3) WxSky(w, 3);
        *(float*)(w + WX_NIGHT) = 0; g_wx.rainOn = 1; if (g_wxClock) *g_wxClock = 20; return;
    }
    if (g_wx.rainOn) { g_wx.rainOn = 0; if (daytime && WI(w, WX_SKY) == 3) { WxSky(w, 0); return; } }   // in the evening the game changes the sky itself
    float often = g_gv[GV_RAIN].val;
    if (often != 1 && clock == 0 && WI(w, WX_SKY) == 0 && phase < 6 && WI(w, WX_DAYNIGHT) && !w[WX_FORCE]) {             // the moment in which the game rolls
        int day = WI(w, W_DAY), wet = WxClimate() == 2 && WI(w, WX_SEASONS) && (day <= 50 || day > 326);
        if (GvRnd() >= (wet ? 0.5f : 0.125f) * often) return;
        w[WX_FORCE] = 1; g_origSky(w, init); w[WX_FORCE] = 0; return;
    }
    g_origSky(w, init);
}
static void SeasonDetour(unsigned char* w, char init)
{
    float snowT = WF(w, WX_SNOWT), tempT = WF(w, WX_TEMPT); g_origSeason(w, init);
    if (init) { g_wx.temp = 0; return; }
    if (!WI(w, WX_SEASONS)) return;
    float add = g_gv[GV_TEMP].val; if (WF(w, WX_TEMPT) > tempT) *(float*)(w + WX_TEMPTO) += add; else if (add != g_wx.temp) *(float*)(w + WX_TEMPTO) += add - g_wx.temp; g_wx.temp = add;
    if (!WxWinter(w) || !WxSnowLand()) { g_wx.snow = 0; g_wx.snowOn = g_wx.snowStop = 0; return; }
    int *snow = (int*)(w + WX_SNOW); float* left = (float*)(w + WX_SNOWT), often = g_gv[GV_SNOW].val; double until = g_wx.snow - WxNow(w);
    if (g_wx.snowStop) { g_wx.snowStop = 0; g_wx.snow = 0; g_wx.snowOn = 1; until = 0; }
    if (until > 0) { *snow = 1; *left = (float)(until * 60) + 1; g_wx.snowOn = 1; }
    else if (g_wx.snowOn) { g_wx.snowOn = 0; *snow = 0; *left = 30 + 20 * GvRnd(); }
    else if (often != 1 && *left > snowT) *snow = GvRnd() < (WxClimate() == 3 ? 1 / 3.f : 0.125f) * often;                // the game has just rolled
    else if (often == 0) *snow = 0;                                                                                        // it always snows on the first day of the winter
}
static void WxReset(void) { g_wx.rain = g_wx.snow = 0; g_wx.rainStop = g_wx.snowStop = 0; g_wx.seen = -1; }
static void WxInstall(void)
{
    static const unsigned char sSky[15] = { 0x40,0x53, 0x41,0x55, 0x48,0x83,0xEC,0x58, 0x83,0xB9,0xEC,0x05,0x00,0x00,0x00 }, sSea[16] = { 0x48,0x8B,0xC4, 0x48,0x89,0x58,0x18, 0x48,0x89,0x78,0x20, 0x55, 0x48,0x8D,0x68,0xA1 };
    static const unsigned char sFade[10] = { 0x40,0x55, 0x48,0x8D,0xAC,0x24,0xC0,0xFE,0xFF,0xFF }, sRoad[6] = { 0x48,0x89,0x5C,0x24,0x10,0x57 }, sDrop[8] = { 0xF3,0x0F,0x10,0x8B,0xC4,0x05,0x00,0x00 };
    if (!GvSig(0x352C50, sFade, 10) || !GvSig(0x44F240, sRoad, 6)) { LOG("weather: NOT available"); return; }
    int a = H->installInlineHook(g_exe + 0x3527F0, (void*)SkyDetour, (void**)&g_origSky, sSky, sizeof sSky, "lua weather (sky)") != 0;
    int b = a && H->installInlineHook(g_exe + 0x5F7970, (void*)SeasonDetour, (void**)&g_origSeason, sSea, sizeof sSea, "lua weather (seasons)") != 0;
    g_wx.ok = a && b; g_gv[GV_RAIN].ok = a; g_gv[GV_SNOW].ok = g_gv[GV_TEMP].ok = b;
    unsigned char* m = g_wx.ok ? (unsigned char*)H->allocNear(g_exe + 0x5F7000, 64) : 0; DWORD old;
    if (m && VirtualProtect(m, 64, PAGE_READWRITE, &old) && GvSig(0x5F7CC7, sDrop, 8)) {
        g_wxClock = (float*)m; *g_wxClock = 0; unsigned char c[8] = { 0xF3,0x0F,0x10,0x0D }; long long d = m - (g_exe + 0x5F7CC7 + 8); int d4 = (int)d; memcpy(c + 4, &d4, 4);     // movss xmm1, [near clock]
        if (d == d4) g_wx.drops = MedPoke(g_exe + 0x5F7CC7, c, 8);
        if (!g_wx.drops) g_wxClock = 0;
    }
    LOG("weather: %s", !g_wx.ok ? "NOT available" : g_wx.drops ? "available" : "available, but drops of rain fall at midday only");
}

// ---------------------------------------------------------------- Lua
static int WxKind(lua_State* s, int i) { const char* k = luaL_checkstring(s, i); if (!strcmp(k, "rain")) return 0; if (!strcmp(k, "snow")) return 1; return luaL_error(s, "unknown weather '%s' (rain, snow)", k); }
static const char* WxWhyNot(unsigned char* w, int kind)
{
    if (!g_wx.ok) return "this version of the game is not supported";
    if (kind == 0) return WxWinter(w) ? "no rain in winter" : 0;
    if (!WI(w, WX_SEASONS)) return "seasons are switched off in the settings of this game";
    return !WxSnowLand() ? "no snow in this climate" : !WxWinter(w) ? "snow only in winter" : 0;
}
// __weather_start(kind, days) -> moment of the end, or nil and the reason. __weather_until(kind, moment): go on after loading
static int l_weather_start(lua_State* s)
{
    int k = WxKind(s, 1); double d = luaL_optnumber(s, 2, 1); unsigned char* w = World(); const char* er = WxWhyNot(w, k);
    if (er) { lua_pushnil(s); lua_pushstring(s, er); return 2; }
    if (!(d >= 0.05)) d = 0.05; if (d > 365) d = 365; d += WxNow(w); if (k) { g_wx.snow = d; g_wx.snowStop = 0; } else { g_wx.rain = d; g_wx.rainStop = 0; } lua_pushnumber(s, d); return 1;
}
static int l_weather_until(lua_State* s)
{
    int k = WxKind(s, 1); double d = luaL_checknumber(s, 2); unsigned char* w = World(); int on = g_wx.ok && d > WxNow(w) && d < WxNow(w) + 366;
    if (on) { if (k) g_wx.snow = d; else g_wx.rain = d; } lua_pushboolean(s, on); return 1;
}
static int WxRain(unsigned char* w) { return WI(w, WX_SKY) == 3; }
static int WxSnows(unsigned char* w) { return WI(w, WX_SNOW) == 1 && WxWinter(w); }
static int l_weather_stop(lua_State* s)
{
    int k = lua_isnoneornil(s, 1) ? -1 : WxKind(s, 1), was = 0; unsigned char* w = World(); if (!g_wx.ok) { lua_pushboolean(s, 0); return 1; }
    if (k != 1) { was |= WxRain(w) || g_wx.rain > WxNow(w); g_wx.rain = 0; g_wx.rainStop = 1; }
    if (k != 0) { was |= WxSnows(w) || g_wx.snow > WxNow(w); g_wx.snow = 0; g_wx.snowStop = 1; }
    lua_pushboolean(s, was); return 1;
}
static int l_weather(lua_State* s)
{
    static const char* const season[4] = { "summer", "summer", "autumn", "winter" }, *const climate[5] = { "normal", "desert", "tropics", "siberia", "dry" };
    unsigned char* w = World(); double now = WxNow(w), left; int c = WxClimate(), y = WI(w, WX_SEASON); lua_newtable(s);
    lua_pushboolean(s, WxRain(w)); lua_setfield(s, -2, "rain"); lua_pushboolean(s, WxSnows(w)); lua_setfield(s, -2, "snow");
    left = g_wx.rain > now ? g_wx.rain - now : WxRain(w) && WF(w, WX_CLOCK) < 40 ? (40 - WF(w, WX_CLOCK)) / 60 : 0; lua_pushnumber(s, left); lua_setfield(s, -2, "rain_days");
    left = g_wx.snow > now ? g_wx.snow - now : WxSnows(w) && WF(w, WX_SNOWT) > 0 ? WF(w, WX_SNOWT) / 60 : 0; lua_pushnumber(s, left); lua_setfield(s, -2, "snow_days");
    lua_pushnumber(s, WF(w, WX_TEMP)); lua_setfield(s, -2, "temperature"); lua_pushnumber(s, WF(w, WX_NIGHT)); lua_setfield(s, -2, "night");
    if (WI(w, WX_SEASONS)) { lua_pushstring(s, y >= 0 && y < 4 ? season[y] : "summer"); lua_setfield(s, -2, "season"); }
    lua_pushstring(s, c > 0 && c < 5 ? climate[c] : "normal"); lua_setfield(s, -2, "climate"); return 1;
}
// road_snow() -> 0..1, average of all roads; road_snow(change): more or less snow on all roads, then the average
static int l_road_snow(lua_State* s)
{
    unsigned char* w = World(); double sum = 0; long long n = 0;
    if (!lua_isnoneornil(s, 1)) {
        double c = luaL_checknumber(s, 1); NeedGame(s); if (c > 1) c = 1; if (c < -1) c = -1; if (!g_wx.ok) { lua_pushnil(s); return 1; }
        RdFlush(); ((void (*)(unsigned char*, int))(g_exe + 0x44F240))(w, (int)(c * 255 + (c < 0 ? -0.5 : 0.5))); *(short*)(w + WX_ROADNEW) = 0x101; RdFlush();
    }
    unsigned char *net = rd(w + 0xF840, 8) ? *(unsigned char**)(w + 0xF840) : 0, **b = 0, **e = 0; if (net && rd(net + 0x2B0, 16)) { b = *(unsigned char***)(net + 0x2B0); e = *(unsigned char***)(net + 0x2B8); }
    if (b && e > b && rd(b, (e - b) * 8)) for (; b < e; ++b) { if (!rd(*b + 0xE8, 0x3C) || *(int*)(*b + 0x120) == 0x14) continue;
        unsigned char *p = *(unsigned char**)(*b + 0xE8), *q = *(unsigned char**)(*b + 0xF0); if (!p || q <= p || q - p > 100000 || !rd(p, q - p)) continue; for (; p < q; ++p) { sum += *p; ++n; } }
    lua_pushnumber(s, n ? sum / n / 255 : 0); return 1;
}
static int l_on_weather(lua_State* s) { return AddEvent(s, "weather"); }
static void WxPush(void* u) { int k = (int)(intptr_t)u; lua_newtable(L); lua_pushstring(L, k & 1 ? "snow" : "rain"); lua_setfield(L, -2, "name"); lua_pushboolean(L, k & 2); lua_setfield(L, -2, "started"); }
static void WxTick(unsigned char* w)
{
    if (!g_wx.ok) return; int now = WxRain(w) | WxSnows(w) << 1, was = g_wx.seen; g_wx.seen = now; if (was < 0 || was == now) return;
    for (int k = 0; k < 2; ++k) if ((was ^ now) >> k & 1) Fire("weather", WxPush, (void*)(intptr_t)(k | (now >> k & 1) << 1));
}
