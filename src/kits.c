// kits.c - construction kits: buildings that need a certain vehicle on their site (included by part_b.c, 0.18.0)
// A kit is an ordinary vehicle type of a mod: speed 0 and the skills of a crane and an excavator, so the game handles it like a tower crane. It is bought at the
// customs house, stored where vehicles are stored, and a construction office carries it to a site with one of its open trucks. All of that is the game; without
// the plugin or the mod a save stays usable. construction_kit{ type =, vehicle =, count =, fetch = } adds:
//   exe+0x1719A0(world, site, t, -)   work on a site: none until the kits stand there. The factor of construction_speed is 0 for this call, material stays.
//   exe+0x10A860(m, plan of the site, vehicles, ...)   machines the offices of a group send together: only the kits that are missing, other machines
//                                          afterwards; no kits to other sites. A kit gets a place even if all places for machines are taken.
//   exe+0x165D40(world, site, a, b, c, type, vehicle)  the same for a single vehicle of an office (exe+0x16EAF0): does this site need such a machine?
//   getting kits out of a storage: the kit changes its owner. A machine of an office that stands at a building without work is fetched by a truck of the
//                                          office, the game does that by itself.
//   exe+0x3FFA60(world, vehicle, 0, 0, 0, 0, 0)        the kits are gone when the building is finished (removed like vehicles of a missing mod when a save is loaded)
// Site: +0x604 progress, +0x608 and +0x609 paid with rubles or dollars, +0xC70 vector of the vehicles on it, +0x880 vector of its offices,
//   +0x610 vector of its phases (0x21B8 bytes, +0x20B0 places for machines), +0x634 phase now.
// Vehicle: +0x488 vector of what it carries, +0x4A0 its carrier, +0x4F0 building it is in, +0x50C 8 = machine for a site, +0x680 vector of its route.
#define KT_MAX 32
typedef struct { char type[96], veh[96]; int n, fetch; } Kit;                               // fetch: 0 no, 1 storages, 2 customs houses too
static Kit g_kit[KT_MAX]; static int g_nKit, g_kitOk; static unsigned char* g_kitUsed[64]; static int g_nKitUsed;
typedef void (*t_KitWork)(void*, unsigned char*, float, char); static t_KitWork g_origKitWork;
typedef float (*t_KitPlan)(void*, unsigned char**, unsigned char*, char, char*, char*, void*); static t_KitPlan g_origKitPlan;
typedef int (*t_KitAsk)(void*, unsigned char*, float*, float*, float*, unsigned char*, unsigned char*); static t_KitAsk g_origKitAsk;
#define KT_EACH(v, at) for (unsigned char** v = *(unsigned char***)(at), **v##e = *(unsigned char***)((at) + 8); v && v < v##e; ++v)
static int KitName(const char* part, const unsigned char* name) { return part[0] == '=' ? !strcmp((const char*)name, part + 1) : strstr((const char*)name, part) != 0; }
static Kit* KitOf(unsigned char* b)                                    // 0 = this building needs none
{ unsigned char* t = b ? *(unsigned char**)(b + B_TYPE) : 0; if (t) for (int i = 0; i < g_nKit; ++i) if (KitName(g_kit[i].type, t)) return &g_kit[i]; return 0; }
static int KitIs(const Kit* k, unsigned char* v) { unsigned char* t = v ? *(unsigned char**)(v + 0x1748) : 0; return t && KitName(k->veh, t); }
static int KitType(const unsigned char* t) { for (int i = 0; i < g_nKit; ++i) if (t && KitName(g_kit[i].veh, t)) return 1; return 0; }
static int KitAny(unsigned char* v) { return v && KitType(*(unsigned char**)(v + 0x1748)); }
static Kit* KitSite(unsigned char* b) { return g_nKit && b && *(float*)(b + 0x604) < 1 && !b[0x608] && !b[0x609] ? KitOf(b) : 0; }          // not finished, not paid with money
static int KitsThere(const Kit* k, unsigned char* b) { int n = 0; KT_EACH(v, b + 0xC70) n += *v && *(unsigned char**)(*v + 0x4F0) == b && KitIs(k, *v); return n; }
static int KitsComing(const Kit* k, unsigned char* b)
{
    int n = 0;
    KT_EACH(o, b + 0x880) if (*o) KT_EACH(v, *o + 0xC70) {
        if (!*v || *(unsigned char**)(*v + 0x4F0) == b || *(int*)(*v + 0x50C) != 8 || !KitIs(k, *v)) continue;
        unsigned char* by = *(unsigned char**)(*v + 0x4A0); if (!by) by = *v;                       // on a truck: where the truck goes
        KT_EACH(r, by + 0x680) if (*r == b) { ++n; break; } }
    return n;
}
static void KitWorkDetour(void* w, unsigned char* b, float t, char x)
{
    Kit* k = KitSite(b); if (!k) { g_origKitWork(w, b, t, x); return; }
#ifdef KIT_LOG
    { static DWORD t0; if (GetTickCount() - t0 > 5000) { t0 = GetTickCount(); LOG("kits: work on %s, thread %d", (char*)*(unsigned char**)(b + B_TYPE), GetCurrentThreadId() == g_gameTid); } }
#endif
    if (KitsThere(k, b) < k->n) { float f = g_use->site; g_use->site = 0; g_origKitWork(w, b, t, x); g_use->site = f; return; }
    g_origKitWork(w, b, t, x);
    if (*(float*)(b + 0x604) < 1) return;
    int n = 0; KT_EACH(v, b + 0xC70) if (n < k->n && KitIs(k, *v) && g_nKitUsed < 64) { g_kitUsed[g_nKitUsed++] = *v; ++n; }
}
static float KitPlanDetour(void* m, unsigned char** plan, unsigned char* veh, char ready, char* p5, char* p6, void* out)
{
    unsigned char **a = g_nKit ? *(unsigned char***)(veh + 0x20) : 0, **e = *(unsigned char***)(veh + 0x28), **x = a;
    if (!a || a >= e || !plan) return g_origKitPlan(m, plan, veh, ready, p5, p6, out);
    Kit* k = KitSite(plan[0]); int want = k ? k->n - KitsThere(k, plan[0]) - KitsComing(k, plan[0]) : 0, wait = k && KitsThere(k, plan[0]) < k->n;
    for (unsigned char** p = a; p < e; ++p) if (wait ? KitIs(k, *p) && x - a < want : !KitAny(*p)) { unsigned char* s = *p; *p = *x; *x++ = s; }
#ifdef KIT_LOG
    if (k) LOG("kits: plan for %s: %d machines, %d there, %d wanted, %d left, ready %d, thread %d", (char*)*(unsigned char**)(plan[0] + B_TYPE), (int)(e - a), KitsThere(k, plan[0]), want, (int)(x - a), ready, GetCurrentThreadId() == g_gameTid);
#endif
    int ph = *(int*)(plan + 1), dummy = 0, *room = k && ph >= 0 ? (int*)(*(unsigned char**)(plan[0] + 0x610) + ph * 0x21B8 + 0x20B0) : &dummy, was = *room, need = *(int*)(plan + 3) + want;
    if (want > 0 && was < need) *room = need;
    *(unsigned char***)(veh + 0x28) = x; float r = g_origKitPlan(m, plan, veh, ready, p5, p6, out); *(unsigned char***)(veh + 0x28) = e; *room = was; return r;
}
static int KitAskDetour(void* w, unsigned char* b, float* a, float* c, float* d, unsigned char* type, unsigned char* v)
{
    int r = g_origKitAsk(w, b, a, c, d, type, v); if (!g_nKit || !type || !b) return r;
    Kit* k = KitSite(b); int kit = KitType(type); if (!k || KitsThere(k, b) >= k->n) return kit ? 0 : r;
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
static int KitTruck(unsigned char* o)                                  // open truck and a free place (type +0x1148: places, 32 bytes each)
{
    unsigned char *t = *(unsigned char**)(o + B_TYPE), **p; if (!t || *(int*)(t + 0x368) != 12) return 0; p = (unsigned char**)(t + 0x1148);
    if (*(unsigned char***)(o + 0xC78) - *(unsigned char***)(o + 0xC70) >= (p[1] - p[0]) / 32) return 0;
    KT_EACH(v, o + 0xC70) { unsigned char* y = *v ? *(unsigned char**)(*v + 0x1748) : 0; if (y && *(int*)(y + 0x8650) == 1 && *(float*)(y + 0x8674) > 0) return 1; }
    return 0;
}
static void KitFetch(void)
{
    static DWORD last; if (!g_nKit || GetTickCount() - last < 2000) return; last = GetTickCount();
    unsigned char **b, *res[128], *w = World(); int n = Buildings(&b), nres = 0;
    for (int i = 0; i < n; ++i) {
        unsigned char* s = b[i]; Kit* k = *(int*)(s + 0x634) >= 0 ? KitSite(s) : 0; if (!k || !k->fetch) continue;
        int want = k->n - KitsThere(k, s) - KitsComing(k, s);
        KT_EACH(o, s + 0x880) if (*o) KT_EACH(v, *o + 0xC70) if (want > 0 && *v && KitIs(k, *v) && !KitBusy(*v)) {
            int j = 0; while (j < nres && res[j] != *v) ++j; if (j == nres && nres < 128) { res[nres++] = *v; --want; } }
        for (; want > 0; --want) {
            unsigned char *kit = 0, *off = 0; float best = 0;
            KT_EACH(o, s + 0x880) { float x, z, x2, z2; if (!*o || !KitTruck(*o) || !Pos(*o, &x, &z)) continue;
                KT_EACH(v, w + 0x128C8) { unsigned char* at = *v ? *(unsigned char**)(*v + 0x4F0) : 0, *t = at && at == *(unsigned char**)(*v + 0x4F8) ? *(unsigned char**)(at + B_TYPE) : 0;
                    if (!t || !KitIs(k, *v) || *(int*)(t + 0x368) == 12 || (*(int*)(t + 0x368) == 20 && k->fetch < 2) || *(float*)(at + 0x604) < 1 || !Pos(at, &x2, &z2)) continue;
                    float q = (x - x2) * (x - x2) + (z - z2) * (z - z2); if (!kit || q < best) { kit = *v; off = *o; best = q; } } }
            if (!kit) break;
            *(unsigned char**)(kit + 0x4F8) = off; ((void (*)(void*, void*))(g_exe + 0x54960))(off + 0xC70, &kit); *(int*)(kit + 0x50C) = 8;
            if (nres < 128) res[nres++] = kit;
#ifdef KIT_LOG
            LOG("kits: one fetched from %s for %s, %.0f m", TName(TypeOf(*(unsigned char**)(kit + 0x4F0))), TName(TypeOf(s)), sqrt(best));
#endif
        }
    }
}
static void KitTick(void)                                              // outside of the game's own loops
{
    KitFetch(); if (!g_nKitUsed) return; unsigned char* w = World();
    for (int i = 0; i < g_nKitUsed; ++i) { int there = 0; KT_EACH(v, w + 0x128C8) if (*v == g_kitUsed[i]) { there = 1; break; }
        if (there && KitAny(g_kitUsed[i])) ((void (*)(void*, void*, char, char, char, char, float))(g_exe + 0x3FFA60))(w, g_kitUsed[i], 0, 0, 0, 0, 0); }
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
    lua_pushinteger(s, KitsComing(k, b)); lua_setfield(s, -2, "coming"); lua_pushstring(s, k->veh); lua_setfield(s, -2, "vehicle"); return 1;
}
static void KitInstall(void)
{
    static const unsigned char sWork[20] = { 0x48,0x8B,0xC4, 0x44,0x88,0x48,0x20, 0xF3,0x0F,0x11,0x50,0x18, 0x48,0x89,0x50,0x10, 0x48,0x89,0x48,0x08 },
        sPlan[20] = { 0x48,0x8B,0xC4, 0x48,0x89,0x50,0x10, 0x48,0x89,0x48,0x08, 0x41,0x56, 0x48,0x81,0xEC,0x10,0x01,0x00,0x00 }, sGone[15] = { 0x48,0x8B,0xC4, 0x44,0x88,0x48,0x20, 0x44,0x88,0x40,0x18, 0x48,0x89,0x48,0x08 },
        sAsk[21] = { 0x4C,0x89,0x4C,0x24,0x20, 0x4C,0x89,0x44,0x24,0x18, 0x48,0x89,0x54,0x24,0x10, 0x53, 0x55, 0x41,0x54, 0x41,0x55 },
        sPush[14] = { 0x48,0x89,0x5C,0x24,0x08, 0x57, 0x48,0x83,0xEC,0x20, 0x48,0x8B,0x41,0x08 };
    g_kitOk = g_use && g_gv[GV_SITE].ok && GvSig(0x3FFA60, sGone, 15) && GvSig(0x1719A0, sWork, 20) && GvSig(0x10A860, sPlan, 20) && GvSig(0x165D40, sAsk, 21) && GvSig(0x54960, sPush, 14)
        && H->installInlineHook(g_exe + 0x1719A0, (void*)KitWorkDetour, (void**)&g_origKitWork, sWork, sizeof sWork, "lua work on a site")
        && H->installInlineHook(g_exe + 0x10A860, (void*)KitPlanDetour, (void**)&g_origKitPlan, sPlan, sizeof sPlan, "lua machines for a site")
        && H->installInlineHook(g_exe + 0x165D40, (void*)KitAskDetour, (void**)&g_origKitAsk, sAsk, sizeof sAsk, "lua machine for a site");
    LOG("construction kits: %s", g_kitOk ? "available" : "NOT available");
}
