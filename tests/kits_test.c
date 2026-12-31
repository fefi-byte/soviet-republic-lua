// kits_test.c - construction kits (kits.c) and lists of the police (ghosts.c) with an imitation of the game
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "../src/lua/lua.h"
#include "../src/lua/lauxlib.h"
#define KIT_TEST
#define B_TYPE 0x318
#define VT_SIZE 0xA0C8
#define GV_SITE 0
#define LOG(...) ((void)0)
typedef unsigned int DWORD; typedef unsigned char U8;
static U8 g_world[0x15000], *g_exe; static struct { float site; } g_useS = { 1 }, *g_use = &g_useS; static struct { int ok; } g_gv[1]; static DWORD g_now = 10000;
static struct { int (*installInlineHook)(void*, void*, void**, const void*, size_t, const char*); } *H;
static DWORD GetTickCount(void) { return g_now; }
static U8* World(void) { return g_world; }
static int GvSig(unsigned r, const void* s, int n) { return 0; }
static int VehSync(void) { return 1; } static U8 g_vtypes[2 * VT_SIZE]; static int VehList(U8** b) { *b = g_vtypes; return 2; }
static U8* ToB(lua_State* s, int i) { return lua_touserdata(s, i); }
static int rd(const void* p, size_t n) { return p != 0; }
typedef struct { U8 **a, **e, **c; } Vec;                              // vector of the game
static void Push(void* v, void* p) { Vec* x = v; if (x->e == x->c) { size_t n = x->e - x->a; x->a = realloc(x->a, (n * 2 + 4) * 8); x->e = x->a + n; x->c = x->a + n * 2 + 4; } *x->e++ = p; }
static void Cut(void* v, void* p) { Vec* x = v; for (U8** q = x->a; q < x->e; ++q) if (*q == p) { memmove(q, q + 1, (x->e - q - 1) * 8); --x->e; return; } }
static int Count(void* v) { Vec* x = v; return (int)(x->e - x->a); }
static int Buildings(U8*** b) { Vec* x = (Vec*)(g_world + 0x11BB8); *b = x->a; return Count(x); }
static int Pos(U8* b, float* x, float* z) { *x = *(float*)(b + 0x10); *z = *(float*)(b + 0x14); return 1; }
#define KIT_PUSH(vec, p) Push(vec, *(p))
static int g_gone;
#define KIT_GONE(w, v) (++g_gone, Cut((w) + 0x128C8, v), Cut(*(U8**)((v) + 0x4F8) + 0xC70, v), *(U8**)((v) + 0x4F0) ? Cut(*(U8**)((v) + 0x4F0) + 0xC70, v) : (void)0)
#define KIT_CARRY(truck, kit) (!(truck)[0x900])                          // 0x900: too small, only here
#include "../src/ghosts.c"
#include "../src/kits.c"
static int bad, n; static void ok(int c, const char* t) { ++n; if (!c) { ++bad; printf("FAILED %s\n", t); } }
static U8* BT(const char* name, int kind, int places) { U8* t = calloc(1, 0x1200); strcpy((char*)t, name); *(int*)(t + 0x368) = kind; *(U8**)(t + 0x1148) = (U8*)32; *(U8**)(t + 0x1150) = (U8*)(size_t)(32 + 32 * places); return t; }
static U8* B(U8* t, float x, float progress) { U8* b = calloc(1, 0x1430); *(U8**)(b + B_TYPE) = t; *(float*)(b + 0x10) = x; *(float*)(b + 0x604) = progress; *(int*)(b + 0x634) = progress < 1 ? 0 : -1; Push(g_world + 0x11BB8, b); return b; }
static U8* VT(const char* name, int cls, float speed) { U8* t = calloc(1, VT_SIZE); strcpy((char*)t, name); *(int*)(t + 0x8650) = cls; *(float*)(t + 0x8674) = speed; return t; }
static U8* V(U8* t, U8* at) { U8* v = calloc(1, 0x1C30); *(U8**)(v + 0x1748) = t; *(U8**)(v + 0x4F0) = *(U8**)(v + 0x4F8) = at; *(int*)(v + 0x50C) = -1; Push(at + 0xC70, v); Push(g_world + 0x128C8, v); return v; }
static float g_step; static U8* g_home;            // g_home: old offices, the machines are home at once
static void Work(void* w, U8* b, float t, char x, long long m1, long long m2, long long m3, long long m4)
{ *(float*)(b + 0x604) += g_step * g_use->site; if (*(float*)(b + 0x604) >= 1 && g_home) while (Count(b + 0xC70)) { U8* v = **(U8***)(b + 0xC70); Cut(b + 0xC70, v); *(U8**)(v + 0x4F0) = g_home; } }                // the game: work * factor
static unsigned long long Fit(void* w, U8* v, U8* b, int p, long long m1, long long m2, long long m3, long long m4) { return *(int*)(*(U8**)(v + 0x1748) + 0x8650) == 0x14; }
static U8* Plan(void* w, U8* p, U8* b, U8* v, char x, char y, long long m1, long long m2, long long m3, long long m4) { memset(p, 0, 64); if (Fit(w, v, b, 0, 0, 0, 0, 0)) { *(U8**)p = b; *(U8**)(p + 16) = v; *(int*)(p + 40) = 3; *(float*)(p + 44) = 0.2f; } return p; }
static int g_went; static unsigned long long Go(void* w, U8** p, U8* o, long long m1, long long m2, long long m3, long long m4) { ++g_went; *(int*)(p[2] + 0x50C) = 8; Push(p[2] + 0x680, p[0]); *(U8**)(p[2] + 0x4F0) = 0; return 1; }
static int Ask(void* w, U8* b, float* a, float* c, float* d, U8* t, U8* v, long long m1, long long m2, long long m3, long long m4) { return *(int*)(t + 0x8650) == 0x14; }
static void Arrive(U8* v, U8* b) { Cut(v + 0x680, b); *(U8**)(v + 0x4F0) = b; Push(b + 0xC70, v); }
static float Value(U8* b, U8* v) { U8 p[64]; KitPlanDetour(0, p, b, v, 0, 0); return *(U8**)p == b ? *(float*)(p + 44) : 0; }
static int Send(U8* b, U8* v, U8* o) { U8 p[64]; KitPlanDetour(0, p, b, v, 0, 0); return *(float*)(p + 44) > 0 && (int)KitGoDetour(0, (U8**)p, o); }
int main(void)
{
    g_origKitWork = Work; g_origKitFit = Fit; g_origKitPlan = Plan; g_origKitGo = Go; g_origKitAsk = Ask; g_kitOk = 1; g_world[0x1450D] = 1;
    U8 *hut = BT("123/hut", 2, 0), *hall = BT("123/hall", 2, 0), *house = BT("house", 2, 0), *office = BT("office", 12, 3), *yard = BT("123/yard", 5, 0), *customs = BT("customs", 20, 0);
    U8 *kt = VT("vehicles/kit", 0x14, 0), *cr = VT("vehicles/crane", 0x14, 60), *tr = VT("vehicles/truck", 1, 60); strcpy((char*)g_vtypes, "vehicles/kit"); strcpy((char*)g_vtypes + VT_SIZE, "vehicles/crane");
    lua_State* s = luaL_newstate(); lua_register(s, "construction_kit", l_construction_kit); lua_register(s, "construction_kits", l_construction_kits);
    #define LUA(c) (luaL_dostring(s, c) == LUA_OK && lua_toboolean(s, 1)); lua_settop(s, 0)
    int r = LUA("return construction_kit{ type = '/hut', vehicle = '/kit' }"); ok(r, "rule"); r = LUA("return construction_kit{ type = '=123/hall', vehicle = '=vehicles/kit', count = 2 }"); ok(r, "rule with exact names");
    r = LUA("return construction_kit{ type = '/hut', vehicle = '/kit', count = 1 }"); ok(r && g_nKit == 2, "the same type again replaces the rule");
    r = LUA("return construction_kit{ type = '/x', vehicle = 'nothing' }"); ok(!r && g_nKit == 2, "unknown vehicle refused"); r = LUA("return construction_kit{ vehicle = '/kit' }"); ok(!r, "type missing");
    r = LUA("return construction_kit{ type = '/x', vehicle = '/kit', fetch = 'moon' }"); ok(!r, "wrong fetch"); r = LUA("return construction_kit{ type = '/hut', vehicle = '/kit', count = 1.5 }"); ok(!r, "count not whole");

    U8 *o = B(office, 0, 1), *y1 = B(yard, 900, 1), *y2 = B(yard, 300, 1), *cu = B(customs, 10, 1), *a = B(hut, 100, 0), *z = B(house, 200, 0); Push(a + 0x880, o); Push(z + 0x880, o);
    U8 *crane = V(cr, o), *k1 = V(kt, y1), *k2 = V(kt, y2), *k3 = V(kt, cu);
    ok(Value(z, crane) > 0 && KitFitDetour(0, crane, z, 0) && Value(z, k1) == 0 && !KitFitDetour(0, k1, z, 0), "ordinary site: crane yes, kit no");
    ok(Value(a, crane) == 0 && !KitFitDetour(0, crane, a, 0) && !Send(a, crane, o) && Value(a, k1) >= 1, "site with a rule: kit yes, crane no");
    float p3, p4, p5; ok(KitAskDetour(0, a, &p3, &p4, &p5, cr, 0) == 0 && KitAskDetour(0, a, &p3, &p4, &p5, kt, 0) == 1 && KitAskDetour(0, z, &p3, &p4, &p5, cr, 0) == 1 && KitAskDetour(0, z, &p3, &p4, &p5, kt, 0) == 0, "the same for old offices");
    g_step = 0.5f; for (int i = 0; i < 9; ++i) KitWorkDetour(0, a, 0, 0); ok(*(float*)(a + 0x604) == 0 && g_use->site == 1, "no work without the kit"); KitWorkDetour(0, z, 0, 0); ok(*(float*)(z + 0x604) == 0.5f, "work on an ordinary site");
    a[0x608] = 1; KitWorkDetour(0, a, 0, 0); ok(*(float*)(a + 0x604) == 0, "paid with money: no work either"); a[0x608] = 0;

    KitTick(); ok(*(U8**)(k2 + 0x4F8) == y2, "no truck: nothing is fetched"); U8* truck = V(tr, o); KitTick(); ok(*(U8**)(k2 + 0x4F8) == y2, "not again within two seconds");
    g_now += 3000; KitTick(); ok(*(U8**)(k2 + 0x4F8) == o && *(int*)(k2 + 0x50C) == 8 && Count(o + 0xC70) == 3, "the nearest kit of a storage goes to the office"); ok(*(U8**)(k1 + 0x4F8) == y1 && *(U8**)(k3 + 0x4F8) == cu, "the others stay, customs too");
    g_now += 3000; KitTick(); ok(Count(o + 0xC70) == 3, "only one is fetched");
    ok(Send(a, k2, o) && !Send(a, k1, o) && KitsComing(&g_kit[0], a) == 1, "one is enough"); KitWorkDetour(0, a, 0, 0); ok(*(float*)(a + 0x604) == 0, "on the way is not there");
    Arrive(k2, a); ok(Value(a, crane) > 0 && KitFitDetour(0, k2, a, 0) && Value(a, k1) == 0, "when it is there a crane may help"); lua_pushlightuserdata(s, a); lua_setglobal(s, "site"); r = LUA("local k = construction_kits(site); return k.need == 1 and k.there == 1 and k.coming == 0"); ok(r, "construction_kits");
    KitWorkDetour(0, a, 0, 0); ok(*(float*)(a + 0x604) == 0.5f && !g_nKitUsed, "work goes on"); KitWorkDetour(0, a, 0, 0); ok(g_nKitUsed == 1, "finished"); g_now += 3000; KitTick(); ok(g_gone == 1 && Count(g_world + 0x128C8) == 4 && Count(o + 0xC70) == 2, "the kit is used up");
    r = LUA("return construction_kits(site) == nil"); ok(r, "finished: nothing needed");

    U8* h = B(hall, 100, 0); Push(h + 0x880, o); g_now += 3000; KitTick(); ok(*(U8**)(k1 + 0x4F8) == o && *(U8**)(k3 + 0x4F8) == cu, "two needed, one in a storage"); Send(h, k1, o); Arrive(k1, h); KitWorkDetour(0, h, 0, 0); ok(*(float*)(h + 0x604) == 0, "one of two: no work");
    g_kit[1].fetch = 2; g_now += 3000; KitTick(); ok(*(U8**)(k3 + 0x4F8) == o, "fetch = customs, an office without a free place fetches too");
    g_home = o; Send(h, k3, o); Arrive(k3, h); KitWorkDetour(0, h, 0, 0); KitWorkDetour(0, h, 0, 0); ok(!Count(h + 0xC70), "taken home"); KitTick(); ok(g_gone == 3 && *(float*)(h + 0x604) == 1, "both are used up");
    r = LUA("return construction_kit{ type = '/hut', count = 0 }"); ok(r && g_nKit == 1, "count = 0 takes the rule back");

    U8 *o2 = B(BT("office", 12, 1), 5000, 1), *o3 = B(BT("office", 12, 9), 9000, 1), *h2 = B(hall, 100, 0); lua_pushlightuserdata(s, h2); lua_setglobal(s, "site"); g_kit[0].n = 1;
    #define WHY(x) LUA("return construction_kits(site).why == " x)
    r = WHY("\"no_office\""); ok(r, "why: no office"); Push(h2 + 0x880, o2); Push(h2 + 0x880, o3); r = WHY("\"no_kit\""); ok(r, "why: no kit"); U8 *k4 = V(kt, y1); r = WHY("\"no_truck\""); ok(r, "why: no truck");
    U8* tr2 = VT("vehicles/small", 1, 60); tr2[0x900] = 1; V(tr2, o3); r = WHY("\"truck_too_small\""); ok(r, "why: truck too small"); g_now += 3000; KitTick(); ok(*(U8**)(k4 + 0x4F8) == y1, "a truck that is too small fetches nothing");
    V(tr, o2); r = WHY("\"waiting\""); ok(r, "why: about to be fetched"); g_kit[0].fetch = 0; r = WHY("\"by_hand\""); ok(r, "why: by hand"); g_kit[0].fetch = 1; g_world[0x1450D] = 0; r = WHY("\"old_offices\""); ok(r, "why: old offices"); g_world[0x1450D] = 1;
    V(tr, o3); g_now += 3000; KitTick(); ok(*(U8**)(k4 + 0x4F8) == o3, "the office with a free place comes first, even if it is farther away"); r = WHY("\"waiting\""); ok(r, "why: owned by the office, not under way yet"); Send(h2, k4, o3); r = WHY("nil"); ok(r, "why: on the way");

    U8 *police = B(BT("police", 77, 0), 0, 1), *dead = calloc(1, 0x1430); Push(police + 0xF90, a); Push(police + 0xF90, dead); Push(police + 0xF90, h); Push(police + 0xF90, dead);
    ok(GhostLists() == 2 && Count(police + 0xF90) == 2 && (*(U8***)(police + 0xF90))[0] == a && (*(U8***)(police + 0xF90))[1] == h, "deleted buildings leave the list, order kept"); ok(GhostLists() == 0, "nothing left to find");
    if (bad) printf("kits: %d of %d FAILED\n", bad, n); else printf("kits: all %d checks passed\n", n); return bad != 0;
}
