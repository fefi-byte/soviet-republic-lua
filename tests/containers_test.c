// containers_test.c - containers bought and carried without hand work (containers.c) with an imitation of the game
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <math.h>
#include "../src/lua/lua.h"
#include "../src/lua/lauxlib.h"
#define KIT_TEST
#define KIT_CARRY(truck, kit) 1
#define CT_TEST
#define B_TYPE 0x318
#define VT_SIZE 0xA0C8
#define R_STRIDE 0x380
#define GV_SITE 0
#define LOG(...) ((void)0)
#define _stricmp strcasecmp
typedef unsigned int DWORD; typedef unsigned char U8;
static U8 g_world[0x15000], *g_exe; static struct { float site; } g_useS = { 1 }, *g_use = &g_useS; static struct { int ok; } g_gv[1]; static DWORD g_now = 10000;
static struct { int (*installInlineHook)(void*, void*, void**, const void*, size_t, const char*); } *H;
static DWORD GetTickCount(void) { return g_now; }
static U8* World(void) { return g_world; }
static int GvSig(unsigned r, const void* s, int n) { return 0; }
static int VehSync(void) { return 1; } static U8 g_vtypes[8 * VT_SIZE]; static int g_nvt; static int VehList(U8** b) { *b = g_vtypes; return g_nvt; }
static U8 g_goods[4 * R_STRIDE]; static int Resources(U8** r) { *r = g_goods; return 4; } static U8* Resource(const char* n) { for (int i = 0; i < 4; ++i) if (!strcmp((char*)g_goods + i * R_STRIDE, n)) return g_goods + i * R_STRIDE; return 0; }
typedef struct { int customsClosed; } Cache; static Cache g_cache; static U8* g_shut; static Cache* GetCache(U8* b) { g_cache.customsClosed = b == g_shut; return &g_cache; }
typedef struct { U8 **a, **e, **c; } Vec; typedef struct { U8 *b, *e, *c; } SVec;                               // vectors of the game
static void Push(void* v, void* p) { Vec* x = v; if (x->e == x->c) { size_t n = x->e - x->a; x->a = realloc(x->a, (n * 2 + 4) * 8); x->e = x->a + n; x->c = x->a + n * 2 + 4; } *x->e++ = p; }
static void Cut(void* v, void* p) { Vec* x = v; for (U8** q = x->a; q < x->e; ++q) if (*q == p) { memmove(q, q + 1, (x->e - q - 1) * 8); --x->e; return; } }
static int Count(void* v) { Vec* x = v; return (int)(x->e - x->a); }
static U8* Add(void* v, int size) { SVec* x = v; size_t n = x->e - x->b; x->b = realloc(x->b, n + size); x->e = x->c = x->b + n + size; memset(x->b + n, 0, size); return x->b + n; }
static int SlotPush(SVec* v, U8* rec) { *(U8**)Add(v, 16) = rec; return 1; }
static int Buildings(U8*** b) { Vec* x = (Vec*)(g_world + 0x11BB8); *b = x->a; return Count(x); }
static int IsBuilding(U8* p) { U8** b; int n = Buildings(&b); for (int i = 0; i < n; ++i) if (b[i] == p) return 1; return 0; }
static U8* ToB(lua_State* s, int i) { return lua_touserdata(s, i); } static void PushB(lua_State* s, U8* b) { lua_pushlightuserdata(s, b); }
static int Pos(U8* b, float* x, float* z) { *x = *(float*)(b + 0x10); *z = *(float*)(b + 0x14); return 1; }
#define KIT_PUSH(vec, p) Push(vec, *(p))
#define KIT_GONE(w, v) ((void)0)
static int g_noRoom, g_booked; static double g_bookedT;
static int Create(U8* w, U8* house, U8* g, float t, U8* type);
static int Stop(U8* v, U8* b) { Push(v + 0x680, b); U8* o = Add(v + 0x638, 0x198); o[0] = o[0xC8] = 1; memset(o + 0x20, 1, 9); memset(o + 0xE8, 1, 9); return 1; }
static int Fits(U8* t, U8* c) { if (!*(U8**)(t + 0x7C88)) return 0; float* p = (float*)(*(U8**)(t + 0x7C88) + 0xC); return p[5] - p[2] >= (*(float*)(c + 0x34C) - *(float*)(c + 0x340)) * 0.95f; }
#define CT_CREATE(w, b, g, t, ty) Create(w, b, g, t, ty)
#define CT_BOOK(w, g, list) (++g_booked, g_bookedT += *(float*)((g) + 8))
#define CT_FITS(truck, box) Fits(truck, box)
#define CT_IDLE(v) (!*(U8**)((v) + 0x528) && *(U8**)((v) + 0x4F0) && *(U8**)((v) + 0x4F0) == *(U8**)((v) + 0x4F8))
#define CT_STOP(v, b) Stop(v, b)
#define CT_CLEAR(half) ((void)0)
#define CT_READY() 1
#include "../src/kits.c"
#include "../src/containers.c"
static int bad, n; static void ok(int c, const char* t) { ++n; if (!c) { ++bad; printf("FAILED %s\n", t); } }
static U8* BT(const char* name, int kind, int unpack) { U8* t = calloc(1, 0x1200); strcpy((char*)t, name); *(int*)(t + 0x368) = kind; *(int*)(t + 0xC58) = -1; *(int*)(t + 0xC5C) = unpack; return t; }
static U8* B(U8* t, float x) { U8* b = calloc(1, 0x1430); *(U8**)(b + B_TYPE) = t; *(float*)(b + 0x10) = x; *(float*)(b + 0x604) = 1; Push(g_world + 0x11BB8, b); return b; }
static U8* Store(U8* b, int cls, float cap, U8* good) { U8* s = Add(b + 0x970, 0xE0); *(int*)(s + 0x90) = cls; *(float*)(s + 0x8C) = cap; if (good) SlotPush((SVec*)s, good); return s; }
static U8* Slot(U8* b) { return *(U8**)*(U8**)(b + 0x970); }           // first good of the first storage
static U8* VTy(const char* name, int kind, int cls, float cap, float len) { U8* t = g_vtypes + g_nvt++ * (size_t)VT_SIZE; strcpy((char*)t, name); *(int*)(t + 0x2B8) = kind; *(int*)(t + 0x8650) = cls; *(float*)(t + 0x8654) = cap; *(int*)(t + 0x9BA0) = 1950; *(int*)(t + 0x9BA8) = 3000;
    if (kind == 9) { *(float*)(t + 0x344) = *(float*)(t + 0x348) = 2.3f; *(float*)(t + 0x34C) = len; } else if (len > 0) { U8* p = Add(t + 0x7C88, 0x80); *(float*)(p + 0x18) = *(float*)(p + 0x1C) = 2.4f; *(float*)(p + 0x20) = len; } return t; }
static U8* V(U8* t, U8* at) { U8* v = calloc(1, 0x1C30); *(U8**)(v + 0x1748) = t; *(U8**)(v + 0x4F0) = *(U8**)(v + 0x4F8) = at; Push(at + 0xC70, v); Push(g_world + 0x128C8, v); return v; }
static int Create(U8* w, U8* house, U8* g, float t, U8* type) { if (g_noRoom) return 0; U8* v = V(type, house); U8* s = Add(v + 0x3B8, 16); *(U8**)s = *(U8**)g; *(float*)(s + 8) = t; *(float*)(g + 8) -= t; return 1; }
static U8* Serve(U8* o, U8* b, int load, int unload) { U8 *e = calloc(1, 0x18), *q = calloc(1, 0x198); e[0] = 1; *(U8**)(e + 8) = b; *(U8**)(e + 16) = q; q[0] = load; q[0xC8] = unload; Push(o + 0xD38, e); return e; }
static void Tick(void) { g_now += 2000; *(float*)(g_world + 0x5C4) += 0.1f; CtTick(); }
static int At(U8* b) { CtLook(); int k = 0; for (int i = 0; i < g_nCtBox; ++i) k += g_ctBox[i].at == b; return k; }
static U8* Order(U8* v, int i) { return *(U8**)(v + 0x638) + i * 0x198; }
static U8* StopAt(U8* v, int i) { return (*(U8***)(v + 0x680))[i]; }
static void Leave(U8* v) { *(U8**)(v + 0x4F0) = 0; }
static int Load(U8* v, U8* a, int most) { U8 *l = Order(v, *(int*)(v + 0x698)), **f = *(U8***)(l + 0x68), **ty = *(U8***)(l + 0x98); int k = 0; Vec* x = (Vec*)(a + 0xC70);        // the game: what the order allows
    for (int i = 0; i < Count(x) && k < most; ) { U8* c = x->a[i]; if (c != v && l[0] && (!Count(l + 0x68) || *(U8**)*(U8**)(c + 0x3B8) == f[0]) && (!Count(l + 0x98) || *(U8**)(c + 0x1748) == ty[0])) { Cut(x, c); Push(v + 0x488, c); *(U8**)(c + 0x4F0) = *(U8**)(c + 0x4F8) = 0; *(U8**)(c + 0x4A0) = v; ++k; } else ++i; }
    ++*(int*)(v + 0x698); return k; }
static void Unload(U8* v, U8* b) { while (Count(v + 0x488)) { U8* c = **(U8***)(v + 0x488); Cut(v + 0x488, c); *(U8**)(c + 0x4A0) = 0; *(U8**)(c + 0x4F0) = *(U8**)(c + 0x4F8) = b; Push(b + 0xC70, c); } ++*(int*)(v + 0x698); }
static void Home(U8* v) { *(U8**)(v + 0x4F0) = *(U8**)(v + 0x4F8); *(U8**)(v + 0x688) = *(U8**)(v + 0x680); *(U8**)(v + 0x640) = *(U8**)(v + 0x638); *(float*)(v + 0x508) = 0; }
static int Unpack(U8* b) { for (int i = 0; i < Count(b + 0xC70); ++i) { U8* c = (*(U8***)(b + 0xC70))[i]; if (*(int*)(*(U8**)(c + 0x1748) + 0x2B8) != 9) continue; *(float*)(Slot(b) + 8) += *(float*)(*(U8**)(c + 0x3B8) + 8); Cut(b + 0xC70, c); Cut(g_world + 0x128C8, c); return 1; } return 0; }
int main(void)
{
    setvbuf(stdout, 0, _IONBF, 0);
    static const char* kG[4] = { "food", "steel", "clothes", "vehicles" }; for (int i = 0; i < 4; ++i) { U8* g = g_goods + i * R_STRIDE; strcpy((char*)g, kG[i]); *(float*)(g + 0x58) = 100; *(float*)(g + 0x5C) = 300; if (i == 1) *(float*)(g + 0xCC + 0x20) = 1; if (i == 0 || i == 2) { *(float*)(g + 0xCC) = 0.5f; g[0xC8] = 1; } }
    U8 *food = Resource("food"), *clothes = Resource("clothes"); double *usd = (double*)(g_world + 0x5A8), *rub = (double*)(g_world + 0x5B0); g_ctOk = 1; *(int*)(g_world + 0x5BC) = 1973; g_world[0x13739] = g_world[0x13741] = 1; *usd = *rub = 1e6;
    U8 *c10 = VTy("containers/covered_10", 9, 0, 8, 3.03f), *c20 = VTy("containers/covered_20", 9, 0, 19.5f, 5.91f), *c40 = VTy("containers/covered_40", 9, 0, 29.2f, 11.54f), *flat = VTy("vehicles/flat", 1, 1, 13, 8.1f), *van = VTy("vehicles/van", 1, 0, 13, 0); (void)c10; (void)c40;
    U8 *east = B(BT("customs", 20, -1), 1000), *west = B(BT("customs", 20, -1), 100), *hall = B(BT("container_unpacking", 44, 0), 0), *office = B(BT("office", 43, -1), 500), *pack = B(BT("container_packing", 44, -1), 50), *house = B(BT("house", 2, -1), 5);
    *(int*)(east + 0x9EC) = 4; *(int*)(west + 0x9EC) = 3; for (int i = 0; i < 2; ++i) { U8* h = i ? west : east; Store(h, 0, 1, food); Store(h, 10, 0, 0); } Store(hall, 0, 350, food); Store(hall, 10, 15, 0); Store(pack, 0, 350, food); Store(pack, 10, 15, 0);
    lua_State* s = luaL_newstate(); lua_register(s, "container_supply", l_container_supply); lua_register(s, "container_supplies", l_container_supplies); lua_register(s, "container_offers", l_container_offers); lua_register(s, "container_offices", l_container_offices); lua_register(s, "container_facility", l_container_facility);
    lua_pushlightuserdata(s, hall); lua_setglobal(s, "hall"); lua_pushlightuserdata(s, house); lua_setglobal(s, "house"); lua_pushlightuserdata(s, east); lua_setglobal(s, "east"); lua_pushlightuserdata(s, west); lua_setglobal(s, "west");
    int r;
    #define LUA(c) (luaL_dostring(s, c) == LUA_OK && lua_toboolean(s, 1)); lua_settop(s, 0)
    r = LUA("return container_supply{ to = hall, good = 'nothing', amount = 5 }"); ok(!r, "unknown good"); r = LUA("return container_supply{ to = house, good = 'food', amount = 5 }"); ok(!r && !g_nCt, "a house unloads nothing"); r = LUA("return container_supply{ to = hall, good = 'steel', amount = 5 }"); ok(!r && !g_nCt, "steel is not sold in containers");
    r = LUA("return container_supply{ to = hall, good = 'food', amount = 5, from = 'moon' }"); ok(!r, "wrong border"); r = LUA("return container_supply{ to = hall, good = 'food', amount = 5, from = house }"); ok(!r, "from is no customs house"); r = LUA("return container_supply{ to = hall, good = 'food', amount = 5, size = 'covered_99' }"); ok(!r && !g_nCt, "unknown size"); r = LUA("return container_supply{ to = hall, good = 'food', amount = -1 }"); ok(!r, "negative amount");
    r = LUA("local o = container_offers('food'); return #o == 3 and o[2].tonnes == 9.75 and o[2].usd == 975 and o[2].rub == 2925"); ok(r, "offers"); r = LUA("return #container_offers('steel') == 0 and #container_offers() == 6"); ok(r, "offers of all goods");

    r = LUA("return container_facility(hall) == 'unload' and container_facility(house) == nil"); ok(r, "container_facility");
    // without an office: the nearest customs house, 20'
    r = LUA("return container_supply{ to = hall, good = 'food', amount = 20 }"); ok(r && g_nCt == 1, "order"); Tick(); ok(At(west) == 0, "the first look buys nothing, the clock may stand"); Tick(); ok(At(west) == 1 && *usd == 1e6 - 975 && *rub == 1e6 && g_booked == 1 && fabs(g_bookedT - 9.75) < 1e-6, "one 20' container from the nearest customs house, paid in dollars and in the statistics");
    g_now += 2000; CtTick(); g_now += 2000; CtTick(); ok(At(west) == 1, "nothing is bought while the game stands still"); g_now += 100; *(float*)(g_world + 0x5C4) += 1; CtTick(); ok(At(west) == 1, "not more often than every 1.5 seconds"); Tick(); Tick(); ok(At(west) == 3 && g_ct[0].state == CS_BUYING, "until enough is on its way"); Tick(); Tick(); ok(At(west) == 3 && g_ct[0].state == CS_OK && *usd == 1e6 - 3 * 975, "and not more");
    r = LUA("local x = container_supplies(hall)[1]; return x.good == 'food' and x.at_customs == 3 and x.coming_tonnes == 29.25 and x.state == 'ok' and x.bought == 3 and x.paid_usd == 2925 and x.paid_rub == 0 and x.customs == west and #container_supplies(house) == 0"); ok(r, "container_supplies");
    // a player's own line brings them
    U8* mine = V(flat, west); *(U8**)(mine + 0x4F8) = 0; Stop(mine, west); Stop(mine, hall); Load(mine, west, 1); Leave(mine); Tick(); Tick(); ok(g_ct[0].coming == 1 && g_ct[0].waiting == 2 && At(west) == 2, "containers on a line to the facility count"); Unload(mine, hall); Tick(); Tick(); ok(g_ct[0].standing == 1 && At(west) == 2, "those at the facility too"); Unpack(hall); Tick(); ok(g_ct[0].have == 9.75f && At(west) == 2, "and what is in the warehouse");
    *(float*)(Slot(hall) + 8) = 0; Tick(); ok(At(west) == 3, "used up: the next one is bought");
    // an office
    r = LUA("return container_supply{ to = hall, good = 'food', amount = 0 }"); ok(r && !g_nCt, "amount = 0 takes it back"); Serve(office, east, 1, 0); U8* eh = Serve(office, hall, 0, 1); U8 *t1 = V(flat, office), *t2 = V(flat, office), *t3 = V(van, office); Slot(hall); Tick(); ok(At(east) == 0, "no order, nothing happens");
    double r0 = *rub; r = LUA("return container_supply{ to = hall, good = 'food', amount = 8 }"); Tick(); ok(g_ct[0].at == east && g_ct[0].type == c20 && At(east) == 1 && *rub == r0 - 2925, "customs house and size follow the office and its trucks"); Tick(); if (!Count(t1 + 0x680)) { printf("no truck goes\n"); return 1; } ok(Count(t1 + 0x680) == 3 && !Count(t2 + 0x680) && !Count(t3 + 0x680), "one truck goes, the van does not");
    ok(StopAt(t1, 0) == east && StopAt(t1, 1) == hall && StopAt(t1, 2) == office && *(int*)(t1 + 0x698) == 0, "its route"); U8 *o0 = Order(t1, 0), *o1 = Order(t1, 1), *o2 = Order(t1, 2);
    ok(o0[0] && !o0[0xC8] && *(U8**)*(U8**)(o0 + 8) == Resource("vehicles") && **(U8***)(o0 + 0x68) == food && **(U8***)(o0 + 0x98) == c20 && !o1[0] && o1[0xC8] && !o1[0xF0] && o0[0x28] && !o2[0] && !o2[0xC8], "its orders");
    Tick(); Tick(); ok(!Count(t2 + 0x680) && At(east) == 1, "one container, one truck"); Leave(t1); Tick(); ok(!Count(t2 + 0x680), "still when it has left"); ok(Load(t1, east, 1) == 1 && g_ct[0].to == hall, "the order fits the container"); Tick(); ok(g_ct[0].coming == 1 && !Count(t2 + 0x680) && At(east) == 0, "on the way"); Unload(t1, hall); Unpack(hall); Home(t1); Tick(); Tick(); ok(!Count(t1 + 0x680) && g_ct[0].have == 9.75f, "done");
    // reasons for not buying
    *(float*)(Slot(hall) + 8) = 0; g_world[0x13739] = 0; Tick(); ok(At(east) == 0 && g_ct[0].state == CS_CLOSED, "imports stopped"); g_world[0x13739] = 1; g_shut = east; Tick(); ok(At(east) == 0 && g_ct[0].state == CS_CLOSED, "customs house closed by a rule"); g_shut = 0; r0 = *rub; *rub = 100; Tick(); ok(At(east) == 0 && *rub == 100 && g_ct[0].state == CS_MONEY, "no money"); *rub = r0; g_noRoom = 1; Tick(); ok(*rub == r0 && g_ct[0].state == CS_YARD, "no room at the customs house: nothing is paid"); g_noRoom = 0;
    *(float*)(Slot(hall) + 8) = 0; U8* st = *(U8**)(hall + 0x970); SlotPush((SVec*)st, clothes); *(float*)(*(U8**)st + 16 + 8) = 172; Tick(); ok(At(east) == 0 && g_ct[0].state == CS_ROOM, "warehouse full of something else"); *(float*)(*(U8**)st + 16 + 8) = 0; *(float*)(hall + 0x604) = 0.5f; Tick(); ok(At(east) == 0 && g_ct[0].state == CS_BUILDING, "facility not finished"); *(float*)(hall + 0x604) = 1;
    r = LUA("return container_supply{ to = hall, good = 'food', amount = 100, max = 2, size = '_40' }"); Tick(); Tick(); Tick(); ok(r && g_nCt == 1 && At(east) == 2 && g_ct[0].state == CS_LIMIT && g_ct[0].type == c40, "at most two, size as ordered"); ok(!Count(t1 + 0x680) && !Count(t2 + 0x680), "40' do not fit these trucks: nobody goes"); r = LUA("return container_supply{ to = hall, good = 'food', amount = 100, from = 'west', lot = 2 }"); ok(r, "from the west, two at a time"); int w0 = At(west); Tick(); ok(g_ct[0].at == west && At(west) == w0 + 2 && g_ct[0].waiting == w0 + 2, "two at a time, those that stand there count"); Tick(); ok(At(west) == w0 + 4, "and the next two");
    // containers bought by hand and export, only with container_offices(true)
    r = LUA("return container_supply{ to = hall, good = 'food', amount = 0 }"); U8 g[32] = { 0 }; *(U8**)g = clothes; *(float*)(g + 8) = 9.75f; Create(0, east, g, 9.75f, c20); Tick(); ok(!Count(t1 + 0x680), "bought by hand: stays without container_offices"); r = LUA("return container_offices(true)"); Tick(); Tick(); ok(r && Count(t1 + 0x680) == 3 && StopAt(t1, 1) == hall && **(U8***)(Order(t1, 0) + 0x68) == clothes, "with it an office brings it");
    ok(!Count(t2 + 0x680), "the other truck cannot carry the 40' ones"); Serve(office, pack, 1, 0); Serve(office, west, 0, 1); *(U8**)g = food; *(float*)(g + 8) = 9.75f; Create(0, pack, g, 9.75f, c20); Tick(); ok(Count(t2 + 0x680) == 3 && StopAt(t2, 0) == pack && (StopAt(t2, 1) == west || StopAt(t2, 1) == hall), "containers of a loading facility"); Leave(t1); Load(t1, east, 1);
    Cut(g_world + 0x11BB8, hall); Cut(office + 0xD38, eh); Home(t1); Tick(); ok(!Count(t1 + 0x680) && Count(t1 + 0x488) == 1, "facility demolished, it keeps its container"); U8* hall2 = B(BT("container_unpacking", 44, 0), 0); Store(hall2, 0, 350, clothes); Store(hall2, 10, 15, 0); Serve(office, hall2, 0, 1); Home(t1); Tick(); ok(Count(t1 + 0x680) == 2 && StopAt(t1, 0) == hall2 && StopAt(t1, 1) == office && Order(t1, 0)[0xC8], "a truck that came home loaded goes to the next one");
    U8* hall3 = B(BT("container_unpacking", 44, 0), 2000); Store(hall3, 0, 350, food); SlotPush((SVec*)*(U8**)(hall3 + 0x970), clothes); Store(hall3, 10, 4, 0); SlotPush((SVec*)*(U8**)(east + 0x970), clothes); lua_pushlightuserdata(s, hall3); lua_setglobal(s, "hall3"); g_ctAll = 0;
    r = LUA("return container_supply{ to = hall3, good = 'food', amount = 80, from = east } and container_supply{ to = hall3, good = 'clothes', amount = 80, from = east }"); for (int i = 0; i < 8; ++i) Tick(); int f3 = 0; for (int i = 0; i < g_nCtBox; ++i) f3 += g_ctBox[i].to == hall3; ok(r && f3 == 4 && g_ct[1].state == CS_LIMIT, "two goods together: not more than the facility has places");
    int each[2] = { 0 }; for (int i = 0; i < g_nCtBox; ++i) if (g_ctBox[i].to == hall3) ++each[g_ctBox[i].good == clothes]; ok(each[0] == 2 && each[1] == 2, "two goods share the places");
    r = LUA("return container_supply{ to = hall3, good = 'food', amount = 0 }"); for (int i = 0; i < Count(east + 0xC70);) { U8* c = (*(U8***)(east + 0xC70))[i]; if (*(U8**)*(U8**)(c + 0x3B8) == food) { Cut(east + 0xC70, c); Cut(g_world + 0x128C8, c); } else ++i; }
    for (int i = 0; i < 6; ++i) Tick(); each[1] = 0; for (int i = 0; i < g_nCtBox; ++i) each[1] += g_ctBox[i].to == hall3 && g_ctBox[i].good == clothes; ok(r && each[1] == 4, "alone again: all places");
    // orders with the window of an office: ticks and percent
    CtReset(); for (Vec* x = (Vec*)(g_world + 0x128C8); Count(x);) Cut(x, x->a[0]); for (Vec* x = (Vec*)(east + 0xC70); Count(x);) Cut(x, x->a[0]); for (Vec* x = (Vec*)(hall3 + 0xC70); Count(x);) Cut(x, x->a[0]); Cut(g_world + 0x11BB8, office); lua_register(s, "container_orders", l_container_orders); g_ctWin = 1; *usd = *rub = 1e9;
    U8* off2 = B(BT("office", 43, -1), 1500); Serve(off2, east, 1, 0); U8* he = Serve(off2, hall3, 0, 1), *half = *(U8**)(he + 16) + 0xC8; *(float*)(half + 4) = 0.8f; U8* tick = Add(half + 8, 16); *(U8**)tick = food; U8* van2 = V(van, off2); SVec none = { 0 }, shown; U8* buf[8];
    Tick(); Tick(); ok(!g_nCt, "ticks are no order without container_orders"); r = LUA("return container_orders(true)"); ok(r, "container_orders"); Tick(); Tick(); ok(!g_nCt, "no open truck: the office buys nothing");
    ok(CtShown(half, &none, &shown, buf, 8) == 0, "no open truck: the window stays as it is"); U8* open2 = V(flat, off2); ok(CtShown(half, &none, &shown, buf, 8) == 2 && buf[0] == food && buf[1] == clothes && shown.e - shown.b == 16, "with an open truck it offers what comes in containers"); ok(CtShown(*(U8**)(he + 16), &none, &shown, buf, 8) == 0, "not for the other box"); (void)open2; (void)van2;
    Tick(); Tick(); ok(g_nCt == 1 && g_ct[0].office && g_ct[0].to == hall3 && g_ct[0].good == food && g_ct[0].from == east && fabsf(g_ct[0].amount - 0.8f * 175) < 0.01f, "one good ticked: 80 % of the warehouse");
    tick = Add(half + 8, 16); *(U8**)tick = clothes; Tick(); ok(g_nCt == 2 && fabsf(g_ct[0].amount - 70) < 0.01f && fabsf(g_ct[1].amount - 70) < 0.01f, "two goods share it");
    U8* s3 = *(U8**)(hall3 + 0x970); for (int i = 0; i < 2; ++i) { U8* l = Add(s3 + 0x18, 16); *(U8**)l = i ? clothes : food; *(float*)(l + 8) = i ? 0.1f : 0.5f; *(float*)(l + 12) = 1; } Tick(); ok(fabsf(g_ct[0].amount - 70) < 0.01f && fabsf(g_ct[1].amount - 14) < 0.01f, "the limits of the player count: 80 % of 50 % and of 10 %");
    r = LUA("return container_supply{ to = hall3, good = 'clothes', amount = 30 }"); Tick(); ok(g_nCt == 2 && g_ct[1].amount == 30 && !g_ct[1].office, "a script goes first"); r = LUA("return container_supply{ to = hall3, good = 'clothes', amount = 0 }"); Tick(); ok(g_nCt == 2 && g_ct[1].office, "taken back: the ticks count again");
    U8* first = *(U8**)(half + 8); *(U8**)(half + 16) = first; Tick(); ok(g_nCt == 2 && g_ct[0].office && g_ct[1].office && fabsf(g_ct[0].amount - 70) < 0.01f, "nothing ticked: everything that is sold in containers");
    *(float*)(*(U8**)(s3 + 0x18) + 16 + 8) = 0; Tick(); ok(g_nCt == 1 && g_ct[0].good == food, "a limit of 0 % leaves a good out"); *(float*)(*(U8**)(s3 + 0x18) + 16 + 8) = 0.1f;
    U8* lh = *(U8**)(**(U8***)(off2 + 0xD38) + 16); *(U8**)Add(lh + 8, 16) = Resource("steel"); Tick(); ok(g_nCt == 2, "steel ticked at the customs house has nothing to do with containers"); *(U8**)Add(lh + 8, 16) = clothes; Tick(); ok(g_nCt == 1 && g_ct[0].good == clothes, "clothes ticked there: only these"); *(U8**)(lh + 16) = *(U8**)(lh + 8);
    Tick(); for (Vec* x = (Vec*)(g_world + 0x128C8); Count(x);) Cut(x, x->a[0]); for (Vec* x = (Vec*)(east + 0xC70); Count(x);) Cut(x, x->a[0]); s3 = *(U8**)(hall3 + 0x970); float* pl = (float*)(s3 + 0xE0 + 0x8C); float places = *pl; *pl = 1; *(float*)(Slot(hall3) + 8) = 0; *(float*)(Slot(hall3) + 16 + 8) = 4; Tick();
    ok(g_nCt == 2 && g_ct[0].good == clothes && g_ct[0].have == 4 && At(east) == 1 && g_ctBox[0].good == food, "one place left: the good that is shortest gets it"); *pl = places;
    half[0] = 0; Tick(); ok(g_nCt == 0, "box \"Unload\" off: no order"); half[0] = 1; Tick(); ok(g_nCt == 2, "on again");
    *(int*)(*(U8**)(east + B_TYPE) + 0x36C) = 31; Tick(); ok(g_nCt == 0, "nothing is bought at an air customs beyond the map"); *(int*)(*(U8**)(east + B_TYPE) + 0x36C) = 0;
    CtReset(); ok(!g_nCt && !g_ctAll && !g_ctTicks, "reset"); if (bad) printf("containers: %d of %d FAILED\n", bad, n); else printf("containers: all %d checks passed\n", n); return bad != 0;
}
