// kits.c - construction kits: buildings that need a certain vehicle on their site (included by part_b.c, 0.18.0)
// A kit is an ordinary vehicle type of a mod: speed 0 and the skill of a crane, so the game handles it like a tower crane. It is bought at the
// customs house, stored where vehicles are stored, and a construction office carries it to a site with one of its open trucks. All of that is the game; without
// the plugin or the mod a save stays usable. construction_kit{ type =, vehicle =, count =, fetch = } adds:
//   exe+0x1719A0(world, site, t, -)   work on a site: none until the kits stand there. The factor of construction_speed is 0 for this call, material stays.
//   exe+0x167C40(world, plan, site, machine, -, -)     would this machine help on this site? Plan: +0x00 site, +0x10 machine, +0x18 truck for it, +0x28 kind (4 = crane
//                                          that cannot drive), +0x2C value. While kits are missing only they get a plan, and always; kits get none for other sites.
//   exe+0x169440(world, plan, office)                  sends it: not more kits than needed
//   exe+0x16A5D0(world, vehicle, site, phase)          does this machine fit? Decides which places are taken and which machine goes home
//   exe+0x165D40(world, site, a, b, c, type, vehicle)  the same for older saves without that setting (exe+0x15E370, 0x16EAF0): does this site need such a machine?
//   getting kits out of a storage: the kit changes its owner. A machine of an office that stands at a building without work is fetched by a truck of the
//                                          office, straight to the site if it still waits. The game does that by itself.
//   exe+0x3FFA60(world, vehicle, 0, 0, 0, 0, 0)        the kits are gone when the building is finished (removed like vehicles of a missing mod when a save is loaded)
// Site: +0x604 progress, +0xC70 vector of the vehicles on it, +0x880 vector of its offices,
//   +0x610 vector of its phases (0x21B8 bytes, +0x20B0 places for machines), +0x634 phase now.
// Vehicle: +0x488 vector of what it carries, +0x4A0 its carrier, +0x4F0 building it is in, +0x50C 8 = machine for a site, +0x680 vector of its route.
#define KT_MAX 32
#ifndef KIT_TEST
#define KIT_PUSH(vec, p) ((void (*)(void*, void*, KIT_MORE))(g_exe + 0x54960))(vec, p, KIT_0)                                                        // the game's own push_back for pointers
#define KIT_CARRY(truck, kit) (((unsigned long long (*)(void*, void*, void*, void*, KIT_MORE))(g_exe + 0x401750))(0, truck, kit, 0, KIT_0) & 0xFF)      // types: does it fit? The offices ask the same
#define KIT_GONE(w, v) ((void (*)(void*, void*, char, char, char, char, float, KIT_MORE))(g_exe + 0x3FFA60))(w, v, 0, 0, 0, 0, 0, KIT_0)
#endif
typedef struct { char type[96], veh[96]; int n, fetch; } Kit;                               // fetch: 0 no, 1 storages, 2 customs houses too
static Kit g_kit[KT_MAX]; static int g_nKit, g_kitOk; static unsigned char* g_kitUsed[64]; static int g_nKitUsed;
// The functions of the game know each other: exe+0x1719A0 has 4 parameters, but writes to the place of a 5th on the stack of its caller (+0x240 from its rbp). The
// game leaves room there. A detour has to do that too, otherwise its own variables are overwritten (seen: one byte of a pointer). So every call into the game
// from here passes four more zeros.
#define KIT_MORE long long, long long, long long, long long
#define KIT_0 0LL, 0LL, 0LL, 0LL
typedef void (*t_KitWork)(void*, unsigned char*, float, char, KIT_MORE); static t_KitWork g_origKitWork;
typedef unsigned char* (*t_KitPlan)(void*, unsigned char*, unsigned char*, unsigned char*, char, char, KIT_MORE); static t_KitPlan g_origKitPlan;
typedef unsigned long long (*t_KitGo)(void*, unsigned char**, unsigned char*, KIT_MORE); static t_KitGo g_origKitGo;
typedef int (*t_KitAsk)(void*, unsigned char*, float*, float*, float*, unsigned char*, unsigned char*, KIT_MORE); static t_KitAsk g_origKitAsk;
typedef unsigned long long (*t_KitFit)(void*, unsigned char*, unsigned char*, int, KIT_MORE); static t_KitFit g_origKitFit;
#define KT_EACH(v, at) for (unsigned char** v = *(unsigned char***)(at), **v##e = *(unsigned char***)((at) + 8); v && v < v##e; ++v)
static int KitName(const char* part, const unsigned char* name) { return part[0] == '=' ? !strcmp((const char*)name, part + 1) : strstr((const char*)name, part) != 0; }
static Kit* KitOf(unsigned char* b)                                    // 0 = this building needs none
{ unsigned char* t = b ? *(unsigned char**)(b + B_TYPE) : 0; if (t) for (int i = 0; i < g_nKit; ++i) if (KitName(g_kit[i].type, t)) return &g_kit[i]; return 0; }
static int KitIs(const Kit* k, unsigned char* v) { unsigned char* t = v ? *(unsigned char**)(v + 0x1748) : 0; return t && KitName(k->veh, t); }
static int KitType(const unsigned char* t) { for (int i = 0; i < g_nKit; ++i) if (t && KitName(g_kit[i].veh, t)) return 1; return 0; }
static int KitAny(unsigned char* v) { return v && KitType(*(unsigned char**)(v + 0x1748)); }
static Kit* KitSite(unsigned char* b) { return g_nKit && b && *(float*)(b + 0x604) < 1 ? KitOf(b) : 0; }                                    // 0 = finished or needs none; sites paid with money need them too
static int KitsThere(const Kit* k, unsigned char* b) { int n = 0; KT_EACH(v, b + 0xC70) n += *v && *(unsigned char**)(*v + 0x4F0) == b && KitIs(k, *v); return n; }
static int KitTo(unsigned char* v, unsigned char* b)                   // on the way there; on a truck it goes where the truck goes
{
    unsigned char* by = *(unsigned char**)(v + 0x4A0); if (*(int*)(v + 0x50C) != 8) return 0; if (!by) by = v;
    KT_EACH(r, by + 0x680) if (*r == b) return 1;
    return 0;
}
static int KitsComing(const Kit* k, unsigned char* b)
{ int n = 0; KT_EACH(o, b + 0x880) if (*o) KT_EACH(v, *o + 0xC70) n += *v && *(unsigned char**)(*v + 0x4F0) != b && KitIs(k, *v) && KitTo(*v, b); return n; }
static void KitWorkDetour(void* w, unsigned char* b, float t, char x)
{
    Kit* k = KitSite(b); if (!k) { g_origKitWork(w, b, t, x, KIT_0); return; }
#ifdef KIT_LOG
    { static DWORD t0; if (GetTickCount() - t0 > 5000) { t0 = GetTickCount(); LOG("kits: work on %s, thread %d", (char*)*(unsigned char**)(b + B_TYPE), GetCurrentThreadId() == g_gameTid); } }
#endif
    if (KitsThere(k, b) < k->n) { float f = g_use->site; g_use->site = 0; g_origKitWork(w, b, t, x, KIT_0); g_use->site = f; return; }
    unsigned char* kit[20]; int n = 0; KT_EACH(v, b + 0xC70) if (n < k->n && KitIs(k, *v)) kit[n++] = *v;                 // before: the old offices take them home in this very call
    g_origKitWork(w, b, t, x, KIT_0); if (*(float*)(b + 0x604) < 1) return;
    for (int i = 0; i < n && g_nKitUsed < 64; ++i) g_kitUsed[g_nKitUsed++] = kit[i];
}
// what an office may do with a vehicle v on the site b: 0 = nothing, 1 = as the game likes, 2 = a kit that is missing
static int KitMay(unsigned char* v, unsigned char* b)
{
    Kit* k = KitSite(b); int here = *(unsigned char**)(v + 0x4F0) == b, there = k ? KitsThere(k, b) : 0;
    if (!k || there >= k->n) return !KitAny(v) || (k && here);
    return !KitIs(k, v) ? 0 : here || KitTo(v, b) ? 1 : there + KitsComing(k, b) < k->n ? 2 : 0;
}
static unsigned long long KitFitDetour(void* w, unsigned char* v, unsigned char* b, int phase)
{
    int may = g_nKit && v && b ? KitMay(v, b) : 1, r = may == 1 && !(KitSite(b) && KitAny(v)) ? (int)(g_origKitFit(w, v, b, phase, KIT_0) & 0xFF) : may != 0;
#ifdef KIT_LOG
    if (g_nKit && KitSite(b)) { static int nl; static unsigned char* lv; static int lr; if ((v != lv || r != lr) && nl++ < 300) LOG("kits: %s fits %s: %d", (char*)*(unsigned char**)(v + 0x1748), TName(TypeOf(b)), r); lv = v; lr = r; }
#endif
    return r;
}
static unsigned char* KitPlanDetour(void* w, unsigned char* p, unsigned char* b, unsigned char* v, char x, char y)
{
    unsigned char* r = g_origKitPlan(w, p, b, v, x, y, KIT_0); int may = g_nKit && b && v ? KitMay(v, b) : 1; if (may == 1) return r;
    if (!may) { memset(p, 0, 48); *(float*)(p + 48) = 1; *(int*)(p + 56) = 0; p[60] = 0; return r; }                // the plan the game makes when a machine does not fit
    if (*(int*)(b + 0x634) < 0) return r;
    *(unsigned char**)p = b; *(unsigned char**)(p + 16) = v; if (!*(int*)(p + 40)) *(int*)(p + 40) = 4; if (*(float*)(p + 44) < 1) *(float*)(p + 44) = 1; return r;
}
static unsigned long long KitGoDetour(void* w, unsigned char** p, unsigned char* office)                                        // several plans may be made before the first one is carried out
{ unsigned char* t = g_nKit && p && p[0] && p[2] ? *(unsigned char**)(p[2] + 0x1748) : 0; return t && *(int*)(t + 0x8650) == 0x14 && !KitMay(p[2], p[0]) ? 0 : g_origKitGo(w, p, office, KIT_0); }
static int KitAskDetour(void* w, unsigned char* b, float* a, float* c, float* d, unsigned char* type, unsigned char* v)
{
    int r = g_origKitAsk(w, b, a, c, d, type, v, KIT_0); if (!g_nKit || !type || !b) return r;
    Kit* k = KitSite(b); int kit = KitType(type);
#ifdef KIT_LOG
    if (k || kit) { static int nl; if (nl++ < 400) LOG("kits: ask %s for %s: game %d, %d there, %d coming", (char*)type, TName(TypeOf(b)), r, k ? KitsThere(k, b) : -1, k ? KitsComing(k, b) : -1); }
#endif
    if (!k || KitsThere(k, b) >= k->n) return kit ? 0 : r;
    if (!KitName(k->veh, type) || *(int*)(b + 0x634) < 0 || k->n - KitsThere(k, b) - KitsComing(k, b) <= 0) return 0;
    if (a) *a = 1; if (c) *c = 0; if (d) *d = 0; return 1;                 // needed and there: the site with the lowest c / a - d comes first
}
// A site waits for kits and none of its offices has one to spare: the nearest one in a storage goes to an office that has a truck and a free place.
static int KitBusy(unsigned char* v)                                   // on an unfinished site or on the way to one
{
    unsigned char* at = *(unsigned char**)(v + 0x4F0), *by = *(unsigned char**)(v + 0x4A0); if (at) return *(float*)(at + 0x604) < 1;
    if (by) KT_EACH(r, by + 0x680) if (*r && *(float*)(*r + 0x604) < 1) return 1;
    return 0;
}
// can this office fetch a kit of type kt? 1 = yes, 2 = yes, but all its places are taken (type +0x1148: places, 32 bytes each), -1 = no open truck, -2 = the open trucks are too small
static int KitTruck(unsigned char* o, unsigned char* kt)
{
    unsigned char *t = *(unsigned char**)(o + B_TYPE), **p; int r = -1; if (!t || *(int*)(t + 0x368) != 12) return -1; p = (unsigned char**)(t + 0x1148);
    KT_EACH(v, o + 0xC70) { unsigned char* y = *v ? *(unsigned char**)(*v + 0x1748) : 0; if (!y || *(int*)(y + 0x8650) != 1 || !(*(float*)(y + 0x8674) > 0)) continue; r = -2; if (!KIT_CARRY(y, kt)) continue;
        return *(unsigned char***)(o + 0xC78) - *(unsigned char***)(o + 0xC70) >= (p[1] - p[0]) / 32 ? 2 : 1; }
    return r;
}
static unsigned char* KitStored(const Kit* k, unsigned char* v)          // a kit that may be taken: the building it stands in, which also owns it
{
    unsigned char* at = v ? *(unsigned char**)(v + 0x4F0) : 0, *t = at && at == *(unsigned char**)(v + 0x4F8) ? *(unsigned char**)(at + B_TYPE) : 0;
    return !t || !KitIs(k, v) || *(int*)(t + 0x368) == 12 || (*(int*)(t + 0x368) == 20 && k->fetch < 2) || *(float*)(at + 0x604) < 1 ? 0 : at;
}
static void KitFetch(void)
{
    static DWORD last; unsigned char *w = World(), **b, *res[128]; if (!g_nKit || !w[0x1450D] || GetTickCount() - last < 2000) return; last = GetTickCount();      // the old offices fetch nothing
    int n = Buildings(&b), nres = 0;
    for (int i = 0; i < n; ++i) {
        unsigned char* s = b[i]; Kit* k = *(int*)(s + 0x634) >= 0 ? KitSite(s) : 0; if (!k || !k->fetch) continue;
        int want = k->n - KitsThere(k, s) - KitsComing(k, s);
        KT_EACH(o, s + 0x880) if (*o) KT_EACH(v, *o + 0xC70) if (want > 0 && *v && KitIs(k, *v) && !KitBusy(*v)) {
            int j = 0; while (j < nres && res[j] != *v) ++j; if (j == nres && nres < 128) { res[nres++] = *v; --want; } }
        for (; want > 0; --want) {
            unsigned char *kit = 0, *off = 0; float best = 0;
            KT_EACH(v, w + 0x128C8) { float x, z, x2, z2; unsigned char* at = KitStored(k, *v); if (!at || !Pos(at, &x2, &z2)) continue;
                KT_EACH(o, s + 0x880) { int may = *o ? KitTruck(*o, *(unsigned char**)(*v + 0x1748)) : 0; if (may <= 0 || !Pos(*o, &x, &z)) continue;
                    float q = (x - x2) * (x - x2) + (z - z2) * (z - z2) + (may == 2 ? 1e12f : 0); if (!kit || q < best) { kit = *v; off = *o; best = q; } } }   // an office with a free place first
            if (!kit) break;
            *(unsigned char**)(kit + 0x4F8) = off; KIT_PUSH(off + 0xC70, &kit); *(int*)(kit + 0x50C) = 8;
            if (nres < 128) res[nres++] = kit;
#ifdef KIT_LOG
            LOG("kits: one fetched from %s for %s, %.0f m", TName(TypeOf(*(unsigned char**)(kit + 0x4F0))), TName(TypeOf(s)), sqrt(best));
#endif
        }
    }
}
// why a site has no kit yet: 0 = all there or on the way
static const char* KitWhy(const Kit* k, unsigned char* s)
{
    unsigned char* w = World(); int offices = 0, stored = 0, truck = -1; if (KitsThere(k, s) + KitsComing(k, s) >= k->n) return 0;
    if (!w[0x1450D]) return "old_offices"; if (!k->fetch) return "by_hand";
    KT_EACH(o, s + 0x880) if (*o) { ++offices; KT_EACH(v, *o + 0xC70) if (*v && KitIs(k, *v) && !KitBusy(*v)) return "waiting"; } if (!offices) return "no_office";
    KT_EACH(v, w + 0x128C8) if (KitStored(k, *v)) { ++stored; KT_EACH(o, s + 0x880) { int t = *o ? KitTruck(*o, *(unsigned char**)(*v + 0x1748)) : -1; if (t > 0) return "waiting"; if (t < truck) truck = t; } }
    return !stored ? "no_kit" : truck == -2 ? "truck_too_small" : "no_truck";
}
static void KitTick(void)                                              // outside of the game's own loops
{
    KitFetch(); if (!g_nKitUsed) return; unsigned char* w = World();
    for (int i = 0; i < g_nKitUsed; ++i) { int there = 0; KT_EACH(v, w + 0x128C8) if (*v == g_kitUsed[i]) { there = 1; break; }
        if (there && KitAny(g_kitUsed[i])) KIT_GONE(w, g_kitUsed[i]); }
    g_nKitUsed = 0;
}
// construction_kit{ type =, vehicle =, count =, fetch = } -> true, or nil and the reason. Not saved, scripts call it again on loading. count = 0 takes it back.
static int l_construction_kit(lua_State* s)
{
    luaL_checktype(s, 1, LUA_TTABLE); Kit q; memset(&q, 0, sizeof q); lua_getfield(s, 1, "type"); lua_getfield(s, 1, "vehicle"); lua_getfield(s, 1, "count");
    lua_getfield(s, 1, "fetch"); const char* f = lua_type(s, -1) == LUA_TSTRING ? lua_tostring(s, -1) : 0; if (f && strcmp(f, "customs")) return luaL_error(s, "construction_kit: fetch = true, false or \"customs\" expected");
    q.fetch = f ? 2 : lua_isnil(s, -1) || lua_toboolean(s, -1); lua_pop(s, 1);
    const char *t = lua_tostring(s, -3), *v = lua_tostring(s, -2); lua_Integer n = lua_isnil(s, -1) ? 1 : luaL_checkinteger(s, -1);
    if (!t || !t[0] || !strcmp(t, "=") || strlen(t) > 95) return luaL_error(s, "construction_kit: type = part of the name of a building type expected");
    if (n < 0 || n > 20) return luaL_error(s, "construction_kit: count = 0 to 20 expected");
    if (n && (!v || !v[0] || !strcmp(v, "=") || strlen(v) > 95)) return luaL_error(s, "construction_kit: vehicle = part of the name of a vehicle type expected");
    if (!g_kitOk) { lua_pushnil(s); lua_pushstring(s, "not available in this version of the game"); return 2; }
    int i = 0; while (i < g_nKit && strcmp(g_kit[i].type, t)) ++i;
    if (!n) { if (i < g_nKit) { memmove(g_kit + i, g_kit + i + 1, (g_nKit - i - 1) * sizeof *g_kit); --g_nKit; } lua_pushboolean(s, 1); return 1; }
    if (i == KT_MAX) { lua_pushnil(s); lua_pushstring(s, "at most 32 building types"); return 2; }
    strcpy(q.type, t); strcpy(q.veh, v); q.n = (int)n; unsigned char* b; int nv = VehSync() ? VehList(&b) : 0, hit = 0; for (int j = 0; j < nv; ++j) if (KitName(q.veh, b + (size_t)j * VT_SIZE)) { hit = 1; break; }
    if (!hit) { lua_pushnil(s); lua_pushstring(s, "no such vehicle type"); return 2; }                // otherwise the sites would wait for ever
    g_kit[i] = q; if (i == g_nKit) ++g_nKit; lua_pushboolean(s, 1); return 1;
}
// construction_kits(building) -> { need =, there =, coming =, vehicle = }, nil if the building needs none or is finished
static int l_construction_kits(lua_State* s)
{
    unsigned char* b = ToB(s, 1); Kit* k = KitSite(b); if (!k) { lua_pushnil(s); return 1; }
    lua_newtable(s); lua_pushinteger(s, k->n); lua_setfield(s, -2, "need"); lua_pushinteger(s, KitsThere(k, b)); lua_setfield(s, -2, "there");
    lua_pushinteger(s, KitsComing(k, b)); lua_setfield(s, -2, "coming"); lua_pushstring(s, k->veh); lua_setfield(s, -2, "vehicle");
    const char* why = KitWhy(k, b); if (why) { lua_pushstring(s, why); lua_setfield(s, -2, "why"); } return 1;
}
static void KitInstall(void)
{
    static const unsigned char sWork[20] = { 0x48,0x8B,0xC4, 0x44,0x88,0x48,0x20, 0xF3,0x0F,0x11,0x50,0x18, 0x48,0x89,0x50,0x10, 0x48,0x89,0x48,0x08 },
        sPlan[18] = { 0x48,0x8B,0xC4, 0x4C,0x89,0x48,0x20, 0x55, 0x56, 0x57, 0x41,0x54, 0x41,0x55, 0x41,0x56, 0x41,0x57 }, sGone[15] = { 0x48,0x8B,0xC4, 0x44,0x88,0x48,0x20, 0x44,0x88,0x40,0x18, 0x48,0x89,0x48,0x08 },
        sAsk[21] = { 0x4C,0x89,0x4C,0x24,0x20, 0x4C,0x89,0x44,0x24,0x18, 0x48,0x89,0x54,0x24,0x10, 0x53, 0x55, 0x41,0x54, 0x41,0x55 },
        sGo[20] = { 0x48,0x8B,0xC4, 0x41,0x56, 0x48,0x81,0xEC,0x80,0x00,0x00,0x00, 0x48,0xC7,0x40,0xA8,0xFE,0xFF,0xFF,0xFF },
        sFit[15] = { 0x40,0x56, 0x48,0x83,0xEC,0x20, 0x49,0x8B,0xF0, 0x4C,0x8B,0xC1, 0x48,0x85,0xF6 },
        sCarry[14] = { 0x48,0x8B,0xC4, 0x55, 0x57, 0x41,0x54, 0x41,0x56, 0x41,0x57, 0x48,0x8D,0x68 }, sPush[14] = { 0x48,0x89,0x5C,0x24,0x08, 0x57, 0x48,0x83,0xEC,0x20, 0x48,0x8B,0x41,0x08 };
    g_kitOk = g_use && g_gv[GV_SITE].ok && GvSig(0x3FFA60, sGone, 15) && GvSig(0x1719A0, sWork, 20) && GvSig(0x167C40, sPlan, 18) && GvSig(0x169440, sGo, sizeof sGo) && GvSig(0x165D40, sAsk, 21) && GvSig(0x16A5D0, sFit, 15) && GvSig(0x54960, sPush, 14) && GvSig(0x401750, sCarry, 14)
        && H->installInlineHook(g_exe + 0x1719A0, (void*)KitWorkDetour, (void**)&g_origKitWork, sWork, sizeof sWork, "lua work on a site")
        && H->installInlineHook(g_exe + 0x167C40, (void*)KitPlanDetour, (void**)&g_origKitPlan, sPlan, sizeof sPlan, "lua machine plan for a site")
        && H->installInlineHook(g_exe + 0x169440, (void*)KitGoDetour, (void**)&g_origKitGo, sGo, sizeof sGo, "lua machine sent to a site")
        && H->installInlineHook(g_exe + 0x16A5D0, (void*)KitFitDetour, (void**)&g_origKitFit, sFit, sizeof sFit, "lua machine fits a site")
        && H->installInlineHook(g_exe + 0x165D40, (void*)KitAskDetour, (void**)&g_origKitAsk, sAsk, sizeof sAsk, "lua machine for a site");
    LOG("construction kits: %s", g_kitOk ? "available" : "NOT available");
}
