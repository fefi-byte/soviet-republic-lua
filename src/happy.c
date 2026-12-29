// happy.c - happiness from supply (0.9.0), included by needs.c
//
// In the original, happiness is a running total: every round something is added or taken away, no matter how high it is. A balance slightly
// above zero ends at the upper limit, slightly below zero at flight. With happiness_model{} every citizen gets a target value instead,
// made from what they are supplied with (fixed sum: basic supply + power + comforts = 100), and moves a little towards it every round.
//   exe+0x878270 / 0x87BE00  plan and settlement: their changes to happiness are discarded, then the target acts
//   exe+0x1D5360             missing power in the building: the shortage is measured, the deduction is dropped
// Water stays exactly as in the original: deductions from happiness and health, plants without water work at 30 %.
//   exe+0x4E8660             radio/TV: still raises culture, sport, loyalty and so on, but no longer happiness directly
// Cold, crime, courts and missing water still act directly; the target pulls back afterwards.
#define P_HAPPY  0xD8
#define HMEMKEY  0x2A5Cu            // memory of meat/pub per citizen: padding bytes of the last list entry (number 6)
enum { HC_MEAT, HC_PUB, HC_CULTURE, HC_SPORT, HC_RELIGION, HC_ELECTRONICS, HC_N };
static const char* const kHc[HC_N] = { "meat", "pub", "culture", "sport", "religion", "electronics" };
enum { HP_FOOD, HP_MEDICINE, HP_CLOTHES, HP_POWER, HP_COMFORT, HP_N };
static const char* const kHp[HP_N] = { "food", "medicine", "clothes", "power", "comfort" };
static struct { int on; float pt[HP_N], wt[HC_N], speed, disloyal, base, full, gate; } g_hp;
static int g_hpHook; static unsigned char* g_hpMeat;
static void (*g_origRadio)(void*, void*, unsigned char*, float);
static void (*g_origShort)(void*, unsigned char*, char);
static struct { char* d; size_t n; } g_hpFile;

static float NeedNum(lua_State* s, int t, const char* k, float before_, float mn, float mx);
static int HappyFor(unsigned char* p);
static float Cl01(float v) { return v > 0 ? v < 1 ? v : 1 : 0; }
// ---- memory per citizen
static unsigned* HMem(unsigned char* p) { return (unsigned*)(p + P_DEM + 0x80 * 6 + 0x0C); }
static float HMemGet(unsigned char* p, int i) { unsigned v = *HMem(p); return (v >> 16) == HMEMKEY ? (float)(v >> (8 * i) & 0xFF) / 255.0f : -1; }
static void HMemPut(unsigned char* p, float a, float b) { *HMem(p) = HMEMKEY << 16 | (unsigned)(Cl01(b) * 255 + 0.5f) << 8 | (unsigned)(Cl01(a) * 255 + 0.5f); }
// ---- supply per building (moving average)
#define HBN 32768
static struct { void* volatile b; float pow; double t; } g_hb[HBN];
static int HbFind(void* b, int add)
{
    unsigned h = (unsigned)((ULONG_PTR)b >> 4) * 2654435761u >> 17;
    for (int i = 0; i < 64; ++i, h = (h + 1) % HBN) {
        void* q = g_hb[h].b; if (q == b) return (int)h; if (q) continue; if (!add) return -1;
        g_hb[h].pow = -1; g_hb[h].t = 0; q = InterlockedCompareExchangePointer(&g_hb[h].b, b, 0); if (!q || q == b) return (int)h; }
    return -1;
}
static float g_hpFast = 1; static int g_hpTest;                    // debug_supply: 1 no water, 2 no power in homes, 4 no comforts; time lapse
static void ShortDetour(void* w, unsigned char* b, char c)
{
    if (g_hpTest & 3 && b) {
        unsigned char* t = *(unsigned char**)(b + B_TYPE); int i = t ? *(int*)(t + 0xA48) : -1; unsigned char** sv = (unsigned char**)(b + 0x970);
        if (g_hpTest & 1 && i >= 0 && sv[0] && (sv[1] - sv[0]) / 0xE0 > i) { unsigned char** v = (unsigned char**)(sv[0] + 0xE0 * i); if (v[1] - v[0] == 0x20) *(float*)(v[0] + 8) = *(float*)(v[0] + 0x18) = 0; }
        if (g_hpTest & 2 && t && *(int*)(t + T_KIND) == 2) { float* s = *(float**)(b + 0x10E0); if (s) *s = 0; }
    }
    unsigned char* ty = b ? *(unsigned char**)(b + B_TYPE) : 0;
    if (!g_hp.on || !ty || *(int*)(ty + T_KIND) != 2) { g_origShort(w, b, c); return; }      // orphanage, prison, hotel, workplaces: as in the original
    float *e = (float*)(b + 0x110C), *d = (float*)(b + 0x1104), *t = (float*)(b + 0x1124); double now = (*(int*)((unsigned char*)w + 0x5BC) * 365.0 + *(int*)((unsigned char*)w + 0x5B8)) * 60.0 + *(float*)((unsigned char*)w + 0x5C4);
    float ve = *e, vd = *d; *e = *d = 0;
    g_origShort(w, b, c);
    if (*t != 0) { *e = ve; *d = vd; return; }                                 // not evaluated yet
    *(float*)(b + 0x1110) = ve; *(float*)(b + 0x1108) = vd; // shown by the game (last shortage)
    unsigned char** v = *(unsigned char***)(b + B_WORKERS), **z = *(unsigned char***)(b + B_WORKERS + 8); int n = 0;
    for (; v && v < z; ++v) if (*v && (*v)[0x2C] && *(float*)(*v + 0x10) <= 0) ++n;
    int i = HbFind(b, 1); if (i < 0) return; double el = (now - g_hb[i].t) * g_dayLen; g_hb[i].t = now;
    if (!n || el <= 0.01 || el > 60) return; float sp = 1 - Cl01((float)(ve / n / el));
    g_hb[i].pow = g_hb[i].pow < 0 ? sp : g_hb[i].pow + 0.02f * (sp - g_hb[i].pow);
}
static void RadioDetour(void* w, void* prog, unsigned char* p, float f)
{
    float z = p ? *(float*)(p + P_HAPPY) : 0; int k = HappyFor(p); g_origRadio(w, prog, p, f); if (k) *(float*)(p + P_HAPPY) = z;
}
static float HomePower(unsigned char* w, unsigned char* b)
{
    if (!b || *(int*)(w + 0x5D8) <= 0) return 1; int i = HbFind(b, 0); if (i >= 0 && g_hb[i].pow >= 0) return g_hb[i].pow;
    float* s = *(float**)(b + 0x10E0), *on = *(float**)(b + 0x10E8); return !s || (*s > 0 && on && *on >= 0.1f);
}
// ---- target value; part (0..1 per area) and com (0..1 per comfort, -1 = does not count for this citizen) for the report
static float HappyTarget(unsigned char* w, unsigned char* p, float* part, float* com, float* own)
{
    unsigned char* par = *(unsigned char**)(p + P_PARENT), *q = par ? par : p; float* s = (float*)(p + P_HAPPY), *sq = (float*)(q + P_HAPPY);
    float c[HC_N], sum = 0, ws = 0, m;
    part[HP_FOOD] = Cl01(s[1] / g_hp.base); part[HP_MEDICINE] = Cl01(s[2] / g_hp.base); part[HP_CLOTHES] = Cl01(s[8] / g_hp.base);
    part[HP_POWER] = HomePower(w, *(unsigned char**)(p + P_HOME));
    m = HMemGet(q, 0); c[HC_MEAT] = Cl01((m < 0 ? 0.5f : m) / g_hp.full); m = HMemGet(q, 1); c[HC_PUB] = Cl01((m < 0 ? 0.5f : m) / g_hp.full);
    c[HC_CULTURE] = Cl01(sq[5] / g_hp.full); c[HC_SPORT] = Cl01(sq[6] / g_hp.full); c[HC_RELIGION] = Cl01(sq[7] / g_hp.full);
    c[HC_ELECTRONICS] = *(float*)(q + 0xA8) > 1 ? Cl01(sq[9]) : -1;                       // only wanted with higher education; from 1 = radio
    for (int i = 0; i < HC_N; ++i) { if (com) com[i] = c[i]; if (c[i] >= 0) { sum += g_hp.wt[i] * c[i]; ws += g_hp.wt[i]; } }
    for (int k = 0; k < g_nneed; ++k) { NeedDef* n = &g_need[k]; if (own) own[k] = -1; if (!n->active || !n->rec) continue;
        float v = NeedGet(p, k); if (v < 0 && par) v = NeedGet(par, k); if (v < 0) v = n->start; v = Cl01(v / g_hp.full); if (own) own[k] = v; sum += n->weight * v; ws += n->weight; }
    part[HP_COMFORT] = ws > 0 ? sum / ws : 1;
    float z = 0, g = s[1] < s[8] ? s[1] : s[8]; for (int i = 0; i < HP_N; ++i) z += g_hp.pt[i] * part[i];
    if (s[3] < 0.3f && *(float*)(p + 0xD4) >= 21 && !*(void**)(p + 0x688)) z -= g_hp.disloyal * (1 - s[3] / 0.3f);
    if (s[2] < g) g = s[2]; z *= 0.01f * Cl01(g / g_hp.gate);                             // without food, clothes or health the rest does not help
    unsigned char* b = *(unsigned char**)(p + P_HOME); int rk = *(int*)(w + W_REACT);         // living quality: a hard upper limit in the original, a factor here so that every point counts
    float cap = b ? *(float*)(b + 0xEB4) * (rk == 0 ? 1.5f : rk == 2 ? 1.0f : 1.2f) : 1; if (cap < 1) z *= cap;
    return Cl01(z);
}
static int HappyFor(unsigned char* p) { if (!g_hp.on || !p || *(int*)(p + 0x71C) || *(int*)(p + 0x748)) return 0; int k = NeedHomeKind(p); return k >= 0 && k != 0x4A && k != 0x4C; }
typedef struct { unsigned char* c[4]; float z[4]; } HSave;
static void HappyKeep(HSave* s, unsigned char* p) { s->c[0] = p; for (int i = 0; i < 3; ++i) s->c[i + 1] = *(unsigned char**)(p + P_CHILD + 8 * i); for (int i = 0; i < 4; ++i) if (s->c[i]) s->z[i] = *(float*)(s->c[i] + P_HAPPY); }
static void HappyBack(HSave* s) { for (int i = 0; i < 4; ++i) if (s->c[i]) *(float*)(s->c[i] + P_HAPPY) = s->z[i]; }
static void HappyPrep(unsigned char* p)                          // before the settlement: remember meat and pub
{
    float a = HMemGet(p, 0), b = HMemGet(p, 1); if (a < 0) a = b = 0.5f; int c = *(int*)(p + P_NDEM); if (c > MAXDEM) c = MAXDEM; if (!g_hpMeat) g_hpMeat = Resource("meat"); unsigned char* meat = g_hpMeat;
    if (!*(void**)(p + P_PARENT)) for (int i = 0; i < c; ++i) { unsigned char* e = p + P_DEM + 0x80 * i; float tot = *(float*)(e + 4), f; int kind = *(int*)(e + 8); if (!(tot > 0)) continue;
        f = Cl01((tot - *(float*)e) / tot); if (kind == 3) b += 0.3f * (f - b); else if (meat && *(unsigned char**)(e + 0x10) == meat) a += 0.3f * (f - a); }
    HMemPut(p, a, b);
}
static void HappyStep(unsigned char* w, unsigned char* p)        // after the settlement
{
    float part[HP_N], t = HappyTarget(w, p, part, 0, 0), *z = (float*)(p + P_HAPPY); *z = Cl01(*z + g_hp.speed * (t - *z));
}
// ---- saving (memory), same order as workers.bin
static void HappySave(const char* dir)
{
    size_t l = strlen(dir); if (l >= 8 && !strcmp(dir + l - 8, "\\_reload")) return; char p[MAX_PATH * 2]; snprintf(p, sizeof p, "%s\\happiness.bin", dir);
    unsigned char** v; int np = NeedPersons(&v); if (!g_hp.on || np <= 0) { DeleteFileA(p); return; }
    FILE* f = fopen(p, "wb"); if (!f) { LOG("could not write %s", p); return; } fwrite("WRH1", 4, 1, f); fwrite(&np, 4, 1, f);
    unsigned* q = (unsigned*)malloc(4 * (size_t)np); if (q) { for (int i = 0; i < np; ++i) q[i] = v[i] ? *HMem(v[i]) : 0; fwrite(q, 4, np, f); free(q); } fclose(f);
}
static void HappyFileRead(const char* dir)
{
    free(g_hpFile.d); g_hpFile.d = 0; g_hpFile.n = 0; memset(g_hb, 0, sizeof g_hb); char p[MAX_PATH * 2]; snprintf(p, sizeof p, "%s\\happiness.bin", dir); FILE* f = fopen(p, "rb"); if (!f) return;
    fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
    if (n > 8 && n < (32 << 20) && (g_hpFile.d = (char*)malloc(n)) && fread(g_hpFile.d, 1, n, f) == (size_t)n) g_hpFile.n = n; fclose(f);
}
static void HappyRestore(void)
{
    char* d = g_hpFile.d; if (!d || g_hpFile.n < 8 || memcmp(d, "WRH1", 4)) return; int np = *(int*)(d + 4), c = 0; unsigned char** v; int cur = NeedPersons(&v);
    if (np > 0 && g_hpFile.n >= 8 + 4 * (size_t)np && cur >= np && cur - np <= 200) for (int i = 0; i < np; ++i) { unsigned x = ((unsigned*)(d + 8))[i]; if (v[i] && (x >> 16) == HMEMKEY) { *HMem(v[i]) = x; ++c; } }
    LOG("happiness model: memory of %d citizens restored", c); free(d); g_hpFile.d = 0; g_hpFile.n = 0;
}
// ---- Lua
// happiness_model{ active=, points={food=12, medicine=10, clothes=8, power=8, comfort=62}, weights={meat=,pub=,culture=,sport=,religion=,electronics=}, speed=, disloyal=, base=, full=, gate= }
static int l_happiness_model(lua_State* s)
{
    if (!g_hpHook) return luaL_error(s, "happiness_model: not available with this game version");
    if (!g_hp.speed) { static const float pt[HP_N] = { 12, 10, 8, 8, 62 }; memcpy(g_hp.pt, pt, sizeof pt); for (int i = 0; i < HC_N; ++i) g_hp.wt[i] = i != HC_RELIGION; g_hp.speed = 0.08f; g_hp.disloyal = 5; g_hp.base = 0.7f; g_hp.full = 0.5f; g_hp.gate = 0.3f; }
    luaL_checktype(s, 1, LUA_TTABLE); float pt[HP_N], wt[HC_N]; memcpy(pt, g_hp.pt, sizeof pt); memcpy(wt, g_hp.wt, sizeof wt);
    lua_getfield(s, 1, "points"); if (lua_istable(s, -1)) for (int i = 0; i < HP_N; ++i) pt[i] = NeedNum(s, lua_gettop(s), kHp[i], pt[i], 0, 100); lua_settop(s, 1);
    lua_getfield(s, 1, "weights"); if (lua_istable(s, -1)) for (int i = 0; i < HC_N; ++i) wt[i] = NeedNum(s, lua_gettop(s), kHc[i], wt[i], 0, 100); lua_settop(s, 1);
    float sp = NeedNum(s, 1, "speed", g_hp.speed, 0.001f, 1), di = NeedNum(s, 1, "disloyal", g_hp.disloyal, 0, 100), ba = NeedNum(s, 1, "base", g_hp.base, 0.05f, 1), fu = NeedNum(s, 1, "full", g_hp.full, 0.05f, 1), ga = NeedNum(s, 1, "gate", g_hp.gate, 0.01f, 1);
    memcpy(g_hp.pt, pt, sizeof pt); memcpy(g_hp.wt, wt, sizeof wt); g_hp.speed = sp; g_hp.disloyal = di; g_hp.base = ba; g_hp.full = fu; g_hp.gate = ga;
    int on = 1; lua_getfield(s, 1, "active"); if (!lua_isnil(s, -1)) on = lua_toboolean(s, -1); lua_pop(s, 1);
    if (on != g_hp.on) LOG("happiness model %s", on ? "on" : "off"); g_hp.on = on; HappyRestore(); return 0;
}
// happiness_info() -> { active, citizens, happiness, target, points = { food=... }, comfort = { meat=.., furniture=.. }}  (average of all citizens, points)
static int l_happiness_info(lua_State* s)
{
    unsigned char** v, *w = World(); int np = NeedPersons(&v), c = 0; double z = 0, t = 0, pa[HP_N] = { 0 }, co[HC_N] = { 0 }, ow[MAXNEED] = { 0 }; int cc[HC_N] = { 0 }, oc[MAXNEED] = { 0 };
    if (!g_onGame) { if (lua_getfield(s, LUA_REGISTRYINDEX, "happiness_info") != LUA_TTABLE) { lua_newtable(s); lua_pushboolean(s, g_hp.on); lua_setfield(s, -2, "active"); } return 1; }   // paused or loading: last known state
    if (!g_hp.speed) { lua_newtable(s); lua_pushboolean(s, 0); lua_setfield(s, -2, "active"); return 1; }
    for (int i = 0; i < np; ++i) { unsigned char* p = v[i]; if (!p || *(int*)(p + 0x71C) || *(int*)(p + 0x748)) continue; int k = NeedHomeKind(p); if (k < 0 || k == 0x4A || k == 0x4C) continue;
        float part[HP_N], com[HC_N], own[MAXNEED]; t += HappyTarget(w, p, part, com, own); z += *(float*)(p + P_HAPPY); ++c;
        for (int j = 0; j < HP_N; ++j) pa[j] += part[j]; for (int j = 0; j < HC_N; ++j) if (com[j] >= 0) { co[j] += com[j]; ++cc[j]; } for (int j = 0; j < g_nneed; ++j) if (own[j] >= 0) { ow[j] += own[j]; ++oc[j]; } }
    double d = c ? c : 1; lua_newtable(s); lua_pushboolean(s, g_hp.on); lua_setfield(s, -2, "active"); lua_pushinteger(s, c); lua_setfield(s, -2, "citizens");
    lua_pushnumber(s, z / d); lua_setfield(s, -2, "happiness"); lua_pushnumber(s, t / d); lua_setfield(s, -2, "target");
    lua_newtable(s); for (int j = 0; j < HP_N; ++j) { lua_pushnumber(s, pa[j] / d * g_hp.pt[j]); lua_setfield(s, -2, kHp[j]); } lua_setfield(s, -2, "points");
    lua_newtable(s); for (int j = 0; j < HC_N; ++j) if (cc[j]) { lua_pushnumber(s, co[j] / cc[j]); lua_setfield(s, -2, kHc[j]); } for (int j = 0; j < g_nneed; ++j) if (oc[j]) { lua_pushnumber(s, ow[j] / oc[j]); lua_setfield(s, -2, g_need[j].id); } lua_setfield(s, -2, "comfort");
    lua_pushvalue(s, -1); lua_setfield(s, LUA_REGISTRYINDEX, "happiness_info"); return 1;
}
static int l_debug_supply(lua_State* s) { g_hpTest = (int)luaL_checkinteger(s, 1); g_hpFast = (float)luaL_optnumber(s, 2, 1); return 0; }
static void HappyInstall(void)
{
    static const unsigned char s1[15] = { 0x48,0x8B,0xC4,0x48,0x89,0x58,0x10,0x48,0x89,0x70,0x18,0x48,0x89,0x78,0x20 };
    static const unsigned char s3[14] = { 0x40,0x53,0x48,0x83,0xEC,0x40,0x4C,0x8B,0xDA,0x0F,0x29,0x7C,0x24,0x20 };
    if (!g_origSettle) return;
    g_hpHook = H->installInlineHook(g_exe + 0x1D5360, (void*)ShortDetour, (void**)&g_origShort, s1, sizeof s1, "lua power shortage")
            && H->installInlineHook(g_exe + 0x4E8660, (void*)RadioDetour, (void**)&g_origRadio, s3, sizeof s3, "lua radio");
    if (!g_hpHook) LOG("power shortage / radio not hooked - happiness_model off");
}
