// needs.c - own needs of the citizens (0.7.0), included by part_b.c
//
// Every round (3.63 days) the game makes a shopping list for each citizen (exe+0x878270, person+0x110 = count, entries from +0x118,
// 0x80 bytes each, at most 7) and settles it at the end of the free time (exe+0x87BE00). Shop (0x18A920) and target search (0x86B820) only
// compare the pointer of the good - an additional entry with an own good is therefore bought like clothes.
//   after the plan:        the level falls, a low level lowers happiness, an entry goes on the list if needed
//   before the settlement: the share that was bought raises the level
// Level per citizen: in the 4 unused bytes behind the kind of each list entry (person+0x124+0x80*k, padding of the structure):
//   upper 16 bits = id of the need, lower 16 bits = level. Children take over the level of their parents.
// Saved in <save>/needs.bin (same order of persons as in workers.bin).
#define W_PERSONS   0x12760
#define W_REACT     0x5F0           // reactions of unhappy citizens: 0 small, 1 adequate, 2 big
#define W_GOODSVEC  0x127D8         // waste composition per good: 4 consumer goods + "others" (exe+0x1B13A0)
#define P_HOME      0x20
#define P_CHILD     0xB0
#define P_PARENT    0xC8
#define P_NDEM      0x110
#define P_DEM       0x118
#define MAXNEED     6           // the seventh slot belongs to happy.c
#define MAXDEM      7
typedef struct {
    char id[32], res[32], icon[96]; wchar_t title[64], missing[64];     // missing: text in the list "Reasons for decrease"
    float amount, gain, decay, want, chance, start, low, unhappy, weight;
    float home[2];                                              // living_quality = { empty, full }: change of the living quality of the home, 0 at level 0.5
    struct { int idx; float ok, fail; } eff[5]; int neff;
    int active; unsigned key; unsigned char* rec;
    float avg; int persons;                                     // recalculated every second
    volatile LONG64 wished, buyers, missed, full; double bought; // since loading
    struct { volatile LONG n; float loss; } day[2]; int today;      // vain trips today and yesterday, happiness lost by them
} NeedDef;
static NeedDef g_need[MAXNEED]; static volatile int g_nneed;
static void (*g_origSettle)(void*, unsigned char*);
static struct { char* d; size_t n; } g_needFile;                  // needs.bin of the loaded save, until need_add wants it

static unsigned* NeedCell(unsigned char* p, int k) { return (unsigned*)(p + P_DEM + 0x80 * k + 0x0C); }
static float NeedGet(unsigned char* p, int k) { unsigned v = *NeedCell(p, k); return (v >> 16) == g_need[k].key ? (float)(v & 0xFFFF) / 65535.0f : -1.0f; }
static void NeedPut(unsigned char* p, int k, float v) { if (!(v > 0)) v = 0; if (v > 1) v = 1; *NeedCell(p, k) = g_need[k].key << 16 | (unsigned)(v * 65535.0f + 0.5f); }
static int NeedPersons(unsigned char*** out)
{
    unsigned char** v = (unsigned char**)(World() + W_PERSONS);
    if (!v[0] || v[1] < v[0] || v[1] - v[0] > 8 * 2000000) return 0;
    *out = (unsigned char**)v[0]; return (int)((v[1] - v[0]) / 8);
}
// The "other" goods have no waste composition in the original (the fifth vector stays empty because nobody ever buys such a thing).
// When several goods are bought, exe+0x1B13A0 reads it anyway -> crash. It gets the composition of clothes.
static void NeedWasteFix(unsigned char* w)
{
    SVec* v = (SVec*)(w + W_GOODSVEC), *o = v + 4, *q = v + 2; size_t max = 0;
    for (int i = 0; i < 4; ++i) { size_t n = v[i].b && v[i].e > v[i].b ? (size_t)(v[i].e - v[i].b) : 0; if (n > max) max = n; }
    if (!(q->b && (size_t)(q->e - q->b) == max)) for (int i = 0; i < 4; ++i) if (v[i].b && (size_t)(v[i].e - v[i].b) == max) q = v + i;
    size_t have = o->b && o->e > o->b ? (size_t)(o->e - o->b) : 0;
    if (!max || have == max || max >= 4096 || !g_malloc) return;
    unsigned char* nb = (unsigned char*)g_malloc(max); if (!nb) return; memcpy(nb, q->b, max);
    unsigned char* old = o->b; o->b = nb; o->e = o->c = nb + max; if (old && have && g_free) g_free(old);
    static int said; if (!said++) LOG("needs: waste of own goods set up (%d entries)", (int)(max / 16));
}
// 0.13.2: living quality by the average level of the residents. The game writes the living quality of every building in every step, so the averages are
// made once a second for all homes and only looked up there. Both under g_L.
#define NHOME 8192
static struct { unsigned char* b; float sum[MAXNEED]; int n[MAXNEED]; float mul; } g_home[NHOME]; static int g_homeN;
static int NeedHomeSlot(unsigned char* b, int add)
{
    unsigned h = (unsigned)((unsigned long long)b >> 4) * 2654435761u >> 19;
    for (int i = 0; i < NHOME; ++i) { int k = (h + i) % NHOME; if (g_home[k].b == b) return k; if (!g_home[k].b) { if (!add || g_homeN >= NHOME * 3 / 4) return -1; g_home[k].b = b; ++g_homeN; return k; } }
    return -1;
}
static int NeedHomeOn(int k) { return g_need[k].active && (g_need[k].home[0] != 0 || g_need[k].home[1] != 0); }
static float NeedHomeShare(int k, float v) { return v < 0.5f ? g_need[k].home[0] * (1 - 2 * v) : g_need[k].home[1] * (2 * v - 1); }
static float NeedHomeMul(unsigned char* b) { int k = NeedHomeSlot(b, 0); return k >= 0 ? g_home[k].mul : 1; }
static void NeedHomeReset(void) { if (g_homeN) memset(g_home, 0, sizeof g_home); g_homeN = 0; }
static void NeedHomeCount(unsigned char** v, int np)
{
    int on = 0; for (int k = 0; k < g_nneed; ++k) on |= NeedHomeOn(k); NeedHomeReset(); g_needHome = on; if (!on) return;
    for (int i = 0; i < np; ++i) {
        unsigned char* p = v[i]; if (!p || *(int*)(p + 0x71C)) continue; unsigned char* h = *(unsigned char**)(p + P_HOME); if (!h) continue; int q = -1;
        for (int k = 0; k < g_nneed; ++k) { float x; if (!NeedHomeOn(k) || (x = NeedGet(p, k)) < 0) continue; if (q < 0 && (q = NeedHomeSlot(h, 1)) < 0) break; g_home[q].sum[k] += x; g_home[q].n[k]++; }
    }
    for (int i = 0; i < NHOME; ++i) if (g_home[i].b) { float m = 1; for (int k = 0; k < g_nneed; ++k) if (g_home[i].n[k]) m *= 1 + NeedHomeShare(k, g_home[i].sum[k] / g_home[i].n[k]); g_home[i].mul = m; }
}
static int NeedHomeKind(unsigned char* p) { unsigned char* h = *(unsigned char**)(p + P_HOME); unsigned char* t = h ? *(unsigned char**)(h + B_TYPE) : 0; return t ? *(int*)(t + T_KIND) : -1; }
static float NeedStart(int k) { return g_need[k].start + (GvRnd() - 0.5f) * 0.3f; }
#include "happy.c"
// after exe+0x878270: the list of this round is ready
static void NeedPlan(unsigned char* w, unsigned char* p)
{
    int nn = g_nneed; if (!nn || !p || *(int*)(p + 0x71C) || *(int*)(p + 0x748)) return;
    unsigned char* par = *(unsigned char**)(p + P_PARENT); int kind = NeedHomeKind(p), first = (int)(GvRnd() * nn);
    int c = *(int*)(p + P_NDEM), isIll = 0; if (c < 0 || c > MAXDEM) return;
    for (int i = 0; i < c; ++i) if (*(int*)(p + P_DEM + 0x80 * i + 8) == 10) isIll = 1;
    for (int j = 0; j < nn; ++j) {
        int k = (first + j) % nn; NeedDef* n = &g_need[k]; if (!n->active) continue;
        if (par) { float q = NeedGet(par, k); if (q >= 0) NeedPut(p, k, q); else if (NeedGet(p, k) < 0) NeedPut(p, k, NeedStart(k)); continue; }
        float v = NeedGet(p, k); if (v < 0) v = NeedStart(k);
        if (kind == 0x4A || kind == 0x4C || kind < 0) { NeedPut(p, k, v); continue; }        // orphanage, prison: paused
        v -= n->decay; if (v < 0) v = 0; NeedPut(p, k, v);
        if (v < n->low && n->unhappy > 0 && !g_hp.on) {
            int r = *(int*)(w + W_REACT); float d = n->unhappy * (r == 0 ? 0.5f : r == 2 ? 1.3f : 1.0f) * (n->low - v) / n->low;
            float* h = (float*)(p + 0xD8); *h = *h > d ? *h - d : 0;
            for (int i = 0; i < 3; ++i) { unsigned char* ch = *(unsigned char**)(p + P_CHILD + 8 * i); if (ch) { h = (float*)(ch + 0xD8); *h = *h > d ? *h - d : 0; } }
        }
        if (isIll || !n->rec || v >= n->want || GvRnd() >= n->chance) continue;
        if (c >= MAXDEM) { InterlockedIncrement64(&n->full); continue; }
        int kids = 0; for (int i = 0; i < 3; ++i) if (*(unsigned char**)(p + P_CHILD + 8 * i)) ++kids;
        unsigned char* e = p + P_DEM + 0x80 * c; float a = n->amount * (1 + 0.25f * kids);
        *(float*)e = a; *(float*)(e + 4) = a; *(int*)(e + 8) = 2; *(unsigned char**)(e + 0x10) = n->rec;
        for (int i = 0; i < 5; ++i) {
            int on = i < n->neff;
            *(int*)(e + 0x18 + 4 * i) = on ? n->eff[i].idx : 14; *(float*)(e + 0x38 + 4 * i) = on ? n->eff[i].ok : 0;
            *(int*)(e + 0x4C + 4 * i) = on ? n->eff[i].idx : 14; *(float*)(e + 0x6C + 4 * i) = on ? n->eff[i].fail : 0;
            e[0x2C + i] = 0; e[0x60 + i] = 0; e[0x31 + i] = e[0x65 + i] = on && kids > 0;     // also acts on the children
        }
        *(int*)(p + P_NDEM) = ++c; InterlockedIncrement64(&n->wished);
    }
}
// a citizen came home without the good: what it costs him (share 0..1), for the display
static void NeedVain(NeedDef* n, int k, unsigned char* p)
{
    float v = NeedGet(p, k), d = 0; if (v < 0) v = n->start;
    if (g_hp.on) { float ws = 0; for (int i = 0; i < HC_N; ++i) ws += g_hp.wt[i]; for (int i = 0; i < g_nneed; ++i) if (g_need[i].active) ws += g_need[i].weight;
        if (ws > 0) d = g_hp.speed * 0.01f * g_hp.pt[HP_COMFORT] * n->weight / ws * (1 - Cl01(v / g_hp.full)); }
    else { for (int i = 0; i < n->neff; ++i) if (n->eff[i].idx == 0) d += n->eff[i].fail; if (v < n->low) d += n->unhappy * (n->low - v) / n->low; }
    InterlockedIncrement(&n->day[0].n); n->day[0].loss += d;
}
// before exe+0x87BE00: settle at the end of the free time
static void SettleDetour(void* w, unsigned char* p)
{
    int nn = g_nneed;
    if (g_hpTest & 4 && p) { unsigned char* meat = Resource("meat"), *el = Resource("eletronics"); int c = *(int*)(p + P_NDEM);      // test: only food, clothes, doctor
        for (int i = 0; i < c && i < MAXDEM; ++i) { unsigned char* e = p + P_DEM + 0x80 * i; int kd = *(int*)(e + 8); unsigned char* r = *(unsigned char**)(e + 0x10); int own = 0; for (int k = 0; k < nn; ++k) own |= r && g_need[k].rec == r;
            if ((kd >= 3 && kd <= 6) || (kd < 3 && r && (r == meat || r == el || own))) *(float*)e = *(float*)(e + 4); } }
    if (p) NeedWasteFix((unsigned char*)w);                                            // also without need_add: the good may still be on lists
    if (nn && p && !*(int*)(p + 0x71C)) {
        int c = *(int*)(p + P_NDEM); if (c > MAXDEM) c = MAXDEM;
        for (int i = 0; i < c; ++i) {
            unsigned char* e = p + P_DEM + 0x80 * i; if (*(int*)(e + 8) != 2) continue;
            unsigned char* rec = *(unsigned char**)(e + 0x10); if (!rec) continue;
            for (int k = 0; k < nn; ++k) { NeedDef* n = &g_need[k]; if (n->rec != rec) continue;
                float tot = *(float*)(e + 4), rest = *(float*)e; if (rest < 0) rest = 0; if (!(tot > 0)) break;
                float f = (tot - rest) / tot; if (f > 1) f = 1;
                if (f > 0.05f) { float v = NeedGet(p, k); NeedPut(p, k, (v < 0 ? NeedStart(k) : v) + n->gain * f); n->bought += tot * f; InterlockedIncrement64(&n->buyers); }
                else { InterlockedIncrement64(&n->missed); NeedVain(n, k, p); }
                break; }
        }
    }
    if (!HappyFor(p)) { g_origSettle(w, p); return; }
    HSave hs; HappyPrep(p); HappyKeep(&hs, p); g_origSettle(w, p); HappyBack(&hs); HappyStep((unsigned char*)w, p);
}
static void NeedTick(void)                                      // game tick, at most once per second
{
    static DWORD last; if (!g_nneed || GetTickCount() - last < 1000) return; last = GetTickCount();
    unsigned char** v; int np = NeedPersons(&v), day = Today();
    for (int k = 0; k < g_nneed; ++k) {
        NeedDef* n = &g_need[k]; if (n->today != day) { n->day[1].n = n->day[0].n; n->day[1].loss = n->day[0].loss; n->day[0].n = 0; n->day[0].loss = 0; n->today = day; }
        unsigned char* r = Resource(n->res);
        if (r != n->rec) { n->rec = r; if (r) LOG("need %s: resource %s found", n->id, n->res); else LOG("need %s: resource %s is gone", n->id, n->res); }
        double s = 0; int c = 0;
        for (int i = 0; i < np; ++i) { if (!v[i] || *(int*)(v[i] + 0x71C)) continue; float x = NeedGet(v[i], k); if (x >= 0) { s += x; ++c; } }
        n->avg = c ? (float)(s / c) : 0; n->persons = c;
    }
    NeedHomeCount(v, np);
}
// ---------------------------------------------------------------- saving
static void NeedSave(const char* dir)
{
    HappySave(dir);
    size_t l = strlen(dir); if (l >= 8 && !strcmp(dir + l - 8, "\\_reload")) return; char p[MAX_PATH * 2]; snprintf(p, sizeof p, "%s\\needs.bin", dir);
    unsigned char** v; int np = NeedPersons(&v), nn = g_nneed; if (!nn || np <= 0) { DeleteFileA(p); return; }
    FILE* f = fopen(p, "wb"); if (!f) { LOG("could not write %s", p); return; }
    unsigned short* q = (unsigned short*)malloc((size_t)np * nn * 2 + 2);
    if (q) { for (int i = 0; i < np; ++i) for (int k = 0; k < nn; ++k) { float x = v[i] ? NeedGet(v[i], k) : -1; q[i * nn + k] = x < 0 ? 0xFFFF : (unsigned short)(x * 65534.0f + 0.5f); }
        int h[2] = { nn, np }; fwrite("WRN1", 4, 1, f); fwrite(h, 4, 2, f);
        for (int k = 0; k < nn; ++k) fwrite(g_need[k].id, 32, 1, f);
        fwrite(q, 2, (size_t)np * nn, f); free(q); LOG("needs saved: %d citizens, %d need(s)", np, nn); }
    fclose(f);
}
static void NeedFileRead(const char* dir)
{
    HappyFileRead(dir);
    free(g_needFile.d); g_needFile.d = 0; g_needFile.n = 0;
    char p[MAX_PATH * 2]; snprintf(p, sizeof p, "%s\\needs.bin", dir); FILE* f = fopen(p, "rb"); if (!f) return;
    fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
    if (n > 12 && n < (64 << 20) && (g_needFile.d = (char*)malloc(n))) { if (fread(g_needFile.d, 1, n, f) == (size_t)n) g_needFile.n = n; else { free(g_needFile.d); g_needFile.d = 0; } }
    fclose(f);
}
static void NeedRestore(int k)
{
    if (!g_needFile.d || g_needFile.n < 12 || memcmp(g_needFile.d, "WRN1", 4)) return;
    int nn = *(int*)(g_needFile.d + 4), np = *(int*)(g_needFile.d + 8), s = -1;
    if (nn < 1 || nn > 64 || np < 1 || g_needFile.n < 12 + 32 * (size_t)nn + 2 * (size_t)nn * np) { LOG("needs.bin is damaged - ignored"); return; }
    for (int i = 0; i < nn; ++i) if (!strncmp(g_needFile.d + 12 + 32 * i, g_need[k].id, 32)) s = i;
    unsigned char** v; int cur = NeedPersons(&v), d = cur - np; if (s < 0) return;
    if (d < 0 || d > 200) { LOG("need %s: %d citizens now, %d in needs.bin - levels start new", g_need[k].id, cur, np); return; }  // new persons are appended at the end
    const unsigned short* q = (const unsigned short*)(g_needFile.d + 12 + 32 * nn); int c = 0;
    for (int i = 0; i < np; ++i) if (v[i] && q[i * nn + s] != 0xFFFF) { NeedPut(v[i], k, q[i * nn + s] / 65534.0f); ++c; }
    LOG("need %s: level of %d citizens restored", g_need[k].id, c);
}
// ---------------------------------------------------------------- Lua
static float NeedNum(lua_State* s, int t, const char* k, float before_, float mn, float mx)
{
    lua_getfield(s, t, k); float v = before_;
    if (!lua_isnil(s, -1)) { if (!lua_isnumber(s, -1)) luaL_error(s, "need: %s must be a number", k); v = (float)lua_tonumber(s, -1); if (!(v >= mn && v <= mx)) luaL_error(s, "need: %s must be %f to %f", k, (double)mn, (double)mx); }
    lua_pop(s, 1); return v;
}
static void NeedFields(lua_State* s, int t, NeedDef* n)
{
    static const char* kSt[] = { "happiness", "food", "health", "loyalty", "alcohol", "culture", "sport", "religion", "clothes", "electronics", 0 };
    n->amount = NeedNum(s, t, "amount", n->amount, 0.00001f, 10); n->gain = NeedNum(s, t, "gain", n->gain, 0.01f, 1); n->decay = NeedNum(s, t, "decay", n->decay, 0, 1);
    n->want = NeedNum(s, t, "want", n->want, 0, 1); n->chance = NeedNum(s, t, "chance", n->chance, 0, 1); n->start = NeedNum(s, t, "start", n->start, 0, 1);
    n->low = NeedNum(s, t, "low", n->low, 0.01f, 1); n->unhappy = NeedNum(s, t, "unhappy", n->unhappy, 0, 1); n->weight = NeedNum(s, t, "weight", n->weight, 0, 100);
    lua_getfield(s, t, "living_quality");
    if (!lua_isnil(s, -1)) { if (!lua_istable(s, -1)) luaL_error(s, "need: living_quality = { empty, full } expected, for example { -0.05, 0.10 }");
        for (int i = 0; i < 2; ++i) { lua_rawgeti(s, -1, i + 1); float v = (float)lua_tonumber(s, -1); lua_pop(s, 1); if (!(v >= -0.5f && v <= 1)) luaL_error(s, "need: living_quality must be -0.5 to 1"); n->home[i] = v; } }
    lua_pop(s, 1);
    lua_getfield(s, t, "active"); if (!lua_isnil(s, -1)) n->active = lua_toboolean(s, -1); lua_pop(s, 1);
    char b[96]; OptStr(s, t, "icon", b, sizeof b); if (b[0]) strcpy(n->icon, b);
    lua_getfield(s, t, "title"); if (lua_isstring(s, -1)) { wchar_t z[64]; z[0] = 0; MultiByteToWideChar(CP_UTF8, 0, lua_tostring(s, -1), -1, z, 64); z[63] = 0; wcscpy(n->title, z); } lua_pop(s, 1);
    lua_getfield(s, t, "missing"); if (lua_isstring(s, -1)) { wchar_t z[64]; z[0] = 0; MultiByteToWideChar(CP_UTF8, 0, lua_tostring(s, -1), -1, z, 64); z[63] = 0; wcscpy(n->missing, z); } lua_pop(s, 1);
    lua_getfield(s, t, "effects");
    if (lua_istable(s, -1)) { int e = lua_gettop(s), c = 0;
        for (int i = 0; kSt[i]; ++i) { lua_getfield(s, e, kSt[i]);
            if (!lua_isnil(s, -1)) { if (c >= 5) luaL_error(s, "need: at most 5 effects"); if (!lua_istable(s, -1)) luaL_error(s, "need: effects.%s = { gain, loss } expected", kSt[i]);
                lua_rawgeti(s, -1, 1); lua_rawgeti(s, -2, 2); n->eff[c].idx = i; n->eff[c].ok = (float)lua_tonumber(s, -2); n->eff[c].fail = (float)lua_tonumber(s, -1); ++c; lua_pop(s, 2); }
            lua_pop(s, 1); }
        n->neff = c; }
    lua_pop(s, 1);
}
static int NeedFind(const char* id) { for (int i = 0; i < g_nneed; ++i) if (!strcmp(g_need[i].id, id)) return i; return -1; }
// need_add{ id=, resource=, title=, icon=, amount=, gain=, decay=, want=, chance=, start=, low=, unhappy=, effects={ happiness={gain, loss} }, active= }
static int l_need_add(lua_State* s)
{
    luaL_checktype(s, 1, LUA_TTABLE); NeedDef n; memset(&n, 0, sizeof n);
    OptStr(s, 1, "id", n.id, sizeof n.id); OptStr(s, 1, "resource", n.res, sizeof n.res);
    if (!n.id[0]) return luaL_error(s, "need_add: id is missing"); if (!n.res[0]) return luaL_error(s, "need_add: resource is missing");
    if (NeedFind(n.id) >= 0) return luaL_error(s, "need_add: '%s' exists already", n.id);
    for (int i = 0; i < g_nneed; ++i) if (!_stricmp(g_need[i].res, n.res)) return luaL_error(s, "need_add: resource '%s' already belongs to need '%s'", n.res, g_need[i].id);
    if (g_nneed >= MAXNEED) return luaL_error(s, "need_add: at most %d needs", MAXNEED);
    if (!g_origSettle) return luaL_error(s, "need_add: not available with this game version");
    n.amount = 0.005f; n.gain = 0.5f; n.decay = 0.007f; n.want = 0.7f; n.chance = 0.35f; n.start = 0.6f; n.low = 0.3f; n.unhappy = 0.01f; n.weight = 1; n.active = 1;
    snprintf(n.icon, sizeof n.icon, "editor/status_%s.png", n.id); MultiByteToWideChar(CP_UTF8, 0, n.id, -1, n.title, 32);
    NeedFields(s, 1, &n);
    unsigned h = 2166136261u; for (char* c = n.id; *c; ++c) h = (h ^ (unsigned char)*c) * 16777619u; n.key = ((h ^ h >> 16) & 0x7FFF) | 0x4000;
    n.rec = Resource(n.res); if (!n.rec) LOG("need %s: the game has no resource '%s' (resources.ini) - nobody can buy it", n.id, n.res);
    g_need[g_nneed] = n; NeedRestore(g_nneed); g_nneed++;
    lua_pushstring(s, n.id); return 1;
}
static int l_need_set(lua_State* s)
{
    int k = NeedFind(luaL_checkstring(s, 1)); if (k < 0) return luaL_error(s, "need_set: '%s' does not exist", lua_tostring(s, 1));
    luaL_checktype(s, 2, LUA_TTABLE); NeedDef n = g_need[k]; NeedFields(s, 2, &n);
    NeedDef* d = &g_need[k]; d->amount = n.amount; d->gain = n.gain; d->decay = n.decay; d->want = n.want; d->chance = n.chance; d->start = n.start; d->low = n.low; d->unhappy = n.unhappy; d->weight = n.weight; d->home[0] = n.home[0]; d->home[1] = n.home[1];
    d->active = n.active; memcpy(d->icon, n.icon, sizeof d->icon); memcpy(d->title, n.title, sizeof d->title); memcpy(d->missing, n.missing, sizeof d->missing); memcpy(d->eff, n.eff, sizeof d->eff); d->neff = n.neff; return 0;
}
static float NeedAvgOf(int k, unsigned char** v, int n, int* cnt) { double s = 0; int c = 0; for (int i = 0; i < n; ++i) { if (!v[i]) continue; float x = NeedGet(v[i], k); if (x >= 0) { s += x; ++c; } } if (cnt) *cnt = c; return c ? (float)(s / c) : -1; }
// need_info(id[, building]) -> { level, citizens, wished, buyers, missed, full, bought }
static int l_need_info(lua_State* s)
{
    int k = NeedFind(luaL_checkstring(s, 1)); if (k < 0) { lua_pushnil(s); return 1; } NeedDef* n = &g_need[k]; float a = n->avg; int c = n->persons;
    if (!lua_isnoneornil(s, 2)) { unsigned char* b = ToB(s, 2); unsigned char** v = (unsigned char**)(b + B_WORKERS);
        c = 0; a = -1; if (rd(v, 16) && v[0] && v[1] >= v[0] && v[1] - v[0] < 8 * 20000 && rd(v[0], v[1] - v[0])) a = NeedAvgOf(k, (unsigned char**)v[0], (int)((v[1] - v[0]) / 8), &c); if (a < 0) a = 0; }
    lua_newtable(s);
    if (!lua_isnoneornil(s, 2) && c && NeedHomeOn(k)) { lua_pushnumber(s, NeedHomeShare(k, a)); lua_setfield(s, -2, "living_quality"); }
    lua_pushnumber(s, a); lua_setfield(s, -2, "level"); lua_pushinteger(s, c); lua_setfield(s, -2, "citizens");
    lua_pushinteger(s, n->wished); lua_setfield(s, -2, "wished"); lua_pushinteger(s, n->buyers); lua_setfield(s, -2, "buyers");
    lua_pushinteger(s, n->missed); lua_setfield(s, -2, "missed"); lua_pushinteger(s, n->full); lua_setfield(s, -2, "full");
    lua_pushnumber(s, n->bought); lua_setfield(s, -2, "bought"); lua_pushboolean(s, n->rec != 0); lua_setfield(s, -2, "available"); lua_pushboolean(s, n->active); lua_setfield(s, -2, "active");
    return 1;
}
static int l_need_list(lua_State* s)                               // active needs { id, title, icon }
{
    lua_newtable(s); int c = 0;
    for (int k = 0; k < g_nneed; ++k) { if (!g_need[k].active) continue; char u[200]; WideCharToMultiByte(CP_UTF8, 0, g_need[k].title, -1, u, sizeof u, 0, 0);
        lua_newtable(s); lua_pushstring(s, g_need[k].id); lua_setfield(s, -2, "id"); lua_pushstring(s, u); lua_setfield(s, -2, "title"); lua_pushstring(s, g_need[k].icon); lua_setfield(s, -2, "icon"); lua_rawseti(s, -2, ++c); }
    return 1;
}
// debug_need_shop(b, good, amount[, only]): tests only - the shop gets a shelf for the good; only=true empties all other shelves
static int l_debug_need_shop(lua_State* s)
{
    RdFlush(); unsigned char* b = ToB(s, 1); unsigned char* r = Resource(luaL_checkstring(s, 2)); float a = (float)luaL_checknumber(s, 3); int only_ = lua_toboolean(s, 4), k = 0;
    if (!r) return luaL_error(s, "resource"); unsigned char** sv = (unsigned char**)(b + B_STORAGES);
    for (unsigned char* st = sv[0]; st < sv[1]; st += ST_STRIDE) {
        SVec* v1 = (SVec*)st, *v2 = (SVec*)(st + ST_SLOTS2); if (*(int*)(st + ST_CLASS) != 0) { if (only_) for (unsigned char* q = v1->b; q < v1->e; q += 16) *(float*)(q + 8) = 0; continue; }
        if (only_) for (unsigned char* q = v1->b; q < v1->e; q += 16) if (*(unsigned char**)q != r) *(float*)(q + 8) = *(float*)(q + 12) = 0;
        if (SlotIdx(v1, r) == -1 && SlotIdx(v2, r) == -1 && SlotPush(v2, r)) { SlotPush(v1, r); }
        int i = SlotIdx(v1, r); if (i >= 0) { *(float*)(v1->b + 16 * i + 8) = a; ++k; }
    }
    RdFlush(); lua_pushinteger(s, k); return 1;
}
static int l_debug_need_people(lua_State* s)                       // first n persons: id, age, level, parents, list
{
    unsigned char** v; int np = NeedPersons(&v), n = (int)luaL_optinteger(s, 1, 5), ab = (int)luaL_optinteger(s, 2, 0); luaL_Buffer b; luaL_buffinit(s, &b); char z[300];
    for (int i = ab; i < np && i < ab + n; ++i) { unsigned char* p = v[i]; snprintf(z, sizeof z, "%d id=%d age=%.1f par=%d need=%.3f h=%.3f list:", i, *(int*)p, *(float*)(p + 0xD4), *(void**)(p + P_PARENT) != 0, g_nneed ? NeedGet(p, 0) : -9, *(float*)(p + 0xD8)); luaL_addstring(&b, z);
        for (int j = 0; j < *(int*)(p + P_NDEM) && j < 7; ++j) { unsigned char* e = p + P_DEM + 0x80 * j; unsigned char* r = *(unsigned char**)(e + 0x10); snprintf(z, sizeof z, " %d:%s %.5f/%.5f", *(int*)(e + 8), r ? (char*)r : "-", *(float*)e, *(float*)(e + 4)); luaL_addstring(&b, z); }
        luaL_addstring(&b, "\n"); }
    int bad = 0; for (int i = 0; i < np; ++i) if (*(int*)v[i] != i) ++bad; snprintf(z, sizeof z, "persons %d, id != index: %d", np, bad); luaL_addstring(&b, z);
    luaL_pushresult(&b); return 1;
}
// ---------------------------------------------------------------- display (drawn by window.dll)
static int nv_count(void) { return g_nneed; }
static int nv_active(int k) { return k < g_nneed && g_need[k].active; }
static const char* nv_icon(int k) { return g_need[k].icon; }
static const wchar_t* nv_title(int k) { return g_need[k].title; }
static float nv_person(int k, void* q)
{
    unsigned char* p = (unsigned char*)q; if (k >= g_nneed || !p || *(int*)(p + 0x71C)) return -1;
    float v = NeedGet(p, k); if (v >= 0) return v; p = *(unsigned char**)(p + P_PARENT); v = p ? NeedGet(p, k) : -1; return v >= 0 ? v : g_need[k].start;
}
static float nv_list(int k, void* vec) { unsigned char** v = (unsigned char**)vec; if (k >= g_nneed || !v[0] || v[1] <= v[0]) return -1; return NeedAvgOf(k, (unsigned char**)v[0], (int)((v[1] - v[0]) / 8), 0); }
static float nv_all(int k) { return k < g_nneed && g_need[k].persons ? g_need[k].avg : -1; }
static int nv_reason(int k, const wchar_t** text, float* percent, int* cases)
{
    if (k >= g_nneed) return 0; NeedDef* n = &g_need[k]; int c = n->day[0].n + n->day[1].n; float l = n->day[0].loss + n->day[1].loss; if (c <= 0) return 0;
    *text = n->missing[0] ? n->missing : n->title; *percent = l * 100 / c; *cases = c; return *percent > 0.09f;
}
static void* nv_good(int k) { return k < g_nneed ? g_need[k].rec : 0; }
static const NeedsView kNeedsView = { nv_count, nv_active, nv_icon, nv_title, nv_person, nv_list, nv_all };
static void NeedInstall(void)
{
    static const unsigned char sig[14] = { 0x48,0x8B,0xC4,0x55,0x56,0x57,0x41,0x54,0x41,0x55,0x41,0x56,0x41,0x57 };
    if (!g_origPlan || !H->installInlineHook(g_exe + 0x87BE00, (void*)SettleDetour, (void**)&g_origSettle, sig, sizeof sig, "lua daily needs")) { g_origSettle = 0; LOG("citizens' shopping not hooked - need_add off"); }
    HappyInstall();
}
