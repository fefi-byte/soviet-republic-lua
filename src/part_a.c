// wrsrlua.c - Lua scripting for Workers & Resources: Soviet Republic 1.2.0.9 (TesmioLoader plugin "lua").
//
// Layers: Lua scripts (plugins\lua\*.lua) -> the API below -> this C core (hooks, rule tables,
// guarded memory access, save/load) -> the game.
//
// * The Lua state lives on the game thread: Lua runs inside the world tick post-hook. The game
//   calls the tick in every frame, also while it is paused, but not while it loads or saves.
// * Lua never runs per building or per tick. Scripts register RULES; the core turns them into
//   one cached factor set per building and applies those in its hooks. A rule change or a new
//   day invalidates the cache.
// * Persistent data: `data` (republic), `building.data` (per building) and rules created with
//   save = true (or with a duration) go to save\<name>\lua.save.lua whenever the game writes
//   that save's stats.ini, and are read back when it loads it.
// * Console: put Lua into plugins\lua\console\command.lua, the result (print output, return
//   values, errors) appears in answer.txt.
// * 0.3: ui.* (own windows through window.dll, ui.c) and automatic reload as soon as a script changes.
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <stdint.h>
#include <math.h>
#include <wchar.h>
#include "tesmio_api.h"
#include "lua/lua.h"
#include "lua/lauxlib.h"
#include "lua/lualib.h"

#define TAG "lua"
#define VERSION "0.19.1"

// ---------------------------------------------------------------- addresses (1.2.0.9)
#define RVA_WORLD      0xA1EF20u
#define RVA_RESVEC     0xA2B270u
#define RVA_RESEARCH   0xA30738u
#define RVA_CITIZENS   0xA31680u
#define RVA_WORLDTICK  0x1523B0u
#define RVA_PRODSTEP   0x1EC7B0u
#define RVA_EFFIC      0x18E6B0u
#define RVA_PRICEPASS  0x2C4E90u
#define RVA_PRICEFINAL 0x2C5B00u   // always runs right after the price pass and rewrites +0x58/+0x5C
#define RVA_CUSTOMS    0x19E190u
#define W_USD 0x5A8
#define W_RUB 0x5B0
#define W_DAY 0x5B8
#define W_YEAR 0x5BC
#define W_LOANS 0x10C70
#define W_FIN 0x11538
#define W_BUILDINGS 0x11BB8
#define W_NOTES 0xD290
#define W_SCRIPTSTATE 0x13230
#define B_NAME 0x114
#define B_TYPE 0x318
#define B_NODE 0x320
#define B_STORAGES 0x970
#define B_BORDER 0x9EC
#define B_WORKERS 0xBC0
#define B_RATE 0xDDC
#define B_EFFAVG 0xDE4
#define B_WLIMIT 0xDEC
#define B_WEAR 0xEC8
#define B_MACHINE 0xED8
#define B_CONSTPHASE 0x634   // build phase: -1 = finished, 0.. = construction site (0.5.1)
#define T_KIND 0x368
#define T_CONS 0x898
#define T_PROD 0x8C8
#define T_WORKERS 0xA1C
#define T_PROFS 0xA20
#define T_MACHLIFE 0xA08
#define R_STRIDE 0x380
#define RS_STRIDE 0x138
#define P_EDU 0xA8
#define ST_STRIDE 0xE0
#define ST_CAP 0x8C
#define ST_IMPORT 0x84
#define ST_EXPORT 0x85

static const unsigned char kTickSig[19]  = { 0x48,0x8B,0xC4,0x55,0x41,0x54,0x41,0x55,0x41,0x56,0x41,0x57,0x48,0x8D,0xA8,0x78,0xFA,0xFF,0xFF };
static const unsigned char kProdSig[14]  = { 0x48,0x8B,0xC4,0x55,0x56,0x57,0x41,0x54,0x41,0x55,0x41,0x56,0x41,0x57 };
static const unsigned char kEffSig[15]   = { 0x48,0x8B,0xC4,0x48,0x89,0x58,0x18,0x48,0x89,0x70,0x20,0x55,0x57,0x41,0x54 };
static const unsigned char kPriceFinalSig[14] = { 0x4C,0x8B,0xDC,0x53,0x56,0x57,0x41,0x55,0x41,0x56,0x48,0x83,0xEC,0x60 };
static const unsigned char kPriceSig[14] = { 0x48,0x89,0x6C,0x24,0x18,0x57,0x41,0x56,0x41,0x57,0x48,0x83,0xEC,0x30 };
static const unsigned char kCustSig[15]  = { 0x48,0x8B,0xC4,0x48,0x89,0x58,0x18,0x56,0x48,0x81,0xEC,0x90,0x00,0x00,0x00 };

static const TsmHost* H; static unsigned char* g_exe;
static char g_dir[MAX_PATH], g_console[MAX_PATH];
static int LuaIni(const char* sec, const char* key, int def)          // plugins\lua.ini, otherwise where the loader looks
{
    char p[MAX_PATH * 2]; snprintf(p, sizeof p, "%s\\lua.ini", H->pluginDir); int v = (int)GetPrivateProfileIntA(sec, key, -987654, p);
    return v != -987654 ? v : H->configInt("lua.ini", sec, key, def);
}
static CRITICAL_SECTION g_L;               // guards the Lua state, the rules and the cache
static lua_State* L;
static volatile LONG g_onGame;            // 1 while the world tick runs Lua
// 0.5.2: rd() with a cache. H->readablePtr asks Windows every time (VirtualQuery); with ~1000 buildings and several
// fields per building that cost ~100 ms at the change of day (stutter). Inside an "rd span" (LuaApiWaR.dll itself is
// calculating on the game thread, the game does not move on) confirmed memory ranges are
// remembered. RdFlush() after every call into the game that may move memory (storages, jobs, bookings).
typedef struct { uintptr_t lo, hi; } RdRegion;
#define RD_CACHE 32
static RdRegion g_rdc[RD_CACHE]; static int g_rdn, g_rdpos, g_rdOn; static DWORD g_rdTid;
static void RdFlush(void) { g_rdn = 0; g_rdpos = 0; }
static int RdBegin(void) { if (g_rdOn) return 0; g_rdTid = GetCurrentThreadId(); RdFlush(); g_rdOn = 1; return 1; }
static void RdEnd(int began) { if (began) { g_rdOn = 0; RdFlush(); } }
static int rd(const void* p, size_t n)
{
    if (!p) return 0;
    uintptr_t a = (uintptr_t)p, e = a + n;
    int use = g_rdOn && GetCurrentThreadId() == g_rdTid;
    if (use) for (int i = 0; i < g_rdn; ++i) if (a >= g_rdc[i].lo && e <= g_rdc[i].hi) return 1;
    if (!H->readablePtr(p, n)) return 0;
    if (use) {
        MEMORY_BASIC_INFORMATION mi;
        if (VirtualQuery(p, &mi, sizeof mi) == sizeof mi && mi.State == MEM_COMMIT && !(mi.Protect & (PAGE_GUARD | PAGE_NOACCESS))) {
            uintptr_t lo = (uintptr_t)mi.BaseAddress, hi = lo + mi.RegionSize;
            if (e <= hi) { g_rdc[g_rdpos].lo = lo; g_rdc[g_rdpos].hi = hi; g_rdpos = (g_rdpos + 1) % RD_CACHE; if (g_rdn < RD_CACHE) ++g_rdn; }
        }
    }
    return 1;
}
static unsigned char* World(void) { return g_exe + RVA_WORLD; }
#define LOG(...) H->log(TAG "  " __VA_ARGS__)

// ---------------------------------------------------------------- game data helpers
static int Buildings(unsigned char*** out)
{
    unsigned char* w = World();
    if (!rd(w + W_BUILDINGS, 16)) return 0;
    unsigned char** b = *(unsigned char***)(w + W_BUILDINGS), **e = *(unsigned char***)(w + W_BUILDINGS + 8);
    if (!b || e < b || e - b > 400000 || !rd(b, (e - b) * 8)) return 0;
    *out = b; return (int)(e - b);
}
static unsigned char** g_sorted, **g_prev; static int g_nsorted, g_nprev;
static unsigned char* g_newB[256]; static int g_nNew;   // buildings that appeared since the last refresh
static int cmpp(const void* a, const void* b) { uintptr_t x = *(uintptr_t*)a, y = *(uintptr_t*)b; return x < y ? -1 : x > y; }
static void RefreshSorted(void)
{
    unsigned char** b = 0; int n = Buildings(&b);
    static unsigned char** lastB; static int lastN; static DWORD lastT;
    if (b == lastB && n == lastN && GetTickCount() - lastT < 1000) return;   // big maps: not every tick
    // 0.3.2: the building list is read without the game's lock. Caught in the middle of a reallocation, many
    // entries are missing for a moment - on the next read all of them counted as "new"
    // (on_building_built fired for ~90 buildings that had been there for long). A sudden drop of the
    // count is therefore discarded, and very many "new" ones at once count as a resync.
    // 0.4.1: only discard if it is the same memory block (half-read reallocation) - a new world has a
    // new block; and at most 3 times in a row, otherwise the old buildings stayed valid after a change of world
    static int skipped;
    if (g_nsorted > 0 && n + 16 < g_nsorted && b == lastB && skipped < 3) {
        static int warned; ++skipped; if (warned++ < 5) LOG("building list read while %d -> %d - skipped", g_nsorted, n); return; }
    skipped = 0;
    lastB = b; lastN = n; lastT = GetTickCount();
    unsigned char** t = g_prev; g_prev = g_sorted; g_sorted = t; g_nprev = g_nsorted;
    memcpy(g_sorted, b, (size_t)n * 8); qsort(g_sorted, n, 8, cmpp); g_nsorted = n;
    if (g_nprev > 0) {   // both sorted: everything in the new list and not in the old one is new
        int i = 0, j = 0, before = g_nNew, found = 0;
        while (i < g_nsorted) {
            if (j < g_nprev && g_prev[j] < g_sorted[i]) { ++j; continue; }
            if (j < g_nprev && g_prev[j] == g_sorted[i]) { ++i; ++j; continue; }
            if (g_nNew < 256) g_newB[g_nNew++] = g_sorted[i];
            ++found; ++i;
        }
        if (found > 48) { g_nNew = before; LOG("%d buildings appeared at once - treated as a resync, no events", found); }
    }
}
// 0.5.1: build phase at +0x634 (-1 = finished, 0.. = construction site); the old mark +0x4 was empty in loaded saves
extern void scr_display_name(unsigned char* b, wchar_t* out, int n);   // scrubber.c
// 0.5.8: for buildings built with money the phase stays after completion (checked: lab, +0x634 = 1, +0x604 = 1.0).
// Finished is what the game itself treats as finished: build progress +0x604 (float) >= 1.
#define B_BUILTPART 0x604
static int UnderConstruction(unsigned char* b) { return rd(b + B_BUILTPART, 0x34) && *(int*)(b + B_CONSTPHASE) != -1 && *(float*)(b + B_BUILTPART) < 1.0f; }
static int IsBuilding(unsigned char* p)
{
    int lo = 0, hi = g_nsorted - 1;
    while (lo <= hi) { int m = (lo + hi) / 2; if (g_sorted[m] == p) return 1; if (g_sorted[m] < p) lo = m + 1; else hi = m - 1; }
    return 0;
}
static unsigned char* TypeOf(unsigned char* b) { return rd(b + B_TYPE, 8) ? *(unsigned char**)(b + B_TYPE) : 0; }
static int Kind(unsigned char* t) { return rd(t + T_KIND, 4) ? *(int*)(t + T_KIND) : -1; }
static const char* TName(unsigned char* t) { return rd(t, 64) ? (const char*)t : ""; }
// "lizenzfertigung" also matches workshop types like "9100000610/lizenzfertigung"
static int TypeIs(unsigned char* t, const char* want)
{
    if (want[0] == '/') ++want;                              // "/my_hut" as in construction_kit and water_supply
    const char* n = TName(t); size_t ln = strlen(n), lw = strlen(want);
    if (!_stricmp(n, want)) return 1;
    return ln > lw && n[ln - lw - 1] == '/' && !_stricmp(n + ln - lw, want);
}
static int Resources(unsigned char** first)
{
    unsigned char* v = g_exe + RVA_RESVEC;
    if (!rd(v, 16)) return 0;
    unsigned char* b = *(unsigned char**)v, *e = *(unsigned char**)(v + 8);
    if (!b || e <= b || (e - b) % R_STRIDE || !rd(b, e - b)) return 0;
    *first = b; return (int)((e - b) / R_STRIDE);
}
static unsigned char* Resource(const char* name)
{
    unsigned char* r; int n = Resources(&r);
    for (int i = 0; i < n; ++i) if (!_stricmp((char*)(r + i * R_STRIDE), name)) return r + i * R_STRIDE;
    return 0;
}
typedef float* (*t_GetPos)(void* node, float* out); static t_GetPos g_getPos;
static int Pos(unsigned char* b, float* x, float* z)
{
    float tmp[4]; if (!g_getPos || !rd(b + B_NODE, 16)) return 0;
    float* p = g_getPos(b + B_NODE, tmp); if (!p) return 0;
    *x = p[0]; *z = p[2]; return 1;
}
static void Key(unsigned char* b, char* out, int n)   // stable key of a building across save/load
{
    float x = 0, z = 0; Pos(b, &x, &z);
    snprintf(out, n, "%s@%.0f,%.0f", TName(TypeOf(b)), x, z);
}
static void BName(unsigned char* b, char* out, int n)
{
    out[0] = 0; if (rd(b + B_NAME, 128)) WideCharToMultiByte(CP_UTF8, 0, (wchar_t*)(b + B_NAME), 64, out, n - 1, 0, 0);
}
static int ListHas(unsigned char* t, int off, unsigned char* rec)
{
    unsigned char** v = (unsigned char**)(t + off);
    if (!rd(v, 16) || !v[0] || v[1] < v[0] || v[1] - v[0] > 16 * 64 || !rd(v[0], v[1] - v[0])) return 0;
    for (unsigned char* p = v[0]; p < v[1]; p += 16) if (*(unsigned char**)p == rec) return 1;
    return 0;
}
static float AvgEducation(unsigned char* b, int* count)
{
    unsigned char** v = (unsigned char**)(b + B_WORKERS); *count = 0;
    if (!rd(v, 16) || !v[0] || v[1] < v[0] || v[1] - v[0] > 8 * 20000 || !rd(v[0], v[1] - v[0])) return 0;
    int n = (int)((v[1] - v[0]) / 8); double s = 0; int c = 0;
    for (int i = 0; i < n; ++i) { unsigned char* p = ((unsigned char**)v[0])[i]; if (rd(p + P_EDU, 4)) { s += *(float*)(p + P_EDU); ++c; } }
    *count = c; return c ? (float)(s / c) : 0;
}
static int MonthOf(int day)
{
    static const int len[12] = {31,28,31,30,31,30,31,31,30,31,30,31};
    for (int m = 0; m < 12; ++m) { if (day < len[m]) return m; day -= len[m]; } return 11;
}
static int Today(void) { unsigned char* w = World(); return rd(w + W_DAY, 8) ? *(int*)(w + W_YEAR) * 365 + *(int*)(w + W_DAY) : 0; }
static unsigned char* ResearchList(int* n)
{
    unsigned char* v = g_exe + RVA_RESEARCH; *n = 0;
    if (!rd(v, 16)) return 0;
    unsigned char* b = *(unsigned char**)v, *e = *(unsigned char**)(v + 8);
    if (!b || e <= b || (e - b) % RS_STRIDE || !rd(b, e - b)) return 0;
    *n = (int)((e - b) / RS_STRIDE); return b;
}

// ---------------------------------------------------------------- rules
enum { Z_PRODUCTIVITY, Z_PRODUCTION, Z_OUTPUT, Z_INPUT, Z_BASEPRICE, Z_PRICE, Z_RESEARCH,
       Z_MACHINE, Z_BWEAR, Z_CUSTOMS, Z_STATUS, Z_INFLATION, Z_LIVING, Z_N };
static const char* kTarget[Z_N] = { "productivity", "production", "output", "input", "base_price", "price", "research",
                                    "machine_wear", "building_wear", "customs", "status_text", "inflation", "living_quality" };
typedef struct {
    int id, target, used;
    char res[32], type[64], name[64], source[64];
    int kind;                       // -1 = any
    float eduBelow, eduMin;         // < 0 = unused
    int hasSet; float set, mul, add;
    int until;                      // last day (Today()) or 0 = permanent
    int save;                       // saved with the game
    char research[48]; int category;// research: name / category (-1 any)
    int currency;                   // prices: 0 both, 1 rub, 2 usd
    int border;                     // customs: 0 any, 3 west, 4 east (building+0x9EC)
    char text[160];                 // status_text
    char tag[32]; unsigned tagBit;   // 0.5.2: only buildings with this tag (building_tag)
    char area[96];                  // 0.16.0: only buildings of this city/area (key or name)
} Rule;
#define MAXRULES 512
static Rule g_rules[MAXRULES]; static int g_nextId = 1;
static volatile LONG g_gen = 1;     // cache generation
static int g_hasWearRules, g_hasPriceRules, g_hasResearchRules, g_hasInflRules, g_hasLivingRules;

typedef struct { unsigned char* rec; int hasSet; float set, mul, add; } ResMod;
typedef struct {
    unsigned char* b; LONG gen;
    float pMul, pAdd; int pSet; float pVal;      // productivity
    int stop, customsClosed;
    float machMul, wearMul;                      // factor on the change of machine life / building wear
    int status;                                  // index + 1 of a status_text rule
    int nOut, nIn; ResMod out[8], in[8];
    int lqSet; float lqVal, lqMul, lqAdd;        // 0.5.4: living_quality (Wohnwert +0xEB4)
    float edu; int nw;                           // 0.15.1: education and number of the workers the rules were chosen by
} Cache;
#define CACHE 65536
static Cache* g_cache;

// 0.5.2: tags per building (building_tag). A rule with tag = "x" acts on all tagged
// buildings - instead of one rule per building (MAXRULES). Not saved: the scripts set them again on loading.
#define TAGS_N 65536
typedef struct { unsigned char* b; unsigned mask; } TagEnt;
static TagEnt* g_tags; static char g_tagName[32][32]; static int g_nTagName;
static unsigned TagBit(const char* name, int create)
{
    if (!name || !name[0]) return 0;
    for (int i = 0; i < g_nTagName; ++i) if (!strcmp(g_tagName[i], name)) return 1u << i;
    if (!create || g_nTagName >= 32) return 0;
    lstrcpynA(g_tagName[g_nTagName], name, 32); return 1u << g_nTagName++;
}
static TagEnt* TagSlot(unsigned char* b, int create)
{
    if (!g_tags) { if (!create) return 0; g_tags = (TagEnt*)calloc(TAGS_N, sizeof(TagEnt)); if (!g_tags) return 0; }
    uintptr_t h = ((uintptr_t)b >> 4) * 0x9E3779B97F4A7C15ull;
    unsigned i = (unsigned)(h >> 40) & (TAGS_N - 1); TagEnt* free_ = 0;
    for (int k = 0; k < 256; ++k, i = (i + 1) & (TAGS_N - 1)) {
        TagEnt* e = &g_tags[i];
        if (e->b == b) return e;
        if (!e->b) return create ? (free_ ? free_ : e) : 0;
        if (!e->mask && !free_) free_ = e;
    }
    return create ? free_ : 0;
}
static unsigned BTags(unsigned char* b) { TagEnt* e = TagSlot(b, 0); return e ? e->mask : 0; }
static void TagsClear(void) { if (g_tags) memset(g_tags, 0, TAGS_N * sizeof(TagEnt)); g_nTagName = 0; }
static int IsStop(Rule* x) { return (x->hasSet && x->set <= 0) || (!x->hasSet && x->mul <= 0); }
static int BuildingRule(int t) { return t != Z_BASEPRICE && t != Z_PRICE && t != Z_RESEARCH; }
static int InArea(unsigned char* b, const char* want);            // areas.c
static unsigned char* AreaOf(unsigned char* b); static void AreaKey(unsigned char* p, char* out, int n); static void AreaName(unsigned char* p, char* out, int n); static int TypeFits(const char* n, const char* pat);
static int RuleMatches(Rule* r, unsigned char* b, unsigned char* t, float edu, int haveEdu)
{
    if (r->kind >= 0 && Kind(t) != r->kind) return 0;
    if (r->tag[0] && !(BTags(b) & r->tagBit)) return 0;
    if (r->border && (!rd(b + B_BORDER, 4) || *(int*)(b + B_BORDER) != r->border)) return 0;
    if (r->type[0] && !TypeIs(t, r->type)) return 0;
    if (r->name[0]) { char nm[200]; if (strchr(r->name, '@')) Key(b, nm, sizeof nm); else BName(b, nm, sizeof nm); if (strcmp(nm, r->name)) return 0; }
    if (r->area[0] && !InArea(b, r->area)) return 0;
    if ((r->eduBelow >= 0 || r->eduMin >= 0) && !haveEdu) return 0;
    if (r->eduBelow >= 0 && !(edu < r->eduBelow)) return 0;
    if (r->eduMin >= 0 && !(edu >= r->eduMin)) return 0;
    if (r->res[0] && r->target != Z_OUTPUT && r->target != Z_INPUT) {
        unsigned char* rec = Resource(r->res); if (!rec || !ListHas(t, T_PROD, rec)) return 0;
    }
    return 1;
}
static void AddMod(ResMod* m, int* n, unsigned char* rec, Rule* r)
{
    int i; for (i = 0; i < *n; ++i) if (m[i].rec == rec) break;
    if (i == *n) { if (*n >= 8) return; m[i].rec = rec; m[i].hasSet = 0; m[i].mul = 1; m[i].add = 0; ++*n; }
    if (r->hasSet) { m[i].hasSet = 1; m[i].set = r->set; m[i].mul = 1; m[i].add = 0; }
    else { m[i].mul *= r->mul; m[i].add = m[i].add * r->mul + r->add; }
}
static double g_cacheMs; static int g_cacheN;   // 0.5.2: time for recalculations since the last change of day
static double QpcMs(void);
static Cache* GetCache(unsigned char* b)
{
    uintptr_t h = ((uintptr_t)b >> 4) * 0x9E3779B97F4A7C15ull;
    unsigned i = (unsigned)(h >> 48) & (CACHE - 1);
    for (int k = 0; k < 16; ++k, i = (i + 1) & (CACHE - 1)) {
        Cache* c = &g_cache[i];
        if (c->b == b && c->gen == g_gen) return c;
        if (c->b == b || !c->b || c->gen != g_gen) {
            double t0 = QpcMs(); int rdb = RdBegin();
            memset(c, 0, sizeof *c); c->b = b; c->gen = g_gen; c->pMul = 1; c->machMul = 1; c->wearMul = 1; c->lqMul = 1;
            unsigned char* t = TypeOf(b); if (!t) { RdEnd(rdb); return c; }
            int nw = 0; float edu = AvgEducation(b, &nw); c->edu = edu; c->nw = nw;
            for (int r = 0; r < MAXRULES; ++r) {
                Rule* x = &g_rules[r];
                if (!x->used || !BuildingRule(x->target) || !RuleMatches(x, b, t, edu, nw > 0)) continue;
                switch (x->target) {
                case Z_PRODUCTIVITY:
                    if (x->hasSet) { c->pSet = 1; c->pVal = x->set; } else { c->pMul *= x->mul; c->pAdd = c->pAdd * x->mul + x->add; }
                    break;
                case Z_PRODUCTION: if (IsStop(x)) c->stop = 1; break;
                case Z_CUSTOMS: if (IsStop(x) || (!x->hasSet && x->mul == 1 && x->add == 0)) c->customsClosed = 1; break;
                case Z_MACHINE: c->machMul = x->hasSet ? x->set : c->machMul * x->mul; break;
                case Z_BWEAR: c->wearMul = x->hasSet ? x->set : c->wearMul * x->mul; break;
                case Z_LIVING:
                    if (x->hasSet) { c->lqSet = 1; c->lqVal = x->set; } else { c->lqMul *= x->mul; c->lqAdd = c->lqAdd * x->mul + x->add; }
                    break;
                case Z_STATUS: if (!c->status) c->status = r + 1; break;
                case Z_OUTPUT: case Z_INPUT: {
                    int off = x->target == Z_OUTPUT ? T_PROD : T_CONS;
                    unsigned char** v = (unsigned char**)(t + off);
                    if (!rd(v, 16) || !v[0] || v[1] < v[0] || v[1] - v[0] > 16 * 64) break;
                    unsigned char* want = x->res[0] ? Resource(x->res) : 0;
                    if (x->res[0] && !want) break;
                    for (unsigned char* p = v[0]; p < v[1]; p += 16) {
                        unsigned char* rec = *(unsigned char**)p;
                        if (want && rec != want) continue;
                        if (x->target == Z_OUTPUT) AddMod(c->out, &c->nOut, rec, x); else AddMod(c->in, &c->nIn, rec, x);
                    }
                    break; }
                }
            }
            g_cacheMs += QpcMs() - t0; ++g_cacheN; RdEnd(rdb);
            return c;
        }
    }
    return 0;   // table crowded: no modification this time
}
static void Invalidate(void)
{
    g_hasWearRules = g_hasPriceRules = g_hasResearchRules = g_hasInflRules = g_hasLivingRules = 0;
    for (int i = 0; i < MAXRULES; ++i) if (g_rules[i].used) {
        int t = g_rules[i].target;
        if (t == Z_MACHINE || t == Z_BWEAR) g_hasWearRules = 1;
        if (t == Z_LIVING) g_hasLivingRules = 1;
        if (t == Z_BASEPRICE || t == Z_PRICE) g_hasPriceRules = 1;
        if (t == Z_RESEARCH) g_hasResearchRules = 1;
        if (t == Z_INFLATION) g_hasInflRules = 1;
    }
    InterlockedIncrement(&g_gen);
}
static double Apply(Rule* r, double v) { return r->hasSet ? r->set : v * r->mul + r->add; }

// ---------------------------------------------------------------- hooks
typedef void (*t_Tick)(void*); static t_Tick g_origTick;
typedef void (*t_Prod)(void*, void*); static t_Prod g_origProd;
typedef float (*t_Eff)(void*, void*, float); static t_Eff g_origEff;
typedef void (*t_Price)(void*); static t_Price g_origPrice, g_origPriceFinal;
typedef void (*t_Cust)(void*, void*); static t_Cust g_origCust;

static volatile LONG64 g_cnt[8];   // calls: tick, factory step, productivity, price pass, customs, status text, customs skipped
static float EffDetour(void* w, void* b, float a)
{
    InterlockedIncrement64(&g_cnt[2]);
    float r = g_origEff(w, b, a);
    EnterCriticalSection(&g_L);
    Cache* c = GetCache((unsigned char*)b);
    if (c) { if (c->pSet) r = c->pVal; else r = r * c->pMul + c->pAdd; if (r < 0) r = 0; }
    LeaveCriticalSection(&g_L);
    return r;
}
// 0.5.4: living quality (building +0xEB4). exe+0x1C0470 recalculates it on every building tick: $QUALITY_OF_LIVING (type +0x890)
// minus wear (+0xEC8: full up to 10 %, then linear down to -40 %), x0.7 during maintenance. Only when the game
// writes the value anew in this call (conditions as in the original), lua applies the living_quality rules on top.
#define RVA_LIVINGQ    0x1C0470u
static const unsigned char kLivingQSig[17] = { 0x48,0x89,0x5C,0x24,0x08, 0x57, 0x48,0x83,0xEC,0x20, 0x83,0xB9,0xE4,0x05,0x00,0x00,0x00 };
typedef void (*t_LivingQ)(void* w, unsigned char* b, double dt);
static t_LivingQ g_origLivingQ;
static volatile int g_needHome;                         // 0.13.2: an own need with living_quality is active (needs.c)
static float NeedHomeMul(unsigned char* b);
static void LivingQDetour(void* w, unsigned char* b, double dt)
{
    int writes_v = 0;
    if ((g_hasLivingRules || g_needHome) && b && rd(b + 0x318, 8) && rd((unsigned char*)w + 0x5E4, 4)) {
        unsigned char* t = *(unsigned char**)(b + 0x318);
        if (t && rd(t + 0x368, 4) && rd(b + 0x5B0, 8) && rd(b + 0xEA8, 12)) {
            if (*(int*)((unsigned char*)w + 0x5E4) > 0)
                writes_v = *(char*)(b + 0xEA8) == 0 && *(float*)(b + 0x604) >= 1.0f && *(char*)(b + 0xEB2) != 0 && *(void**)(b + 0x5B0) == 0;
            else
                writes_v = *(int*)(t + 0x368) == 2;
        }
    }
    g_origLivingQ(w, b, dt);
    if (!writes_v) return;
    EnterCriticalSection(&g_L);
    if (g_needHome) *(float*)(b + 0xEB4) *= NeedHomeMul(b);
    Cache* c = g_hasLivingRules ? GetCache(b) : 0;
    if (c && (c->lqSet || c->lqMul != 1 || c->lqAdd != 0)) {
        float* q = (float*)(b + 0xEB4);
        float v = c->lqSet ? c->lqVal : *q * c->lqMul + c->lqAdd;
        *q = v < 0 ? 0 : v;
    }
    LeaveCriticalSection(&g_L);
}
// recipe swap: scale the type's lists for this one building, run the step, put them back
typedef int (*SlotFn)(unsigned char* slot, unsigned char* storage, void* u);
static void ForSlots(unsigned char* b, SlotFn fn, void* u)
{
    unsigned char** sv = (unsigned char**)(b + B_STORAGES);
    if (!rd(sv, 24) || !sv[0] || sv[1] <= sv[0] || sv[1] - sv[0] > ST_STRIDE * 64) return;
    for (unsigned char* st = sv[0]; st < sv[1]; st += ST_STRIDE) {
        unsigned char** v = (unsigned char**)st;
        if (!rd(st, ST_STRIDE) || !v[0] || v[1] < v[0] || v[1] - v[0] > 16 * 400 || !rd(v[0], v[1] - v[0])) continue;
        for (unsigned char* p = v[0]; p < v[1]; p += 16) { if (!rd(*(unsigned char**)p, 32)) continue; if (fn(p, st, u)) return; }
    }
}
typedef struct { unsigned char* rec; double amount; double sum; } Amt;
static int SumFn(unsigned char* p, unsigned char* st, void* u) { Amt* a = (Amt*)u; (void)st; if (*(unsigned char**)p == a->rec) a->sum += *(float*)(p + 8); return 0; }
// tonnes produced per good since the world was loaded (index = record in the resource list)
static double g_produced[512]; static SRWLOCK g_prodLock = SRWLOCK_INIT;
static int ResIndex(unsigned char* rec)
{
    unsigned char** v = (unsigned char**)(g_exe + RVA_RESVEC);
    if (!rd(v, 16) || !v[0] || rec < v[0] || rec >= v[1]) return -1;
    long long off = rec - v[0]; if (off % R_STRIDE) return -1;
    long long i = off / R_STRIDE; return i < 512 ? (int)i : -1;
}
static void ProducedAdd(unsigned char* rec, double t)
{
    int i = ResIndex(rec); if (i < 0) return;
    AcquireSRWLockExclusive(&g_prodLock); g_produced[i] += t; ReleaseSRWLockExclusive(&g_prodLock);
}
// 0.3.9: tonnes consumed per building (input goods, decrease in the storage during the factory step)
#define CONS_N 2048
typedef struct { unsigned char* b; unsigned char* rec[8]; double sum[8]; } ConsEnt;
static ConsEnt g_cons[CONS_N];
static void ConsumedAdd(unsigned char* b, unsigned char* rec, double t)
{
    AcquireSRWLockExclusive(&g_prodLock);
    unsigned h = (unsigned)(((uintptr_t)b >> 4) * 2654435761u) & (CONS_N - 1);
    for (int k = 0; k < CONS_N; ++k, h = (h + 1) & (CONS_N - 1)) {
        ConsEnt* e = &g_cons[h];
        if (e->b && e->b != b) continue;
        e->b = b;
        for (int i = 0; i < 8; ++i) if (e->rec[i] == rec || !e->rec[i]) { e->rec[i] = rec; e->sum[i] += t; break; }
        break;
    }
    ReleaseSRWLockExclusive(&g_prodLock);
}
static void ProducedReset(void) { AcquireSRWLockExclusive(&g_prodLock); memset(g_produced, 0, sizeof g_produced); memset(g_cons, 0, sizeof g_cons); ReleaseSRWLockExclusive(&g_prodLock); }
static int g_massCap = 1, g_massLog; static volatile LONG64 g_massCapped; static double g_massLimit = 1.0;
static int MassRes(unsigned char* rec)   // good with weight? (not electricity and heat)
{
    if (!rec || !rd(rec, 16)) return 0;
    const char* n = (const char*)rec;
    return strcmp(n, "eletric") && strcmp(n, "heat");
}
#include "lines.c"
static LineSet* LinesOf(unsigned char* t) { for (int i = 0; t && i < g_nLnSet; ++i) if (TypeFits(TName(t), g_lnSet[i].type) || TypeIs(t, g_lnSet[i].type)) return &g_lnSet[i]; return 0; }
static LineB* LineBOf(unsigned char* b, LineSet* m) { for (int i = 0; i < g_nLnB; ++i) if (g_lnB[i].b == b && g_lnB[i].s == m) return &g_lnB[i]; return 0; }
// change the recipe (output vo, consumption vi per day) for this building by the rules; original values in r. The caller holds g_L.
// x = production lines of the building (lines.c): only the line of this step, or with avg the average of all lines
typedef struct { unsigned char** vo, **vi; float saveOut[16], saveIn[16]; int nO, nI; } Recipe;
static void RecipeApply(Recipe* r, unsigned char* t, unsigned char** vo, unsigned char** vi, Cache* c, int countIt, LineB* x, int avg)
{
    float* saveOut = r->saveOut, *saveIn = r->saveIn; int nO = 0, nI = 0;
    if (c && (c->nOut || x) && rd(vo, 16) && vo[0] && vo[1] - vo[0] <= 16 * 16)
        for (unsigned char* p = vo[0]; p < vo[1]; p += 16, ++nO) {
            float* a = (float*)(p + 8); saveOut[nO] = *a; if (x) *a = LineAmount(x, 1, (const char*)*(unsigned char**)p, avg);
            for (int k = 0; k < c->nOut; ++k) if (c->out[k].rec == *(unsigned char**)p) *a = c->out[k].hasSet ? c->out[k].set : *a * c->out[k].mul + c->out[k].add;
            if (*a < 0) *a = 0;
        }
    if (c && (c->nIn || x || (g_massCap && c->nOut)) && rd(vi, 16) && vi[0] && vi[1] - vi[0] <= 16 * 16)
        for (unsigned char* p = vi[0]; p < vi[1]; p += 16, ++nI) {
            float* a = (float*)(p + 8); saveIn[nI] = *a; if (x) *a = LineAmount(x, 0, (const char*)*(unsigned char**)p, avg);
            for (int k = 0; k < c->nIn; ++k) if (c->in[k].rec == *(unsigned char**)p) *a = c->in[k].hasSet ? c->in[k].set : *a * c->in[k].mul + c->in[k].add;
            if (*a < 0) *a = 0;
        }
    // 0.3.8 mass cap: tonnes out <= tonnes in (electricity/heat do not count). Recipes that already put out more
    // in the original keep their original ratio. Too much -> the raw materials are raised.
    if (g_massCap && c && (c->nOut || c->nIn || x) && nI > 0) {
        double oB = 0, oN = 0, iB = 0, iN = 0; int i = 0;
        if (rd(vo, 16) && vo[0] && vo[1] - vo[0] <= 16 * 16)
            for (unsigned char* p = vo[0]; p < vo[1]; p += 16, ++i) {
                if (!MassRes(*(unsigned char**)p)) continue;
                float now = *(float*)(p + 8); oN += now; oB += i < nO ? saveOut[i] : now; }
        i = 0;
        for (unsigned char* p = vi[0]; i < nI; p += 16, ++i) {
            if (!MassRes(*(unsigned char**)p)) continue;
            iN += *(float*)(p + 8); iB += saveIn[i]; }
        if (iB > 0 && iN > 0 && oN > 0) {
            double massBound = oB / iB; if (massBound < 1 || x) massBound = 1;         // the recipe of the type means nothing for a line
            if (g_massLimit < 1.0) massBound = g_massLimit;      // 0.4.2: a script sets a fixed limit (e.g. 0.9)
            if (oN / iN > massBound * 1.0001) {
                double k = oN / (massBound * iN); i = 0;
                for (unsigned char* p = vi[0]; i < nI; p += 16, ++i) if (MassRes(*(unsigned char**)p)) *(float*)(p + 8) = (float)(*(float*)(p + 8) * k);
                if (countIt) InterlockedIncrement64(&g_massCapped);
                if (countIt && g_massLog < 5) { g_massLog++; LOG("mass cap %s: out %.3f t / in %.3f t -> inputs x%.3f", TName(t), oN, iN, k); }
            }
        }
    }
    r->vo = vo; r->vi = vi; r->nO = nO; r->nI = nI;
}
// 0.18.0: goods with the amount 0 (another line, or a rule with set = 0) have to leave the recipe during the step: the game stops a factory when
// a good of its recipe is not in the storage, even if none of it is needed. v = vector of the type, buf = the copy without them, keep = the real one.
static int RecipeHide(unsigned char** v, unsigned char* buf, unsigned char** keep)
{
    if (!rd(v, 16) || !v[0] || v[1] <= v[0] || v[1] - v[0] > 16 * 16 || !rd(v[0], v[1] - v[0])) return 0;
    int zero = 0; unsigned char* e = buf; for (unsigned char* p = v[0]; p < v[1]; p += 16) if (*(float*)(p + 8) > 0) { memcpy(e, p, 16); e += 16; } else zero = 1;
    if (!zero) return 0; keep[0] = v[0]; keep[1] = v[1]; v[0] = buf; v[1] = e; return 1;
}
static void RecipeRestore(Recipe* r)
{
    int i = 0; if (r->nO) for (unsigned char* p = r->vo[0]; i < r->nO; p += 16, ++i) *(float*)(p + 8) = r->saveOut[i];
    i = 0; if (r->nI) for (unsigned char* p = r->vi[0]; i < r->nI; p += 16, ++i) *(float*)(p + 8) = r->saveIn[i];
}
// 0.5.8: original amounts per type. The game draws windows on another thread than it calculates on; during the factory step
// the type holds the changed amounts. The window therefore always calculates with this copy. Access only under g_L.
typedef struct { unsigned char* t; int nO, nI; float o[16], i[16]; } RecipeOrig;
static RecipeOrig g_ro[256]; static int g_nRo;
static RecipeOrig* RecipeRemember(unsigned char* t)
{
    for (int k = 0; k < g_nRo; ++k) if (g_ro[k].t == t) return &g_ro[k];
    if (g_nRo == 256) return 0;
    unsigned char** vo = (unsigned char**)(t + T_PROD), **vi = (unsigned char**)(t + T_CONS); RecipeOrig* r = &g_ro[g_nRo]; memset(r, 0, sizeof *r);
    if (rd(vo, 16) && vo[0] && vo[1] > vo[0] && vo[1] - vo[0] <= 16 * 16) for (unsigned char* p = vo[0]; p < vo[1]; p += 16) r->o[r->nO++] = *(float*)(p + 8);
    if (rd(vi, 16) && vi[0] && vi[1] > vi[0] && vi[1] - vi[0] <= 16 * 16) for (unsigned char* p = vi[0]; p < vi[1]; p += 16) r->i[r->nI++] = *(float*)(p + 8);
    r->t = t; ++g_nRo; return r;
}
// Goods that one line makes and another one uses: from the export storage into the import storage of the same factory, about once a second.
typedef struct { unsigned char* rec, *slot, *st; int import; } LnSlot;
static double StorageRoom(unsigned char* st, unsigned char* rec);
static int LnSlotFn(unsigned char* p, unsigned char* st, void* u) { LnSlot* a = (LnSlot*)u; if (*(unsigned char**)p != a->rec || (st[ST_IMPORT] && !st[ST_EXPORT]) != a->import) return 0; a->slot = p; a->st = st; return 1; }
static void LineFeed(LineB* x)
{
    unsigned now = GetTickCount(); if (now - x->feed < 1000) return; x->feed = now;
    for (int i = 0; i < x->s->n; ++i) for (int k = 0; k < x->s->l[i].nO; ++k) { const char* n = x->s->l[i].o[k].res; int use = 0;
        for (int j = 0; j < x->s->n; ++j) if (x->share[j] > 0 && LineGood(&x->s->l[j], 0, n) > 0) use = 1;
        if (!use) continue; LnSlot a = { Resource(n), 0, 0, 0 }, c = a; c.import = 1; if (!a.rec) continue; ForSlots(x->b, LnSlotFn, &a); ForSlots(x->b, LnSlotFn, &c); if (!a.slot || !c.slot) continue;
        double t = *(float*)(a.slot + 8), room = StorageRoom(c.st, c.rec); if (t > room) t = room; if (t > 0) { *(float*)(a.slot + 8) -= (float)t; *(float*)(c.slot + 8) += (float)t; } }
}
static void ProdDetour(void* w, void* bv)
{
    InterlockedIncrement64(&g_cnt[1]);
    unsigned char* b = (unsigned char*)bv; unsigned char* t = TypeOf(b);
    // While the original runs, the shared type of the building holds changed amounts and g_L is free. Fine as long as the game
    // calculates one factory after the other (measured: always the thread of the world tick); 0.9.1 says so if that ever changes.
    static volatile LONG inside, said; if (InterlockedIncrement(&inside) > 1 && !InterlockedExchange(&said, 1)) LOG("two factory steps at the same time - recipes of rules may get mixed up, please report this");
    EnterCriticalSection(&g_L);
    Cache* c = t ? GetCache(b) : 0;
    if (c && c->stop) { LeaveCriticalSection(&g_L); InterlockedDecrement(&inside); *(float*)(b + B_RATE) = 0; return; }
    if (c && t) RecipeRemember(t);
    LineSet* ls = g_nLnSet && t ? LinesOf(t) : 0; LineB* lb = ls ? LineBOf(b, ls) : 0;           // 0.18.0: this step belongs to one line, or to nobody
    if (ls && (!lb || LinePick(lb) < 0)) { LeaveCriticalSection(&g_L); InterlockedDecrement(&inside); if (!lb) *(float*)(b + B_RATE) = 0; return; }
    Recipe rz; RecipeApply(&rz, t, t ? (unsigned char**)(t + T_PROD) : 0, t ? (unsigned char**)(t + T_CONS) : 0, c, 1, lb, 0);
    static unsigned char hideO[16 * 16], hideI[16 * 16]; unsigned char *keepO[2], *keepI[2];              // static: only one factory step at a time, see above
    int hO = c && (lb || c->nOut) && RecipeHide((unsigned char**)(t + T_PROD), hideO, keepO), hI = c && (lb || c->nIn) && RecipeHide((unsigned char**)(t + T_CONS), hideI, keepI);
    LeaveCriticalSection(&g_L);
    // 0.3.3: count produced tonnes = increase of the output goods in the storage during the factory step
    unsigned char* outRec[16]; double before[16]; int nRec = 0;
    unsigned char** vr = t ? (unsigned char**)(t + T_PROD) : 0;
    if (vr && rd(vr, 16) && vr[0] && vr[1] > vr[0] && vr[1] - vr[0] <= 16 * 16 && rd(vr[0], vr[1] - vr[0]))
        for (unsigned char* p = vr[0]; p < vr[1] && nRec < 16; p += 16) {
            Amt a = { *(unsigned char**)p, 0, 0 }; if (!a.rec) continue;
            ForSlots(b, SumFn, &a); outRec[nRec] = a.rec; before[nRec++] = a.sum;
        }
    unsigned char* inRec[16]; double beforeIn[16]; int nInR = 0;
    unsigned char** vc = t ? (unsigned char**)(t + T_CONS) : 0;
    if (vc && rd(vc, 16) && vc[0] && vc[1] > vc[0] && vc[1] - vc[0] <= 16 * 16 && rd(vc[0], vc[1] - vc[0]))
        for (unsigned char* p = vc[0]; p < vc[1] && nInR < 8; p += 16) {
            Amt a = { *(unsigned char**)p, 0, 0 }; if (!a.rec) continue;
            ForSlots(b, SumFn, &a); inRec[nInR] = a.rec; beforeIn[nInR++] = a.sum;
        }
    g_origProd(w, bv);
    for (int i = 0; i < nInR; ++i) {
        Amt a = { inRec[i], 0, 0 }; ForSlots(b, SumFn, &a);
        double d = beforeIn[i] - a.sum;
        if (d > 0 && d < 1000) ConsumedAdd(b, inRec[i], d);
    }
    if (hO) { ((unsigned char**)(t + T_PROD))[0] = keepO[0]; ((unsigned char**)(t + T_PROD))[1] = keepO[1]; }
    if (hI) { ((unsigned char**)(t + T_CONS))[0] = keepI[0]; ((unsigned char**)(t + T_CONS))[1] = keepI[1]; }
    RecipeRestore(&rz); InterlockedDecrement(&inside); if (lb) { float clk = *(float*)((unsigned char*)w + 0x5C4);
        if (clk != lb->clock) LineRate(lb, *(float*)(b + B_RATE)); lb->clock = clk; LineFeed(lb); }                          // while the game is paused the steps go on with the rate 0
    for (int i = 0; i < nRec; ++i) {
        Amt a = { outRec[i], 0, 0 }; ForSlots(b, SumFn, &a);
        double d = a.sum - before[i];
        if (d > 0 && d < 1000) ProducedAdd(outRec[i], d);
    }
}
// 0.5.8: factory window exe+0x7D74D0(panel, window): "Maximum production per workday" and "Consumption at maximum production" are drawn by
// exe+0x803460 from a list of goods (5th parameter = type+0x8C8 or +0x898). The stub at 0x803460 only swaps this pointer for a
// copy with the amounts the building calculates with; the recipe itself is not changed from the drawing thread.
// Factories only (kind 6): in mines, farms and so on the change is already part of the productivity shown.
#define RVA_FACTORYWIN 0x7D74D0u
#define RVA_ITEMLIST   0x803460u
typedef void (*t_FactoryWin)(void* panel, unsigned char* wnd);
static t_FactoryWin g_origFactoryWin; static void* g_origItemList;
static unsigned char** g_listSwap;      // near memory: 0 old output, 1 new, 2 old consumption, 3 new
static struct { unsigned char* b; int valid_; unsigned char out[16 * 16], in[16 * 16]; unsigned char* vo[3], *vi[3]; } g_fw;
// The window also says which goods are missing or cannot be stored (exe+0x193D10, plan = list of { amount, good, .., storage }). With lines it must
// not ask for goods no line works with at the moment: their amount is set to 0 in the plan, which was made for this call.
typedef void (*t_PlanWarn)(void* w, unsigned char* plan, void* missing, void* full);
static t_PlanWarn g_origPlanWarn; static LineB* g_fwLine; static DWORD g_fwThread;
static void PlanWarnDetour(void* w, unsigned char* plan, void* missing, void* full)
{
    LineB* x = g_fwLine; if (x && GetCurrentThreadId() == g_fwThread && rd(plan + 8, 16)) { unsigned char* a = *(unsigned char**)(plan + 8), *e = *(unsigned char**)(plan + 16);
        if (a && e > a && (e - a) % 0x28 == 0 && e - a <= 64 * 0x28 && rd(a, e - a)) for (; a < e; a += 0x28) { float* f = (float*)a; unsigned char* rec = *(unsigned char**)(a + 8); if (rec && *f != 0 && LineAmount(x, *f > 0, (const char*)rec, 1) <= 0) *f = 0; } }
    g_origPlanWarn(w, plan, missing, full);
}
static unsigned char* NoZeros(unsigned char* a, unsigned char* e) { unsigned char* z = a; for (unsigned char* p = a; p < e; p += 16) if (*(float*)(p + 8) > 0) { if (z != p) memcpy(z, p, 16); z += 16; } return z; }
static void FactoryWinDetour(void* panel, unsigned char* wnd)
{
    unsigned char* b = wnd && g_listSwap ? *(unsigned char**)(wnd + 0x240) : 0, *t = b ? TypeOf(b) : 0;
    LineB* warn = 0;
    if (t && Kind(t) == 6) {
        if (TryEnterCriticalSection(&g_L)) {            // a script is running right now: keep the values of the last frame
            Cache* c = GetCache(b); RecipeOrig* o = 0; g_fw.b = b; g_fw.valid_ = 0;
            unsigned char** vo = (unsigned char**)(t + T_PROD), **vi = (unsigned char**)(t + T_CONS);
            LineSet* ls = g_nLnSet ? LinesOf(t) : 0; LineB* lb = ls ? LineBOf(b, ls) : 0;
            if (c && !c->stop && (c->nOut || c->nIn || lb) && (o = RecipeRemember(t)) != 0 && vo[1] - vo[0] == 16 * o->nO && vi[1] - vi[0] == 16 * o->nI) {
                memcpy(g_fw.out, vo[0], 16 * o->nO); memcpy(g_fw.in, vi[0], 16 * o->nI);
                for (int k = 0; k < o->nO; ++k) *(float*)(g_fw.out + 16 * k + 8) = o->o[k];
                for (int k = 0; k < o->nI; ++k) *(float*)(g_fw.in + 16 * k + 8) = o->i[k];
                g_fw.vo[0] = g_fw.out; g_fw.vo[1] = g_fw.vo[2] = g_fw.out + 16 * o->nO; g_fw.vi[0] = g_fw.in; g_fw.vi[1] = g_fw.vi[2] = g_fw.in + 16 * o->nI;
                Recipe rz; RecipeApply(&rz, t, g_fw.vo, g_fw.vi, c, 0, lb, 1); g_fw.valid_ = 1;
                if (lb) { g_fw.vo[1] = NoZeros(g_fw.vo[0], g_fw.vo[1]); g_fw.vi[1] = NoZeros(g_fw.vi[0], g_fw.vi[1]); }        // only the goods of the lines in use
            }
            warn = lb; LeaveCriticalSection(&g_L);
        } else warn = g_fw.b == b ? g_fwLine : 0;
        if (g_fw.b == b && g_fw.valid_) { g_listSwap[1] = (unsigned char*)g_fw.vo; g_listSwap[3] = (unsigned char*)g_fw.vi; g_listSwap[0] = t + T_PROD; g_listSwap[2] = t + T_CONS; }
    }
    g_fwLine = warn; g_fwThread = GetCurrentThreadId(); g_origFactoryWin(panel, wnd); g_fwThread = 0;
    if (g_listSwap) g_listSwap[0] = g_listSwap[2] = (unsigned char*)1;
}
// ---------------------------------------------------------------- 0.4.5: a good only at one border
// customs_only(name, "west"|"east"): the good is only in the trade lists of the customs houses at this
// border. A customs house builds its list while the types are read, that is before the goods of resources.dll -
// so a new good is missing everywhere at first. On every customs tick (exe+19E190, building in rdx):
// right border -> entry {good, 0, 0} into both lists (storage+0x00 and the parallel list storage+0x18,
// which the save writer reads), other border -> remove the entry from both lists.
// Border building+0x9EC: 3 west, 4 east. Transport class storage+0x90, class factor good+0xCC+k*0x20,
// blocked good+0xE8+k*0x20 (as in TesmioLoader resources.cpp, ExtendCustomsStorage).
#define ST_SLOTS2 0x18
#define ST_CLASS  0x90
typedef struct { char name[32]; int side; } OnlyAt;
static OnlyAt g_only[64]; static int g_nOnly;
typedef void* (*t_malloc)(size_t); typedef void (*t_free)(void*);
static t_malloc g_malloc; static t_free g_free;
static volatile LONG64 g_slotsAdded, g_slotsRemoved;
typedef struct { unsigned char* b; unsigned char* e; unsigned char* c; } SVec;
static int SlotIdx(SVec* v, unsigned char* rec)
{
    if (!v->b || v->e < v->b || v->e - v->b > 16 * 400 || (v->e - v->b) % 16) return -2;
    for (unsigned char* p = v->b; p < v->e; p += 16) if (*(unsigned char**)p == rec) return (int)((p - v->b) / 16);
    return -1;
}
static int SlotPush(SVec* v, unsigned char* rec)
{
    if (!v->c || v->e + 16 > v->c) {
        size_t n = (size_t)(v->e - v->b) / 16, cap = n + n / 2 + 2;
        if (cap * 16 >= 4096 || !g_malloc || !g_free) return 0;   // std::allocator aligns big blocks differently
        unsigned char* nb = (unsigned char*)g_malloc(cap * 16); if (!nb) return 0;
        if (n) memcpy(nb, v->b, n * 16);
        unsigned char* old = v->b; v->b = nb; v->e = nb + n * 16; v->c = nb + cap * 16;
        if (old) g_free(old);
    }
    memset(v->e, 0, 16); *(unsigned char**)v->e = rec; v->e += 16; return 1;
}
static void SlotRemove(SVec* v, int i)
{
    unsigned char* p = v->b + (size_t)i * 16;
    memmove(p, p + 16, (size_t)(v->e - p - 16)); v->e -= 16;
}
static void BorderGoods(unsigned char* b)
{
    if (!rd(b + B_BORDER, 4) || !rd(b + B_STORAGES, 24)) return;
    int side = *(int*)(b + B_BORDER); if (side != 3 && side != 4) return;
    unsigned char** sv = (unsigned char**)(b + B_STORAGES);
    if (!sv[0] || sv[1] <= sv[0] || sv[1] - sv[0] > ST_STRIDE * 64) return;
    for (int k = 0; k < g_nOnly; ++k) {
        unsigned char* rec = Resource(g_only[k].name); if (!rec) continue;
        int want = g_only[k].side == side || g_only[k].side == 7;      // 7 = beide Grenzen (0.7.0)
        for (unsigned char* st = sv[0]; st < sv[1]; st += ST_STRIDE) {
            if (!rd(st, ST_STRIDE)) continue;
            SVec* v1 = (SVec*)st; SVec* v2 = (SVec*)(st + ST_SLOTS2);
            int cls = *(int*)(st + ST_CLASS); if (cls < 0 || cls >= 20) continue;
            int i1 = SlotIdx(v1, rec); if (i1 == -2) continue;
            if (want) {
                if (i1 >= 0 || *(float*)(st + ST_CAP) <= 0) continue;
                if (*(float*)(rec + 0xCC + cls * 0x20) <= 0 || *(char*)(rec + 0xE8 + cls * 0x20)) continue;
                if (SlotIdx(v2, rec) != -1 || (v2->e - v2->b) != (v1->e - v1->b)) continue;   // unbekannte Form: nichts tun
                if (!SlotPush(v2, rec)) continue;
                if (!SlotPush(v1, rec)) { v2->e -= 16; continue; }
                InterlockedIncrement64(&g_slotsAdded);
            } else {
                if (i1 >= 0) { SlotRemove(v1, i1); InterlockedIncrement64(&g_slotsRemoved); }
                int i2 = SlotIdx(v2, rec); if (i2 >= 0) SlotRemove(v2, i2);
            }
        }
    }
}
// ---------------------------------------------------------------- 0.4.6: price list in the customs window
// The customs window (caller exe+7528C5/752905, building in r13) does not build its price list from the
// storages of the customs house but from those of the building TYPE (type+0x3A8) - and the types are the
// same for east and west. The list (16-byte entries {good*, ...}) is the 5th argument of
// exe+804D60. A stub at the start of this function reads r13 and takes out goods from customs_only
// that are not traded at this border.
#define RVA_PRICELIST 0x804D60u
static const unsigned char kPriceListSig[17] = { 0xF3,0x0F,0x11,0x54,0x24,0x18, 0x55, 0x57, 0x41,0x54, 0x48,0x81,0xEC,0x00,0x01,0x00,0x00 };
static void* g_origPriceList;
static volatile LONG64 g_listFiltered;
static void PriceListFilter(unsigned char* b, SVec* v)
{
    if (!g_nOnly || !b || !rd(b + 0x318, 8) || !rd(v, 24)) return;
    unsigned char* t = *(unsigned char**)(b + 0x318);
    if (!t || Kind(t) != 20 || !rd(b + B_BORDER, 4)) return;
    int side = *(int*)(b + B_BORDER); if (side != 3 && side != 4) return;
    if (!v->b || v->e < v->b || (v->e - v->b) % 16 || v->e - v->b > 16 * 400 || !rd(v->b, v->e - v->b)) return;
    for (int k = 0; k < g_nOnly; ++k) {
        if (g_only[k].side == side || g_only[k].side == 7) continue;
        unsigned char* rec = Resource(g_only[k].name); if (!rec) continue;
        for (unsigned char* p = v->b; p < v->e; ) {
            if (*(unsigned char**)p == rec) { memmove(p, p + 16, (size_t)(v->e - p - 16)); v->e -= 16; InterlockedIncrement64(&g_listFiltered); }
            else p += 16;
        }
    }
}
static unsigned char* PriceListStub(void)
{
    unsigned char* s = H->allocNear(g_exe + RVA_PRICELIST, 160); if (!s) return 0;
    DWORD old; if (!VirtualProtect(s, 160, PAGE_EXECUTE_READWRITE, &old)) return 0;
    unsigned char c[160]; int k = 0; unsigned long long a;
    #define PB(...) do { const unsigned char _b[] = { __VA_ARGS__ }; memcpy(c + k, _b, sizeof _b); k += sizeof _b; } while (0)
    PB(0x51, 0x52, 0x41,0x50, 0x41,0x51);                         // push rcx, rdx, r8, r9
    PB(0x48,0x83,0xEC,0x68);                                       // sub rsp, 0x68
    PB(0xF3,0x0F,0x7F,0x44,0x24,0x20, 0xF3,0x0F,0x7F,0x4C,0x24,0x30, 0xF3,0x0F,0x7F,0x54,0x24,0x40, 0xF3,0x0F,0x7F,0x5C,0x24,0x50);
    PB(0x4C,0x89,0xE9);                                            // mov rcx, r13 (the caller's building)
    PB(0x48,0x8B,0x94,0x24,0xB0,0x00,0x00,0x00);                   // mov rdx, [rsp+0xB0] (5. Argument)
    PB(0x48,0xB8); a = (unsigned long long)(void*)PriceListFilter; memcpy(c + k, &a, 8); k += 8;
    PB(0xFF,0xD0);                                                 // call rax
    PB(0xF3,0x0F,0x6F,0x44,0x24,0x20, 0xF3,0x0F,0x6F,0x4C,0x24,0x30, 0xF3,0x0F,0x6F,0x54,0x24,0x40, 0xF3,0x0F,0x6F,0x5C,0x24,0x50);
    PB(0x48,0x83,0xC4,0x68, 0x41,0x59, 0x41,0x58, 0x5A, 0x59);     // add rsp / pop r9, r8, rdx, rcx
    PB(0x48,0xB8); a = (unsigned long long)(void*)&g_origPriceList; memcpy(c + k, &a, 8); k += 8;
    PB(0xFF,0x20);                                                 // jmp [rax]
    #undef PB
    memcpy(s, c, k); FlushInstructionCache(GetCurrentProcess(), s, k);
    return s;
}
// ---------------------------------------------------------------- 0.4.7: block truck purchases at customs
// A truck buys at customs directly while loading, without a storage slot (exe+6C7F7B..: customs house? -> price by border
// r8d = building+0x9EC (3 west, 4 east), good = [rax] after call exe+31AB0). Price <= 0 -> exe+6C8087
// (next good). A stub at exe+6C7FB3 jumps there for blocked good/border pairs as well.
#define RVA_LOADBUY  0x6C7FB3u
static const unsigned char kLoadBuySig[9] = { 0x48,0x8B,0x08, 0x41,0x83,0xF8,0x03, 0x75,0x07 };
typedef struct { unsigned char* rec; int side; int pad; } BlockEnt;
static BlockEnt g_block[64]; static volatile int g_blockN;
static volatile LONG64 g_buySkipped;
static void BlockTableUpdate(void)
{
    int n = 0;
    for (int k = 0; k < g_nOnly && n < 64; ++k) {
        if (g_only[k].side == 7) continue;
        unsigned char* rec = Resource(g_only[k].name); if (!rec) continue;
        g_block[n].rec = rec; g_block[n].side = g_only[k].side == 3 ? 4 : 3; ++n;
    }
    g_blockN = n;
}
static unsigned char* LoadBuyStub(void)
{
    unsigned char* s = H->allocNear(g_exe + RVA_LOADBUY, 160); if (!s) return 0;
    DWORD old; if (!VirtualProtect(s, 160, PAGE_EXECUTE_READWRITE, &old)) return 0;
    unsigned char c[160]; int k = 0; unsigned long long a;
    #define PB(...) do { const unsigned char _b[] = { __VA_ARGS__ }; memcpy(c + k, _b, sizeof _b); k += sizeof _b; } while (0)
    PB(0x48,0x8B,0x08);                                   // mov rcx, [rax]        (the good, as in the original)
    PB(0x41,0x52, 0x41,0x53);                             // push r10 / push r11
    PB(0x49,0xBA); a = (unsigned long long)(void*)&g_blockN; memcpy(c + k, &a, 8); k += 8;   // mov r10, &g_blockN
    PB(0x45,0x8B,0x1A);                                   // mov r11d, [r10]
    PB(0x49,0xBA); a = (unsigned long long)(void*)g_block; memcpy(c + k, &a, 8); k += 8;     // mov r10, g_block
    int loop = k;
    PB(0x45,0x85,0xDB);                                   // test r11d, r11d
    PB(0x74,0x00); int jz = k - 1;                        // jz notfound
    PB(0x49,0x3B,0x0A);                                   // cmp rcx, [r10]
    PB(0x75,0x06);                                        // jne next (+6)
    PB(0x45,0x3B,0x42,0x08);                              // cmp r8d, [r10+8]
    PB(0x74,0x00); int jeAt = k - 1;                    // je skip
    PB(0x49,0x83,0xC2,0x10);                              // next: add r10, 16
    PB(0x41,0xFF,0xCB);                                   // dec r11d
    PB(0xEB,0x00); c[k - 1] = (unsigned char)(loop - k);  // jmp loop
    c[jz] = (unsigned char)(k - (jz + 1));                // notfound:
    PB(0x41,0x5B, 0x41,0x5A);                             // pop r11 / pop r10
    PB(0x41,0x83,0xF8,0x03);                              // cmp r8d, 3
    PB(0x75,0x0E);                                        // jne -> ruble (+14)
    PB(0xFF,0x25,0,0,0,0); a = (unsigned long long)(g_exe + 0x6C7FBC); memcpy(c + k, &a, 8); k += 8;   // jmp 6C7FBC (dollars)
    PB(0xFF,0x25,0,0,0,0); a = (unsigned long long)(g_exe + 0x6C7FC3); memcpy(c + k, &a, 8); k += 8;   // jmp 6C7FC3 (roubles)
    c[jeAt] = (unsigned char)(k - (jeAt + 1));        // skip:
    PB(0x41,0x5B, 0x41,0x5A);                             // pop r11 / pop r10
    PB(0x49,0xBB); a = (unsigned long long)(void*)&g_buySkipped; memcpy(c + k, &a, 8); k += 8; // mov r11, &g_buySkipped
    PB(0xF0,0x49,0xFF,0x03);                              // lock inc qword [r11]
    PB(0xFF,0x25,0,0,0,0); a = (unsigned long long)(g_exe + 0x6C8087); memcpy(c + k, &a, 8); k += 8;   // jmp 6C8087 (next good)
    #undef PB
    memcpy(s, c, k); FlushInstructionCache(GetCurrentProcess(), s, k);
    return s;
}
static int LoadBuyPatch(void)
{
    unsigned char* site = g_exe + RVA_LOADBUY;
    if (!rd(site, 9) || memcmp(site, kLoadBuySig, 9)) return 0;
    unsigned char* st = LoadBuyStub(); if (!st) return 0;
    DWORD old; if (!VirtualProtect(site, 9, PAGE_EXECUTE_READWRITE, &old)) return 0;
    int rel = (int)(st - (site + 5)); site[0] = 0xE9; memcpy(site + 1, &rel, 4); for (int i = 5; i < 9; ++i) site[i] = 0x90;
    VirtualProtect(site, 9, old, &old); FlushInstructionCache(GetCurrentProcess(), site, 9);
    return 1;
}
static void CustDetour(void* w, void* b)
{
    InterlockedIncrement64(&g_cnt[4]);
    EnterCriticalSection(&g_L);
    Cache* c = GetCache((unsigned char*)b); int closed = c && c->customsClosed;
    LeaveCriticalSection(&g_L);
    if (!closed) g_origCust(w, b); else InterlockedIncrement64(&g_cnt[6]);
    if (g_nOnly) {
        EnterCriticalSection(&g_L);
        BlockTableUpdate();
        BorderGoods((unsigned char*)b);   // reads only through pointers checked by rd()
        LeaveCriticalSection(&g_L);
    }
}
// price pass: base_price rules act on the base the solver reads (and so run through every
// production chain), price rules on the result. The game's own base stays untouched.
static int RuleCurrency(Rule* r, int cur) { return !r->currency || r->currency == cur; }
// The game prices in two steps that always run as a pair: 0x2C4E90 (solver) then 0x2C5B00
// (final prices, overwrites +0x58/+0x5C). base_price is applied before the first step,
// the base is restored and price rules are applied after the second.
static float g_baseSaved[512][2]; static int g_baseN; static unsigned char* g_baseR;
// ---------------------------------------------------------------- 0.3.4: Inflation
// The economy tick exe+0x319760 moves the base prices (+0x78 RUB, +0x7C USD): fixed drift, chance
// and trade balance (0x3199D2..0x319A92), mirrored to +0x80/+0x84. We remember the base prices before it and
// scale the change afterwards: new = old * (1 + (game_factor - 1) * k), k from the "inflation" rules
// (mul 2 = doppelt so starke Bewegung, set 0 = Preise eingefroren, mul -1 = umgekehrt).
#define RVA_ECONOMY 0x319760u
static const unsigned char kEconSig[18] = { 0x48,0x8B,0xC4,0x56,0x57,0x41,0x54,0x41,0x56,0x41,0x57,0x48,0x81,0xEC,0xD0,0x00,0x00,0x00 };
typedef void (*t_Econ)(void*); static t_Econ g_origEcon;
static float g_econOld[512][4];
static void EconDetour(void* e)
{
    InterlockedIncrement64(&g_cnt[7]);
    unsigned char* r = 0; int n = g_hasInflRules ? Resources(&r) : 0;
    if (n > 512) n = 0;
    for (int i = 0; i < n; ++i) { float* x = (float*)(r + i * R_STRIDE + 0x78); for (int k = 0; k < 4; ++k) g_econOld[i][k] = x[k]; }
    g_origEcon(e);
    if (!n) return;
    EnterCriticalSection(&g_L);
    for (int i = 0; i < n; ++i) {
        unsigned char* x = r + i * R_STRIDE;
        for (int c = 0; c < 2; ++c) {            // 0 = USD (+0x78), 1 = RUB (+0x7C) - currency code 1 = usd, 2 = rub (0.4.6)
            float old = g_econOld[i][c], now = *(float*)(x + 0x78 + 4 * c);
            if (old <= 0 || now <= 0 || old == now) continue;
            double k = 1.0; int hit = 0;
            for (int q = 0; q < MAXRULES; ++q) { Rule* ru = &g_rules[q];
                if (!ru->used || ru->target != Z_INFLATION || (ru->res[0] && _stricmp(ru->res, (char*)x)) || !RuleCurrency(ru, c + 1)) continue;
                k = Apply(ru, k); hit = 1; }
            if (!hit) continue;
            double f = now / old, nf = 1.0 + (f - 1.0) * k;
            if (nf < 0.5) nf = 0.5; if (nf > 2.0) nf = 2.0;   // one tick may halve/double at most
            float fresh_v = (float)(old * nf);
            *(float*)(x + 0x78 + 4 * c) = fresh_v;
            float* mir = (float*)(x + 0x80 + 4 * c); if (*mir > 0) *mir = (float)(*mir * (fresh_v / now));
        }
    }
    LeaveCriticalSection(&g_L);
}

static void PriceDetour(void* world)
{
    InterlockedIncrement64(&g_cnt[3]);
    unsigned char* r = 0; int n = 0;
    EnterCriticalSection(&g_L);
    if (g_baseN) {   // previous pass never reached the final step: put the base back first
        for (int i = 0; i < g_baseN; ++i) { unsigned char* x = g_baseR + i * R_STRIDE; *(float*)(x + 0x78) = g_baseSaved[i][0]; *(float*)(x + 0x7C) = g_baseSaved[i][1]; }
        g_baseN = 0;
    }
    if (g_hasPriceRules && (n = Resources(&r)) > 0 && n <= 512) {
        int touched = 0;
        for (int i = 0; i < n; ++i) {
            unsigned char* x = r + i * R_STRIDE; g_baseSaved[i][0] = *(float*)(x + 0x78); g_baseSaved[i][1] = *(float*)(x + 0x7C);
            for (int k = 0; k < MAXRULES; ++k) { Rule* q = &g_rules[k];
                if (!q->used || q->target != Z_BASEPRICE || (q->res[0] && _stricmp(q->res, (char*)x))) continue;
                if (RuleCurrency(q, 1)) *(float*)(x + 0x78) = (float)Apply(q, *(float*)(x + 0x78));
                if (RuleCurrency(q, 2)) *(float*)(x + 0x7C) = (float)Apply(q, *(float*)(x + 0x7C));
                touched = 1; }
        }
        if (touched) { g_baseN = n; g_baseR = r; }
    }
    LeaveCriticalSection(&g_L);
    g_origPrice(world);
}
static void PriceFinalDetour(void* world)
{
    g_origPriceFinal(world);
    unsigned char* r = 0; int n;
    EnterCriticalSection(&g_L);
    if (g_baseN) {
        for (int i = 0; i < g_baseN; ++i) { unsigned char* x = g_baseR + i * R_STRIDE; *(float*)(x + 0x78) = g_baseSaved[i][0]; *(float*)(x + 0x7C) = g_baseSaved[i][1]; }
        g_baseN = 0;
    }
    if (g_hasPriceRules && (n = Resources(&r)) > 0 && n <= 512)
        for (int i = 0; i < n; ++i) {
            unsigned char* x = r + i * R_STRIDE;
            for (int kk = 0; kk < 2 * MAXRULES; ++kk) { int k = kk % MAXRULES; Rule* q = &g_rules[k];      // 0.14.0: first all factors, then set - a fixed price stays fixed
                if (q->hasSet != (kk >= MAXRULES)) continue;
                if (!q->used || q->target != Z_PRICE || (q->res[0] && _stricmp(q->res, (char*)x))) continue;
                // +0x58 = dollar, +0x5C = rouble (proof: the customs window shows $ from +0x60 = +0x58 * 0.95/1.05)
                // The price list in the customs window (+0x60 $, +0x64 rouble) is calculated by the game before us - take it along.
                if (RuleCurrency(q, 1)) { *(float*)(x + 0x58) = (float)Apply(q, *(float*)(x + 0x58)); *(float*)(x + 0x60) = *(float*)(x + 0x58) * (0.95f / 1.05f); }
                if (RuleCurrency(q, 2)) { *(float*)(x + 0x5C) = (float)Apply(q, *(float*)(x + 0x5C)); *(float*)(x + 0x64) = *(float*)(x + 0x5C) * (0.95f / 1.05f); } }
        }
    LeaveCriticalSection(&g_L);
}

// status line in the building window: the window fetches text 2011 ("no problems") with the
// building in r14; a naked stub on the GetString import keeps r14.
typedef wchar_t* (*t_GetString)(void* lang, int id); static t_GetString g_origGS;
unsigned long long g_luaR14, g_luaRdi, g_luaRbx, g_luaRsi, g_luaR15;
wchar_t* LuaGsDetour(void* lang, int id);
// save the caller's non-volatile registers: in window functions they often hold the building
extern unsigned long long scr_callerR13;   // filter_workshop.c: building of the window in r13
__attribute__((naked)) static void LuaGsStub(void) { __asm__ volatile("movq %r13, scr_callerR13(%rip)\n" "movq %r14, g_luaR14(%rip)\n" "movq %rdi, g_luaRdi(%rip)\n"
    "movq %rbx, g_luaRbx(%rip)\n" "movq %rsi, g_luaRsi(%rip)\n" "movq %r15, g_luaR15(%rip)\n" "jmp LuaGsDetour\n"); }
wchar_t* TitleOf(int id);                        // titles.c
static wchar_t* ReplLookup(int id, wchar_t* r);   // ui.c: text replacements from Lua
static wchar_t g_statusBuf[8][160]; static int g_statusSlot;
static void* volatile g_lang;                 // 0.5.3: the game's language object (for game_text)
wchar_t* LuaGsDetour(void* lang, int id)
{
    g_lang = lang;
    unsigned char* b = (unsigned char*)g_luaR14;
    wchar_t* r = g_origGS(lang, id);
    if (id < 0) { wchar_t* own = TitleOf(id); return own ? own : ReplLookup(id, r); }
    r = ReplLookup(id, r);
    if (id != 2011 || !b) return r;
    EnterCriticalSection(&g_L);
    if (IsBuilding(b)) {
        Cache* c = GetCache(b);
        if (c && c->status) {
            wchar_t* o = g_statusBuf[g_statusSlot++ & 7];
            MultiByteToWideChar(CP_UTF8, 0, g_rules[c->status - 1].text, -1, o, 159); o[159] = 0;
            r = o;
        }
    }
    LeaveCriticalSection(&g_L);
    return r;
}

// ---------------------------------------------------------------- 0.5.2: Zeitmessung (Ruckler suchen)
static double QpcMs(void) { static LARGE_INTEGER f; LARGE_INTEGER c; if (!f.QuadPart) QueryPerformanceFrequency(&f); QueryPerformanceCounter(&c); return (double)c.QuadPart * 1000.0 / (double)f.QuadPart; }
#define NTIME 48
typedef struct { char what[80]; double max, sum; int n; } TimeStat;
static TimeStat g_time[NTIME]; static int g_ntime; static double g_slowMs = 5.0;
static void TimeNote(const char* what, double ms)
{
    int i; for (i = 0; i < g_ntime; ++i) if (!strcmp(g_time[i].what, what)) break;
    if (i == g_ntime) { if (g_ntime >= NTIME) i = NTIME - 1; else { ++g_ntime; lstrcpynA(g_time[i].what, what, 80); g_time[i].max = g_time[i].sum = 0; g_time[i].n = 0; } }
    if (ms > g_time[i].max) g_time[i].max = ms; g_time[i].sum += ms; g_time[i].n++;
    if (ms >= g_slowMs) LOG("slow: %s %.1f ms", what, ms);
}
// ---------------------------------------------------------------- per-tick work: wear and research
typedef struct { unsigned char* b; double mach, wear; float machMul, wearMul; } WearEntry;
static WearEntry* g_wear; static int g_nwear; static LONG g_wearGen;
static void WearTick(void)
{
    if (!g_hasWearRules) { g_nwear = 0; return; }
    if (g_wearGen != g_gen) {   // rebuild the list of affected buildings once per day / rule change
        double t0 = QpcMs();
        g_wearGen = g_gen; g_nwear = 0;
        for (int i = 0; i < g_nsorted && g_nwear < 65536; ++i) {
            Cache* c = GetCache(g_sorted[i]);
            if (!c || (c->machMul == 1 && c->wearMul == 1)) continue;
            unsigned char* b = g_sorted[i]; if (!rd(b + B_WEAR, 0x18)) continue;
            WearEntry* e = &g_wear[g_nwear++];
            e->b = b; e->mach = *(double*)(b + B_MACHINE); e->wear = *(double*)(b + B_WEAR); e->machMul = c->machMul; e->wearMul = c->wearMul;
        }
        TimeNote("wear list rebuild (all buildings)", QpcMs() - t0);
    }
    for (int i = 0; i < g_nwear; ++i) {
        WearEntry* e = &g_wear[i]; unsigned char* b = e->b;
        if (!IsBuilding(b) || !rd(b + B_WEAR, 0x18)) continue;
        double* m = (double*)(b + B_MACHINE), *w = (double*)(b + B_WEAR);
        double dm = *m - e->mach, dw = *w - e->wear;
        if (dm < 0 && dm > -1000) *m = e->mach + dm * e->machMul;   // machine life goes down: scale the loss
        if (dw > 0 && dw < 0.5) *w = e->wear + dw * e->wearMul;     // building wear goes up: scale the gain
        if (*w < 0) *w = 0;
        if (*w > 1) *w = 1;
        e->mach = *m; e->wear = *w;
    }
}
// 0.5.12: material per research, booked continuously (research_material). Progress d costs d x total amount from the storage of the researching
// building and of the neighbours joined by a factory connection (these first). If something is missing, progress grows only in part or not at all.
static int Connected(unsigned char* b, unsigned char** out, int max); static int SumOutFn(unsigned char* p, unsigned char* st, void* u); static int TakeOutFn(unsigned char* p, unsigned char* st, void* u);
static int TakeFn(unsigned char* p, unsigned char* st, void* u);
typedef struct { char name[64]; int n; unsigned char* rec[6]; float t[6]; volatile int missing_; double will, gotten; } ResMat;
static ResMat g_rmat[256]; static int g_nrmat;
static ResMat* ResMatOf(const char* n) { for (int i = 0; i < g_nrmat; ++i) if (!strcmp(g_rmat[i].name, n)) return &g_rmat[i]; return 0; }
static double ResMatTake(ResMat* m, unsigned char* b, double d)
{
    unsigned char* g[32]; int n = Connected(b, g, 32), missing_ = -1; double q = 1, da[6], side_[6];
    for (int i = 0; i < m->n; ++i) {
        Amt a = { m->rec[i], 0, 0 }; ForSlots(b, SumFn, &a); Amt c = { m->rec[i], 0, 0 };
        for (int k = 0; k < n; ++k) ForSlots(g[k], SumOutFn, &c);
        side_[i] = c.sum; da[i] = a.sum + c.sum; double will = d * m->t[i];
        if (will > 0 && da[i] < will && da[i] / will < q) { q = da[i] / will; missing_ = i; }
    }
    if (q < 1e-3) q = 0;
    for (int i = 0; q > 0 && i < m->n; ++i) {
        double r = d * q * m->t[i], x = r < side_[i] ? r : side_[i];
        Amt a = { m->rec[i], x, 0 }; for (int k = 0; k < n && a.amount > 0; ++k) ForSlots(g[k], TakeOutFn, &a);
        Amt e = { m->rec[i], r - x, 0 }; if (e.amount > 0) ForSlots(b, TakeFn, &e);
    }
    m->missing_ = missing_; m->will += d; m->gotten += d * q; return d * q;
}
static float g_resLast[1024]; static int g_resLastN = -1;
// 0.14.3: how long a day of the calendar is. The game keeps no number for it. In one place (exe+0x3533E0) each step adds its game time to the clock of the
// day at world+0x5C4, and past 60 (exe+0x952064) the next day begins. Whatever makes the days longer or shorter has to change what arrives there. So this
// reads the clock and compares it with the game time of the same steps, asked for as the game does: C3D_TIMER::PowerTime through its import at exe+0x8B1030
// (production, research and people run on that). 1 = as in the game, 13 = days are 13 times as long, whichever plugin does it, also when it changes while playing.
static char g_rcal[16][48]; static int g_nRcal;
static double g_calLast = -1, g_calSum, g_dtSum, g_dayLen = 1; static int g_dayLenNew;
static int g_calDay, g_calN, g_dayKnown; static double g_calPrev, g_calDt;             // g_dayKnown: read at least once since this world was loaded
static void CalendarStep(int day, double clock, double now, double limit)      // now = game time of this step. The game moves the clock after this tick:
{                                                                              // what the clock has gained belongs to the step before
    double d = clock - g_calLast, dt = g_calDt; int skip = g_calLast < 0 || day != g_calDay || d < 0 || d > 5 || dt <= 0 || dt > 5;
    g_calLast = clock; g_calDay = day; g_calDt = now;
    if (skip) { g_calSum = g_dtSum = 0; g_calN = 0; return; }                  // a new day (the rest of the old one is dropped), another save, a pause
    g_calSum += d; g_dtSum += dt;
    if (++g_calN < 5 || g_dtSum < 0.3) return;
    double m = g_calSum > 1e-5 ? g_dtSum / g_calSum * limit / 60 : 0; g_calSum = g_dtSum = 0; g_calN = 0;
    if (m > 0.01 && m < 1000 && m > g_calPrev * 0.997 && m < g_calPrev * 1.003) {                    // twice the same
        double x = (double)(long long)(m * 100 + 0.5) / 100;                                      // the clock is a float: 12.9996 is 13
        if (x > g_dayLen * 0.99 && x < g_dayLen * 1.01 && g_dayKnown) x = g_dayLen;
        if (x != g_dayLen || !g_dayKnown) { g_dayLen = x; g_dayKnown = 1; g_dayLenNew = 1; }
    }
    g_calPrev = m;
}
static void CalendarTick(void)
{
    unsigned char* w = World(); void** slot = (void**)(g_exe + 0x8B1030); if (!rd(w + W_DAY, 16) || !rd(slot, 8) || !*slot) return;
    float limit = *(float*)(g_exe + 0x952064); if (!(limit > 0.1f && limit < 100000)) return;
    double dt = ((float (*)(void*, float, char, char))*slot)(g_exe + 0xA1EEF0, 0.001f, 0, 0);
    CalendarStep(Today(), *(float*)(w + 0x5C4), dt, limit);
    // 0.15.1: rules by education look at the workers again after 60 units of game time, not only when the date changes (longer calendar days)
    static double since; if (dt > 0 && dt < 60 && (since += dt) >= 60) { since = 0; InterlockedIncrement(&g_gen); }
}
static int ByCalendar(const char* n) { for (int i = 0; i < g_nRcal; ++i) if (!strncmp(n, g_rcal[i], strlen(g_rcal[i]))) return 1; return 0; }
static int g_doneQ[64]; static int g_nDone;
static void ResearchTick(void)
{
    int n; unsigned char* b = ResearchList(&n); if (!b || n > 1024) return;
    if (g_resLastN != n) { for (int i = 0; i < n; ++i) g_resLast[i] = *(float*)(b + i * RS_STRIDE + 0x120); g_resLastN = n; return; }
    for (int i = 0; i < n; ++i) {
        unsigned char* r = b + i * RS_STRIDE; float* p = (float*)(r + 0x120); float last = g_resLast[i];
        {   // 0.14.3: a new research gets half of the professors, the others teach (share at +0x11A8). Without student places nobody can be taught: all do research
            unsigned char* g = *(unsigned char**)(r + 0x128);
            if (g && *p < 1.0f && IsBuilding(g)) { unsigned char* ty = TypeOf(g); if (ty && rd(ty + 0xA24, 4) && *(int*)(ty + 0xA24) == 0 && *(int*)(ty + 0x368) == 27 && *(float*)(g + 0x11A8) != 1.0f) *(float*)(g + 0x11A8) = 1.0f; }
        }
        if (g_nRcal && *p > last && *p - last < 0.5f && ByCalendar((char*)r)) *p = (float)(last + (*p - last) / g_dayLen);
        if (*p > last && *p - last < 0.5f && g_hasResearchRules) {
            unsigned char* g = *(unsigned char**)(r + 0x128); unsigned char* t = IsBuilding(g) ? TypeOf(g) : 0;
            int nw = 0; float edu = t ? AvgEducation(g, &nw) : 0;
            double d = *p - last;
            for (int k = 0; k < MAXRULES; ++k) { Rule* q = &g_rules[k];
                if (!q->used || q->target != Z_RESEARCH) continue;
                if (q->research[0] && strcmp(q->research, (char*)r)) continue;
                if (q->category >= 0 && *(int*)(r + 0x40) != q->category) continue;
                if ((q->kind >= 0 || q->type[0] || q->name[0] || q->area[0] || q->tag[0] || q->eduBelow >= 0 || q->eduMin >= 0) && (!t || !RuleMatches(q, g, t, edu, nw > 0))) continue;
                d = Apply(q, d); }
            if (d < 0) d = 0;
            *p = (float)(last + d);
        }
        if (g_nrmat && *p > last && *p - last < 0.5f) {                                     // 0.5.12: Material
            unsigned char* g = *(unsigned char**)(r + 0x128); ResMat* m = g && IsBuilding(g) ? ResMatOf((char*)r) : 0;
            if (m) { double d = *p - last, x = ResMatTake(m, g, d); if (x < d) *p = (float)(last + x); }
        }
        if (last < 1.0f && *p >= 1.0f && g_nDone < 64) g_doneQ[g_nDone++] = i;
        g_resLast[i] = *p;
    }
}

// ---------------------------------------------------------------- notification, money, storage
#define RVA_NEW 0x890C14u
#define RVA_NOTEINIT 0x4EACF0u
#define RVA_VECINSERT 0x20F20u
#define RVA_NOTEDONE 0x4EAEB0u
typedef void* (*t_New)(size_t); typedef void (*t_NoteInit)(void*, void*);
typedef void (*t_VecInsert)(void*, void**, void*, void*, void**); typedef void (*t_NoteDone)(void*);
static int Notify(const char* cap8, const char* txt8, const char* pic)
{
    unsigned char* game = World();
    if (!rd(game + W_SCRIPTSTATE, 4) || *(int*)(game + W_SCRIPTSTATE) != -1) return 0;
    unsigned char* n = (unsigned char*)((t_New)(g_exe + RVA_NEW))(0x4340); if (!n) return 0;
    memset(n, 0, 0x4340);
    ((t_NoteInit)(g_exe + RVA_NOTEINIT))(game, n);
    MultiByteToWideChar(CP_UTF8, 0, cap8, -1, (wchar_t*)n, 255);
    MultiByteToWideChar(CP_UTF8, 0, txt8, -1, (wchar_t*)(n + 0x200), 1023);
    strncpy((char*)(n + 0x421C), pic && *pic ? pic : "notification/gov_industry.png", 120);
    void* out = 0; void* val = n;
    ((t_VecInsert)(g_exe + RVA_VECINSERT))(game + W_NOTES, &out, *(void**)(game + W_NOTES), 0, &val);
    *(unsigned long long*)(game + 0xD2C4) = 0; *(game + 0xD2C0) = 0;
    ((t_NoteDone)(g_exe + RVA_NOTEDONE))(game);
    return 1;
}
// finance window rows, monthly accumulators (USD, RUB float pairs); only confirmed ones
static int FinOffset(const char* k)
{
    if (!_stricmp(k, "vehicle_import")) return 0x18;   // world+0x11550
    if (!_stricmp(k, "vehicle_export")) return 0x20;   // world+0x11558
    return -1;
}
// visit every storage slot of a building: fn(slot, storage) returns non-zero to stop
static int TakeFn(unsigned char* p, unsigned char* st, void* u)
{
    Amt* a = (Amt*)u; (void)st; if (*(unsigned char**)p != a->rec || a->amount <= 0) return 0;
    float* c = (float*)(p + 8); double t = a->amount < *c ? a->amount : *c; *c -= (float)t; a->amount -= t; return a->amount <= 0;
}
// tonnes of a good that still fit, as the game counts: a tonne of each good takes its own share of the storage (factor of the good for this class, good+0xCC+class*0x20)
static double StorageRoom(unsigned char* st, unsigned char* rec)
{
    unsigned char** v = (unsigned char**)st; int k = *(int*)(st + ST_CLASS) * 0x20 + 0xCC; double cap = *(float*)(st + ST_CAP), used = 0; if (cap <= 0 || k < 0xCC || k > 0x37C || !rd(rec + k, 4)) return 0;
    if (v[0] && v[1] > v[0] && v[1] - v[0] <= 16 * 400 && rd(v[0], v[1] - v[0])) for (unsigned char* p = v[0]; p < v[1]; p += 16) { unsigned char* r = *(unsigned char**)p; float a = *(float*)(p + 8);
        if (a > 0 && rd(r + k, 4) && *(float*)(r + k) > 0) used += a / (cap * *(float*)(r + k)); }
    return used >= 1 ? 0 : cap * *(float*)(rec + k) * (1 - used);
}
static int PutFn(unsigned char* p, unsigned char* st, void* u)
{
    Amt* a = (Amt*)u; if (*(unsigned char**)p != a->rec || a->amount <= 0) return 0;
    double room = StorageRoom(st, a->rec); if (room <= 0) return 0;
    double t = a->amount < room ? a->amount : room; *(float*)(p + 8) += (float)t; a->amount -= t; return a->amount <= 0;
}
