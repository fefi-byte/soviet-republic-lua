// weather_test.c - src/weather.c with a small copy of the two functions of the game (sky, seasons) instead of the game. Built by run.sh
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include "../src/lua/lua.h"
#include "../src/lua/lauxlib.h"
#include "../src/lua/lualib.h"
#define W_DAY 0x5B8
#define W_YEAR 0x5BC
#define LOG(...) (printf(__VA_ARGS__), puts(""))
typedef unsigned DWORD; enum { PAGE_READWRITE, PAGE_EXECUTE_READWRITE };
static unsigned char g_exe[8], g_w[0x20000]; static unsigned char* World(void) { return g_w; }
static int rd(const void* p, size_t n) { (void)n; return p != 0; }
static void RdFlush(void) {} static void NeedGame(lua_State* s) { (void)s; }
enum { GV_RAIN, GV_SNOW, GV_TEMP, GV_N }; static struct { float val; int ok; } g_gv[GV_N] = { { 1 }, { 1 }, { 0 } };
static float GvRnd(void) { return (rand() >> 4) % 100000 / 100000.f; }
static int GvJump(unsigned a, unsigned char* s, unsigned char* c, int k, int n) { (void)a; (void)s; (void)c; (void)n; return k > 0 && k < 80; }
static int GvSig(unsigned a, const void* s, int n) { (void)a; (void)s; (void)n; return 1; } static int MedPoke(unsigned char* a, const void* d, int n) { (void)a; (void)d; (void)n; return 1; }
static int VirtualProtect(void* a, size_t n, int p, DWORD* o) { (void)a; (void)n; (void)p; (void)o; return 1; }
static int g_climate; static lua_State* L; typedef void (*PushArg)(void*); static int g_ev[4];
static void Fire(const char* n, PushArg p, void* u) { (void)n; (void)p; g_ev[(intptr_t)u]++; }
static int AddEvent(lua_State* s, const char* n) { (void)s; (void)n; return 0; }
static struct Host { int (*installInlineHook)(void*, void*, void**, const void*, size_t, const char*); void* (*allocNear)(void*, size_t); } g_h, *H = &g_h;
#define WX_TEST
#include "../src/weather.c"
static float g_dt = 0.25f; static int g_sky, g_roadN;
static void TestSky(unsigned char* w, int to) { (void)w; g_sky = to; } static void TestRoad(unsigned char* w, int c) { (void)w; g_roadN += c; }
#define I(o) (*(int*)(g_w + (o)))
#define F(o) (*(float*)(g_w + (o)))
static void OrigSky(unsigned char* w, char init)            // exe+0x3527F0, normal climate
{
    if (!I(WX_DAYNIGHT)) return; if (WxSkyStep(w, init)) return; int sky = I(WX_SKY), to = sky, ph = I(W_DAY) % 13, d = I(W_DAY); float c = F(WX_CLOCK);
    if (c == 0 && sky == 3) to = 0; if (ph == 6 || ph == 9) to = 1; else if (ph == 7 || ph == 8) to = 2; if (ph == 10) to = 0;
    if (ph <= 5 && d > 53 && d < 325 && d != 247) { if (c == 0 && sky == 0) { if (rand() % 8 == 1 || w[WX_FORCE]) { to = 3; w[WX_FORCE] = 0; } } else if (c - g_dt < 40 && c > 40 && sky == 3) to = 0; }
    F(WX_NIGHT) = ph == 7 || ph == 8; if (to != sky) { g_sky = to; I(WX_SKY) = to; }
}
static void OrigSeason(unsigned char* w, char init)         // exe+0x5F7970
{
    (void)w; int d = I(W_DAY), win = d < 52 || d >= 326; if (init) { I(WX_SNOW) = 0; F(WX_SNOWT) = 5; F(WX_TEMP) = F(WX_TEMPTO) = 10; F(WX_TEMPT) = 5; I(WX_SEASON) = win ? 3 : 1; return; }
    if (F(WX_TEMP) < F(WX_TEMPTO)) F(WX_TEMP) += g_dt; if (F(WX_TEMP) > F(WX_TEMPTO)) F(WX_TEMP) -= g_dt;
    if (win) { I(WX_SEASON) = 3; if (d == 326) I(WX_SNOW) = 1; } else { I(WX_SEASON) = d < 247 ? 1 : 2; I(WX_SNOW) = 0; }
    if ((F(WX_TEMPT) -= g_dt) <= 0) { F(WX_TEMPT) = 15 + rand() % 10; F(WX_TEMPTO) = 10; }
    if ((F(WX_SNOWT) -= g_dt) <= 0 && I(WX_SEASON) == 3) { F(WX_SNOWT) = 30 + rand() % 20; I(WX_SNOW) = rand() % 8; }
    if (I(WX_SNOW) == 1 && ((int)(F(WX_CLOCK) / 5.4545f) != (int)((F(WX_CLOCK) - g_dt) / 5.4545f))) TestRoad(g_w, 30);
}
static int g_dn, g_dnPhase;                                   // daynight.dll: one cycle of 13 phases per day, its own day and clock during the call
static void Sky(unsigned char* w, char init)
{
    if (!g_dn) { OrigSky(w, init); return; }
    int day = I(W_DAY), ph; float t = F(WX_CLOCK), u = t / 60 * 13; ph = (int)u; if (ph > 12) ph = 12; int d = day - day % 13 + ph; float c = (u - ph) * 60; if (ph != g_dnPhase) c = 0; g_dnPhase = ph;
    I(W_DAY) = d; F(WX_CLOCK) = c; OrigSky(w, init); I(W_DAY) = day; F(WX_CLOCK) = t;
}
static void Frame(void) { F(WX_CLOCK) += g_dt; if (F(WX_CLOCK) >= 60) { F(WX_CLOCK) = 0; if (++I(W_DAY) >= 365) { I(W_DAY) = 0; I(W_YEAR)++; } } Sky(g_w, 0); SeasonDetour(g_w, 0); WxTick(g_w); }
static void Days(double n) { for (long i = 0; i < (long)(n * 60 / g_dt); ++i) Frame(); }
static void World_(int day) { memset(g_w, 0, sizeof g_w); I(W_DAY) = day; I(W_YEAR) = 1960; I(WX_SEASONS) = I(WX_DAYNIGHT) = 1; Sky(g_w, 1); SeasonDetour(g_w, 1); WxReset(); memset(g_ev, 0, sizeof g_ev); }
static int bad; static void Ok(int c, const char* t) { printf("%s  %s\n", c ? "ok   " : "WRONG", t); bad += !c; }
static const char* Do(const char* code) { static char r[200]; lua_settop(L, 0); if (luaL_dostring(L, code)) snprintf(r, sizeof r, "error %s", lua_tostring(L, -1)); else snprintf(r, sizeof r, "%s", luaL_tolstring(L, 1, 0)); return r; }
static int Hook(void* a, void* d, void** o, const void* s, size_t n, const char* t) { (void)a; (void)s; (void)n; (void)t; (void)d; *o = (void*)OrigSeason; return 1; }
static void* Near(void* a, size_t n) { (void)a; (void)n; static float m[16]; return m; }
static int Count(int kind, float often, int years) { World_(60); g_gv[kind ? GV_SNOW : GV_RAIN].val = often; Days(365.0 * years); g_gv[GV_RAIN].val = g_gv[GV_SNOW].val = 1; return g_ev[kind | 2]; }
int main(void)
{
    srand(7); g_h.installInlineHook = Hook; g_h.allocNear = Near; WxInstall(); L = luaL_newstate(); luaL_openlibs(L); g_wxClock = Near(0, 0); g_wx.ok = 1;
    lua_register(L, "start", l_weather_start); lua_register(L, "stop", l_weather_stop); lua_register(L, "weather", l_weather); lua_register(L, "keep", l_weather_until);
    int r1 = Count(0, 1, 40), r4 = Count(0, 4, 40), r0 = Count(0, 0, 40), s1 = Count(1, 1, 40), s0 = Count(1, 0, 40), s6 = Count(1, 6, 40); printf("       rain %d, x4 %d, x0 %d; snow %d, x6 %d, x0 %d\n", r1, r4, r0, s1, s6, s0);
    Ok(r0 == 0 && r1 > 300 && r4 > 2.2 * r1, "how often it rains"); Ok(s6 > 1.5 * s1 && s0 <= 41, "how often it snows");
    World_(13 * 10); g_gv[GV_RAIN].val = 0; Frame(); Do("return start('rain', 2.5)"); Days(0.1); Ok(I(WX_SKY) == 3 && *g_wxClock == 20 && g_sky == 3, "rain begins at once"); Days(2.3); Ok(I(WX_SKY) == 3, "and goes on for days"); Days(0.2); Ok(I(WX_SKY) == 0 && g_sky == 0, "and ends");
    Ok(*g_wxClock == F(WX_CLOCK), "clock of the drops is the real one again"); Ok(g_ev[2] == 1 && g_ev[0] == 1, "one beginning, one end");
    World_(13 * 10 + 5); Do("return start('rain', 9)"); Days(1.5); Ok(I(WX_SKY) == 1, "sunset"); Days(1); Ok(I(WX_SKY) == 2 && F(WX_NIGHT) == 1, "night"); Days(4); Ok(I(WX_SKY) == 3 && F(WX_NIGHT) == 0, "rain goes on in the morning");
    Ok(!strcmp(Do("return stop('rain')"), "true"), "stop"); Days(0.1); Ok(I(WX_SKY) == 0, "dry"); Ok(!strcmp(Do("return stop()"), "false"), "nothing to stop");
    I(WX_SKY) = 3; Do("return stop()"); Days(0.02); Ok(I(WX_SKY) == 0, "rain of the game stopped");
    Do("return start('rain', 3)"); double until = g_wx.rain; WxReset(); lua_pushnumber(L, until); lua_setglobal(L, "u"); Ok(!strcmp(Do("return keep('rain', u)"), "true") && g_wx.rain == until, "goes on after loading"); Ok(!strcmp(Do("return keep('rain', u - 100)"), "false"), "what is over does not");
    World_(150); Ok(!strcmp(Do("local a, b = start('snow') return b"), "snow only in winter"), "no snow in summer");
    World_(10); g_gv[GV_SNOW].val = 0; Ok(!strcmp(Do("local a, b = start('rain') return b"), "no rain in winter"), "no rain in winter"); Do("return start('snow', 3)"); Days(0.05); Ok(I(WX_SNOW) == 1, "snow begins at once"); g_roadN = 0; Days(2.9); Ok(I(WX_SNOW) == 1 && g_roadN >= 700, "for three days, roads fill up"); Days(0.2); Ok(I(WX_SNOW) == 0, "and ends");
    Do("return start('snow', 60)"); Days(50); Ok(I(WX_SNOW) == 0 && I(WX_SEASON) != 3 && g_wx.snow == 0, "ends with the winter");
    World_(100); g_gv[GV_TEMP].val = -15; Days(1); Ok(F(WX_TEMP) < -4 && F(WX_TEMP) > -6, "colder"); Days(5); Ok(F(WX_TEMP) < -4 && F(WX_TEMP) > -6, "stays colder, not more and more"); g_gv[GV_TEMP].val = 0; Days(1); Ok(F(WX_TEMP) > 9 && F(WX_TEMP) < 11, "back to normal");
    World_(100); I(WX_DAYNIGHT) = 0; Do("return start('rain', 1)"); Days(0.5); Ok(I(WX_SKY) == 3, "rain without day and night"); Days(0.6); Ok(I(WX_SKY) == 0, "ends too");
    World_(100); g_w[WX_FIXED] = 1; Do("return start('rain', 1)"); Days(0.2); Ok(g_wx.rainOn == 0, "fixed sky of the game is left alone");
    g_dn = 1; g_dt = 0.02f; World_(130); g_gv[GV_RAIN].val = 0; Frame(); Do("return start('rain', 3)"); Days(0.2); Ok(I(WX_SKY) == 3, "with daynight.dll: rain at once"); Days(0.45); Ok(I(WX_SKY) == 2 && F(WX_NIGHT) == 1, "night within the same day"); Days(0.5); Ok(I(WX_SKY) == 3, "rain again the next morning");
    Days(1); Ok(g_wx.rain > g_wx.now && I(WX_SKY) == 3, "days are those of the calendar"); Days(1); Ok(I(WX_SKY) != 3 && g_wx.rain < g_wx.now, "and it ends after three of them"); g_gv[GV_RAIN].val = 8; memset(g_ev, 0, sizeof g_ev); Days(20); Ok(g_ev[2] > 30, "rolled several times a day"); g_dn = 0; g_dt = 0.25f;
    puts(bad ? "FAILED" : "all passed"); return bad != 0;
}
