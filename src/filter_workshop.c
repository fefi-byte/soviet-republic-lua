// filter_workshop.c - service vehicles (service_* in Lua) and the control of the mod Exhaust Filters (Filter Workshop).
//
// Part of LuaApiWaR.dll, compiled on its own (build.sh); game version 1.2.0.9 only. Every address is checked against the
// expected bytes first; on any mismatch that part is not hooked and the log says so.
//
// The building comes with the workshop item Exhaust Filters (3856890137, folder filterwerkstatt); nothing of it is in here. It is a repair office with a
// marker storage of exactly `marker_capacity` tonnes of chemicals; that is how it is recognised.
// Its vans drive to the factories in its reach and swap filter cartridges:
//   - reach: the game's own road search up to the office work area, plus factories assigned by
//     hand (map pick), minus those removed with the X in the window
//   - a cartridge (chemicals or coal + fabric + steel) filters up to max_filter / max_filter_coal
//     of the factory's exhaust and wears with every tonne it takes out (capacity / capacity_coal);
//     at swap_at a service job is created, the van brings the material, the old cartridge ends up
//     in the workshop's waste storage
//   - the exhaust is cut where the game emits it: SOVIET64 + 0x4FBFD0 (world, building) releases
//     type+0xB6C (t/year) x k / 65 once building+0x11AC exceeds 10 units of working time; the
//     plugin scales that value down for exactly this call
//   - the window of the workshop shows the assigned factories, their cartridge and status, the
//     swap threshold and the open jobs; the research named in the ini unlocks the building and
//     the build menu gets an own button next to menu_near
// Filter states are kept per factory position in plugins\scrubber_filter.dat, assignments in
// scrubber_manuell.dat (added by hand) and scrubber_zuweisung.dat (removed with the X). The file
// names stay German so existing saves keep their data.
//
// License: GPL-3.0 (built against TesmioLoader's GPL-3.0 header).
//
// Exhaust Filters has a plugin of its own (scrubber.dll) for players without the Lua API. With the Lua API that plugin is not loaded and this file
// takes over, with the same settings (scrubber.ini) and the same files for the filter states. Without the building only the service vehicles are used.
// Origin: https://github.com/fefi-byte/soviet-republic-exhaust-filters
//
// The core calls scrubber_init(host) and scrubber_start(). Its GetString redirection lies outside and writes r13 to scr_callerR13, the entry
// here only jumps on (see LuaGsStub in part_a.c).

#include <stdio.h>
#include <windows.h>
#include <string.h>
#include "tesmio_api.h"
typedef unsigned long long u64;

#define TAG "scrubber"

static const TsmHost* H;
static const char info_version[] = "1.17.0 (in the Lua API)";
static unsigned char* g_exe;

// ------------------------------------------------------------- addresses
#define RVA_EMIT        0x4FBFD0u
#define RVA_RESGET      0x2C6380u
#define RVA_REGISTRY    0xA1EF20u

#define W_POLL_ON       0x5FC
#define W_BUILDINGS     0x11BB8
#define W_BUILDINGS_END 0x11BC0
#define W_FILTER_A      0x1450B
#define W_FILTER_B      0x1180B

#define B_TYPE          0x318
#define B_NODE          0x320
#define B_PRODRATE      0xDDC
#define B_DEMOLISHED    0xEA8
#define B_RADIOACTIVE   0x1198
#define B_ACCUM         0x11AC
#define B_STOR          0x970
#define B_STOR_END      0x978

#define T_POLLUTION     0xB6C
#define T_PROD          0x8C8
#define T_PROD_END      0x8D0
#define PROD_STRIDE     0x10
#define PROD_AMOUNT     0x8

#define S_STRIDE        0xE0
#define S_SLOTS         0x0
#define S_SLOTS_END     0x8
#define S_CAPACITY      0x8C
#define SLOT_STRIDE     0x10
#define SLOT_RES        0x0
#define SLOT_CONTENT    0x8

static const unsigned char kEmitSig[18] = {
    0x48,0x89,0x74,0x24,0x10, 0x57, 0x48,0x83,0xEC,0x60, 0xF3,0x0F,0x10,0x82,0xAC,0x11,0x00,0x00 };
static const unsigned char kResGetSig[20] = {
    0x40,0x55,0x57,0x41,0x56,0x48,0x8B,0xEC,0x48,0x83,0xEC,0x40,0x48,0xC7,0x45,0xE0,0xFE,0xFF,0xFF,0xFF };
// inside the emitter: threshold test on +0x11AC, k from the two research flags, t/year from +0xB6C
static const unsigned char kEmitBody1[] = { 0x80,0xBA,0x98,0x11,0x00,0x00,0x00 };            // +0x25 cmp byte [rdx+0x1198],0
static const unsigned char kEmitBody2[] = { 0x80,0xB9,0x0B,0x45,0x01,0x00,0x00 };            // +0x38 cmp byte [rcx+0x1450B],0
static const unsigned char kEmitBody3[] = { 0x80,0xB9,0x0B,0x18,0x01,0x00,0x00 };            // +0x49 cmp byte [rcx+0x1180B],0
static const unsigned char kEmitBody4[] = { 0xF3,0x0F,0x59,0xB8,0x6C,0x0B,0x00,0x00 };       // +0x6D mulss xmm7,[rax+0xB6C]

// ------------------------------------------------------------- settings
static float s_maxFilter   = 0.8f;
static float s_radius      = 150.0f;
static float s_chemPerTon  = 0.5f;
static float s_marker      = 24.75f;
static float s_daysPerYear = 365.0f;
static int   s_rescanCalls = 2048;
static float s_logTonnes   = 5.0f;

// ------------------------------------------------------------- state
typedef void   (*t_Emit)(unsigned char* world, unsigned char* b);
typedef void*  (*t_ResGet)(void* registry, const char* name);
typedef float* (*t_GetPos)(void* node, float* out);

static t_Emit   g_orig;
static t_ResGet g_resGet;
static t_GetPos g_getPos;

#define MAX_SCRUB 256
typedef struct { unsigned char* b; float x, z; } Scrub;
static Scrub          g_s[MAX_SCRUB];
static int            g_n;
static unsigned char* g_world;
static unsigned       g_calls;
static void*          g_chem;
static void*          g_waste;
static double         g_totalTonnes, g_loggedTonnes, g_totalChem;
static int            s_statusSec = 60;
static float          s_ownPollution = 0.0f;
// what one filtered tonne of exhaust costs and where everything ends up
enum { M_CHEM, M_FABRIC, M_STEEL, M_N };
static const char*    kMatKey[M_N]   = { "chemicals", "fabric", "steel" };
static float          s_perTon[M_N]  = { 0.5f, 0.05f, 0.02f };
static char           s_wasteName[M_N + 1][32] = { "waste_toxic", "waste_burnable", "waste_other", "waste_toxic" }; // [M_N] = the exhaust itself
static void*          g_mat[M_N];
static void*    g_coal; static void* g_coalWaste; static char s_coalWasteName[32] = "waste_toxic";

static void*          g_wasteRes[M_N + 1];
static double         g_used[M_N], g_wasteOut[M_N + 1];
static float          s_ashShare = 0.0f;          // part of the exhaust that comes out as waste_ash instead
static void*          g_ash;
static double         g_ashOut;
static DWORD          g_lastStatus;
static unsigned       st_near[MAX_SCRUB], st_ok[MAX_SCRUB], st_noslot[MAX_SCRUB], st_nochem[MAX_SCRUB], st_full[MAX_SCRUB], st_noeff[MAX_SCRUB];
static unsigned       st_calls, st_polluters;

static int rd(const void* p, size_t n) { return H->readablePtr(p, n); }

// scrubber.ini: in the plugins folder of the loader, otherwise in the workshop item Exhaust Filters
static char g_iniPath[MAX_PATH];
static int IniInt(const char* key, int fallback) { return (int)GetPrivateProfileIntA("scrubber", key, fallback, g_iniPath); }
static int IniStr(const char* key, char* out, int size, const char* fallback) { return (int)GetPrivateProfileStringA("scrubber", key, fallback, out, (DWORD)size, g_iniPath); }

static float ConfigFloat(const char* key, float fallback)
{
    char buf[64];
    if (!IniStr(key, buf, sizeof buf, "") || !buf[0]) return fallback;
    double v = 0, scale = 1; int neg = 0, frac = 0; const char* p = buf;
    while (*p == ' ') ++p;
    if (*p == '-') { neg = 1; ++p; }
    for (; *p; ++p) {
        if (*p == '.' || *p == ',') { if (frac) break; frac = 1; continue; }
        if (*p < '0' || *p > '9') break;
        if (frac) { scale /= 10; v += (*p - '0') * scale; } else v = v * 10 + (*p - '0');
    }
    return (float)(neg ? -v : v);
}
// Settings have English names; the German names of older versions are still read.
static float ConfigFloat2(const char* key, const char* old, float fallback) { return ConfigFloat(key, ConfigFloat(old, fallback)); }
static int CfgInt(const char* key, const char* old, int fallback)
{
    int v = IniInt(key, -0x7fffffff);
    return v != -0x7fffffff ? v : IniInt(old, fallback);
}
static void CfgStr(const char* key, const char* old, char* out, int size, const char* fallback)
{
    IniStr(key, out, size, "\x01");          // "\x01": key missing (empty is a value)
    if (out[0] == 1) IniStr(old, out, size, fallback);
}

// The slot holding `res` in any storage of building b, or null.
static unsigned char* SlotFor(unsigned char* b, void* res, float* capacity)
{
    if (!res || !rd(b + B_STOR, 16)) return 0;
    unsigned char* sb = *(unsigned char**)(b + B_STOR);
    unsigned char* se = *(unsigned char**)(b + B_STOR_END);
    if (!sb || se <= sb || (size_t)(se - sb) % S_STRIDE || (size_t)(se - sb) > 64 * S_STRIDE) return 0;
    if (!rd(sb, (size_t)(se - sb))) return 0;
    for (unsigned char* s = sb; s < se; s += S_STRIDE) {
        unsigned char* lb = *(unsigned char**)(s + S_SLOTS);
        unsigned char* le = *(unsigned char**)(s + S_SLOTS_END);
        if (!lb || le <= lb || (size_t)(le - lb) % SLOT_STRIDE || (size_t)(le - lb) > 256 * SLOT_STRIDE) continue;
        if (!rd(lb, (size_t)(le - lb))) continue;
        for (unsigned char* l = lb; l < le; l += SLOT_STRIDE)
            if (*(void**)(l + SLOT_RES) == res) { if (capacity) *capacity = *(float*)(s + S_CAPACITY); return l; }
    }
    return 0;
}

// The building's internal trash (storage kind 6, the one garbage trucks empty) that has a waste_toxic slot;
// the largest if there are several. Null if none.
#define S_KIND 0x88
static int SlotsOk(unsigned char* s, unsigned char** lb, unsigned char** le)
{
    *lb = *(unsigned char**)(s + S_SLOTS); *le = *(unsigned char**)(s + S_SLOTS_END);
    return *lb && *le > *lb && (size_t)(*le - *lb) % SLOT_STRIDE == 0 && (size_t)(*le - *lb) <= 256 * SLOT_STRIDE && rd(*lb, (size_t)(*le - *lb));
}
static unsigned char* TrashStore(unsigned char* b)
{
    if (!g_waste || !rd(b + B_STOR, 16)) return 0;
    unsigned char* sb = *(unsigned char**)(b + B_STOR);
    unsigned char* se = *(unsigned char**)(b + B_STOR_END);
    if (!sb || se <= sb || (size_t)(se - sb) % S_STRIDE || (size_t)(se - sb) > 64 * S_STRIDE || !rd(sb, (size_t)(se - sb))) return 0;
    unsigned char* best = 0; float bestCap = -1;
    for (unsigned char* s = sb; s < se; s += S_STRIDE) {
        if (*(int*)(s + S_KIND) != 6) continue;
        float cap = *(float*)(s + S_CAPACITY);
        if (cap <= bestCap) continue;
        unsigned char *lb, *le;
        if (!SlotsOk(s, &lb, &le)) continue;
        for (unsigned char* l = lb; l < le; l += SLOT_STRIDE)
            if (*(void**)(l + SLOT_RES) == g_waste) { best = s; bestCap = cap; break; }
    }
    return best;
}
static unsigned char* SlotIn(unsigned char* store, void* res)
{
    unsigned char *lb, *le;
    if (!store || !res || !SlotsOk(store, &lb, &le)) return 0;
    for (unsigned char* l = lb; l < le; l += SLOT_STRIDE) if (*(void**)(l + SLOT_RES) == res) return l;
    return 0;
}
static float StoreRoom(unsigned char* store)
{
    unsigned char *lb, *le; float sum = 0;
    if (!store || !SlotsOk(store, &lb, &le)) return 0;
    for (unsigned char* l = lb; l < le; l += SLOT_STRIDE) sum += *(float*)(l + SLOT_CONTENT);
    float r = *(float*)(store + S_CAPACITY) - sum;
    return r > 0 ? r : 0;
}

static int IsScrubber(unsigned char* b)
{
    float cap = 0;
    unsigned char* l = SlotFor(b, g_chem, &cap);
    return l && cap > s_marker - 0.001f && cap < s_marker + 0.001f;
}

static int Pos(unsigned char* b, float* x, float* z)
{
    float tmp[4];
    if (!g_getPos || !rd(b + B_NODE, 16)) return 0;
    float* p = g_getPos(b + B_NODE, tmp);
    if (!p) return 0;
    *x = p[0]; *z = p[2];
    return 1;
}

static void UpdateWinTable(void);
static void Rescan(unsigned char* world)
{
    if (!g_chem) g_chem  = g_resGet(g_exe + RVA_REGISTRY, "chemicals");
    if (!g_waste) g_waste = g_resGet(g_exe + RVA_REGISTRY, "waste_toxic");
    for (int m = 0; m < M_N; ++m) if (!g_mat[m]) g_mat[m] = g_resGet(g_exe + RVA_REGISTRY, kMatKey[m]);
    if (!g_coal) g_coal = g_resGet(g_exe + RVA_REGISTRY, "coal");
    if (!g_coalWaste) g_coalWaste = g_resGet(g_exe + RVA_REGISTRY, s_coalWasteName);
    if (!g_ash && s_ashShare > 0) g_ash = g_resGet(g_exe + RVA_REGISTRY, "waste_ash");
    for (int m = 0; m <= M_N; ++m) if (!g_wasteRes[m] && s_wasteName[m][0]) g_wasteRes[m] = g_resGet(g_exe + RVA_REGISTRY, s_wasteName[m]);
    int before = g_n;
    g_n = 0; g_world = world;
    if (!g_chem || !g_waste || !rd(world + W_BUILDINGS, 16)) return;
    unsigned char** bb = *(unsigned char***)(world + W_BUILDINGS);
    unsigned char** be = *(unsigned char***)(world + W_BUILDINGS_END);
    if (!bb || be < bb || (size_t)(be - bb) > 2000000 || (be > bb && !rd(bb, (size_t)(be - bb) * 8))) return;
    for (unsigned char** p = bb; p < be && g_n < MAX_SCRUB; ++p) {
        unsigned char* b = *p;
        if (!b || !rd(b, 0x1200) || *(unsigned char*)(b + B_DEMOLISHED)) continue;
        if (!IsScrubber(b)) continue;
        Scrub* s = &g_s[g_n];
        if (!Pos(b, &s->x, &s->z)) continue;
        s->b = b; ++g_n;
    }
    if (g_n != before) H->log(TAG "  %d filter workshop(s) found", g_n);
    UpdateWinTable();
}

static float Efficiency(unsigned char* s);
// ------------------------------------------------------------- filters (one per factory)
// Every factory a workshop serves carries a filter that wears with each tonne it takes out.
// From wear_from on the filter works worse, at 100 % not at all. At swap_at the workshop
// swaps it for a new cartridge (fabric + steel from its stock); the old one goes to its trash.
// Saved by building position in plugins\scrubber_filter.dat (coal cartridges as wear + 2).
typedef struct { unsigned char* b; float x, z; float wear; unsigned swaps; float tonnes; float load; int coal; } Filter;   // coal: cartridge with coal instead of chemicals
#define MAX_FILT 4096
static Filter   g_f[MAX_FILT];
static int      g_nf;
static float    s_capacity = 2.0f, s_wearFrom = 0.75f, s_swapAt = 0.8f, s_cartFabric = 0.5f, s_cartSteel = 0.16f, s_cartChem = 1.35f, s_chemExtra = 0.5f;
static unsigned g_swaps, g_swapNoMat, g_swapFull;
static float    s_cartCoal = 2.0f, s_maxCoal = 0.5f, s_capCoal = 1.0f; static int s_coalMode = 0;   // 0 chemicals first, then coal; 1 chemicals only; 2 coal only
static unsigned g_jobsMade, g_jobsDone, g_jobsLost;
static int g_np;
static unsigned char* volatile g_winBuilding;
static volatile unsigned* g_statusColor;     // immediate of the red status line in the workshop window
static volatile unsigned long long g_winTbl[17];   // [0] = count, then the Filterwerkstatt buildings
static int RunningJobs(unsigned char* office);
static unsigned (*g_jobCreate)(void*, unsigned char*, unsigned char*, int);

static char     g_datPath[MAX_PATH];
static int      g_loaded;
typedef struct { float x, z, wear; } SavedFilter;
static SavedFilter g_saved[MAX_FILT];
static int      g_nsaved;

static void LoadFilters(void)
{
    g_loaded = 1;
    HANDLE f = CreateFileA(g_datPath, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    if (f == INVALID_HANDLE_VALUE) return;
    DWORD got = 0; ReadFile(f, g_saved, sizeof g_saved, &got, NULL); CloseHandle(f);
    g_nsaved = (int)(got / sizeof(SavedFilter));
    H->log(TAG "  %d saved filter states read", g_nsaved);
}
static void SaveFilters(void)
{
    if (!g_datPath[0]) return;
    static SavedFilter out[MAX_FILT]; int n = 0;
    for (int i = 0; i < g_nf; ++i) { if (!g_f[i].b) continue; out[n].x = g_f[i].x; out[n].z = g_f[i].z; out[n].wear = g_f[i].wear + (g_f[i].coal ? 2.0f : 0.0f); ++n; }
    HANDLE f = CreateFileA(g_datPath, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
    if (f == INVALID_HANDLE_VALUE) return;
    DWORD w; WriteFile(f, out, (DWORD)(n * sizeof(SavedFilter)), &w, NULL); CloseHandle(f);
}
static Filter* FilterFor(unsigned char* b, float x, float z)
{
    for (int i = 0; i < g_nf; ++i) if (g_f[i].b == b) return &g_f[i];
    if (g_nf >= MAX_FILT) return 0;
    if (!g_loaded) LoadFilters();
    Filter* f = &g_f[g_nf++];
    f->b = b; f->x = x; f->z = z; f->wear = 0; f->swaps = 0; f->tonnes = 0; f->load = 0; f->coal = 0;
    for (int i = 0; i < g_nsaved; ++i) {
        float dx = g_saved[i].x - x, dz = g_saved[i].z - z;
        if (dx * dx + dz * dz < 1.0f) { float w = g_saved[i].wear; if (w >= 1.5f) { f->coal = 1; w -= 2.0f; } f->wear = w; f->load = w * (f->coal ? s_capCoal : s_capacity); break; }
    }
    return f;
}
static float FilterWorks(float wear)          // 1 while fresh, falls linearly to 0 between wear_from and 100 %
{
    if (wear <= s_wearFrom) return 1.0f;
    if (wear >= 1.0f || s_wearFrom >= 1.0f) return 0.0f;
    return (1.0f - wear) / (1.0f - s_wearFrom);
}
static void AddWaste(unsigned char* trash, void* res, float amount, double* stat)
{
    if (!trash || amount <= 0) return;
    float room = StoreRoom(trash); if (amount > room) amount = room;
    unsigned char* ws = SlotIn(trash, res);
    if (!ws) ws = SlotIn(trash, g_waste);
    if (!ws) return;
    *(float*)(ws + SLOT_CONTENT) += amount;
    if (stat) *stat += amount;
}
// Swap the filter of factory f with a new cartridge from scrubber sb. 1 if done.
static int SwapFilter(Filter* f, unsigned char* sb, unsigned char* trash)
{
    unsigned char* fs = SlotFor(sb, g_mat[M_FABRIC], 0);
    unsigned char* ss = SlotFor(sb, g_mat[M_STEEL], 0);
    unsigned char* cs = SlotFor(sb, g_mat[M_CHEM], 0);
    if ((s_cartChem   > 0 && (!cs || *(float*)(cs + SLOT_CONTENT) < s_cartChem)) ||
        (s_cartFabric > 0 && (!fs || *(float*)(fs + SLOT_CONTENT) < s_cartFabric)) ||
        (s_cartSteel  > 0 && (!ss || *(float*)(ss + SLOT_CONTENT) < s_cartSteel))) { ++g_swapNoMat; return 0; }
    if (StoreRoom(trash) < f->load + s_cartChem + s_cartFabric + s_cartSteel) { ++g_swapFull; return 0; }   // no room for the old cartridge
    {                                                            // the dirt the old cartridge caught
        float ash = (s_ashShare > 0 && g_ash) ? f->load * s_ashShare : 0.0f;
        if (ash > 0) AddWaste(trash, g_ash, ash, &g_ashOut);
        AddWaste(trash, g_wasteRes[M_N], f->load - ash, &g_wasteOut[M_N]);
        f->load = 0;
    }
    if (s_cartChem   > 0) { *(float*)(cs + SLOT_CONTENT) -= s_cartChem;   g_used[M_CHEM]   += s_cartChem;   AddWaste(trash, g_wasteRes[M_CHEM],   s_cartChem,   &g_wasteOut[M_CHEM]); }
    if (s_cartFabric > 0) { *(float*)(fs + SLOT_CONTENT) -= s_cartFabric; g_used[M_FABRIC] += s_cartFabric; AddWaste(trash, g_wasteRes[M_FABRIC], s_cartFabric, &g_wasteOut[M_FABRIC]); }
    if (s_cartSteel  > 0) { *(float*)(ss + SLOT_CONTENT) -= s_cartSteel;  g_used[M_STEEL]  += s_cartSteel;  AddWaste(trash, g_wasteRes[M_STEEL],  s_cartSteel,  &g_wasteOut[M_STEEL]); }
    f->wear = 0; ++f->swaps; ++g_swaps;
    return 1;
}

static const char* kNames[] = { "chemicals","waste_toxic","waste_mixed","waste_burnable","waste_other","waste_plastic","waste_bio",
    "waste_aluminium","waste_steel","waste_gravel","waste_ash","waste","fertiliser","fertiliser_liquid","water" };
static void DumpStorages(unsigned char* b)
{
    void* res[sizeof kNames / sizeof *kNames];
    for (unsigned i = 0; i < sizeof kNames / sizeof *kNames; ++i) res[i] = g_resGet(g_exe + RVA_REGISTRY, kNames[i]);
    if (!rd(b + B_STOR, 16)) return;
    unsigned char* sb = *(unsigned char**)(b + B_STOR);
    unsigned char* se = *(unsigned char**)(b + B_STOR_END);
    if (!sb || se <= sb || (size_t)(se - sb) % S_STRIDE || (size_t)(se - sb) > 64 * S_STRIDE || !rd(sb, (size_t)(se - sb))) { H->log(TAG "   storages: none/odd"); return; }
    int k = 0;
    for (unsigned char* s = sb; s < se; s += S_STRIDE, ++k) {
        char line[512]; int n = 0;
        n += wsprintfA(line + n, "   storage %d cap*100=%d dw[0x80..0x9c]=", k, (int)(*(float*)(s + S_CAPACITY) * 100));
        for (int o = 0x80; o <= 0x9C && n < 300; o += 4) n += wsprintfA(line + n, "%x ", *(unsigned*)(s + o));
        n += wsprintfA(line + n, "slots:");
        unsigned char* lb = *(unsigned char**)(s + S_SLOTS);
        unsigned char* le = *(unsigned char**)(s + S_SLOTS_END);
        if (lb && le > lb && (size_t)(le - lb) <= 64 * SLOT_STRIDE && rd(lb, (size_t)(le - lb)))
            for (unsigned char* l = lb; l < le && n < 480; l += SLOT_STRIDE) {
                void* r = *(void**)(l + SLOT_RES); const char* nm = "?";
                for (unsigned i = 0; i < sizeof kNames / sizeof *kNames; ++i) if (r && r == res[i]) nm = kNames[i];
                n += wsprintfA(line + n, " %s=%d", nm, (int)(*(float*)(l + SLOT_CONTENT) * 1000));
            }
        H->log(TAG "%s", line);
    }
}

static int g_dumped;
static void DumpTrace(void);
static void Status(void)
{
    DumpTrace();
    static unsigned char* dumped[64]; static int nd;
    for (int q = 0; q < g_n && nd < 64; ++q) {
        int seen = 0; for (int k = 0; k < nd; ++k) if (dumped[k] == g_s[q].b) seen = 1;
        if (seen) continue;
        dumped[nd++] = g_s[q].b; g_dumped = 1;
        H->log(TAG "   storages of workshop #%d:", q);
        DumpStorages(g_s[q].b);
        unsigned char* ty = *(unsigned char**)(g_s[q].b + B_TYPE);
        if (ty && rd(ty, 0x100)) {
            char nm[129]; int i = 0;
            for (; i < 128 && ty[i] >= 0x20 && ty[i] < 0x7F; ++i) nm[i] = (char)ty[i];
            nm[i] = 0;
            H->log(TAG "   type name: '%s' (type at exe+%llX? %d)", nm, (unsigned long long)(ty - g_exe), (int)(ty > g_exe && ty < g_exe + H->exeSize));
        }
    }
    H->log(TAG "  status: %u emitter calls, %u with pollution, %d workshop(s)", st_calls, st_polluters, g_n);
    for (int i = 0; i < g_n; ++i) {
        unsigned char* b = g_s[i].b; float cap = 0, wcap = 0;
        (void)cap; (void)wcap;
        unsigned char* tr = TrashStore(b);
        char mats[160]; int mn = 0;
        for (int m = 0; m < M_N; ++m) {
            unsigned char* ms = SlotFor(b, g_mat[m], 0);
            mn += wsprintfA(mats + mn, " %s=%d", kMatKey[m], ms ? (int)(*(float*)(ms + SLOT_CONTENT) * 1000) : -1);
        }
        H->log(TAG "   #%d stock(kg)%s | trash %s cap %d kg free %d kg | rate %d%% | near %u filtered %u  noslot %u nomaterial %u full %u noeff %u",
            i, mats, tr ? "ok" : "MISSING", tr ? (int)(*(float*)(tr + S_CAPACITY) * 1000) : 0, (int)(StoreRoom(tr) * 1000),
            (int)(Efficiency(b) * 100), st_near[i], st_ok[i], st_noslot[i], st_nochem[i], st_full[i], st_noeff[i]);
        H->log(TAG "   totals: ash %d kg", (int)(g_ashOut * 1000));
        H->log(TAG "   totals: exhaust %d kg -> %s; used chem %d kg, fabric %d kg, steel %d kg",
            (int)(g_wasteOut[M_N] * 1000), s_wasteName[M_N], (int)(g_used[M_CHEM] * 1000), (int)(g_used[M_FABRIC] * 1000), (int)(g_used[M_STEEL] * 1000));
        st_near[i] = st_ok[i] = st_noslot[i] = st_nochem[i] = st_full[i] = st_noeff[i] = 0;
    }
    st_calls = st_polluters = 0;
    if (g_nf) {
        H->log(TAG "  service jobs: %u made, %u done, %u lost, %d running", g_jobsMade, g_jobsDone, g_jobsLost, g_np);
        H->log(TAG "  filters: %d factories, %u swaps so far, missed: %u no chemicals/fabric/steel, %u trash full", g_nf, g_swaps, g_swapNoMat, g_swapFull);
        for (int i = 0; i < g_nf; ++i) {
            Filter* f = &g_f[i]; const char* nm = "?";
            if (!f->b) continue;
            unsigned char* ty = rd(f->b + B_TYPE, 8) ? *(unsigned char**)(f->b + B_TYPE) : 0;
            if (ty && rd(ty, 64)) nm = (const char*)ty;
            H->log(TAG "   filter %-28.28s at %5.0f/%5.0f  wear %3d%%  works %3d%%  swaps %u  filtered %.3f t  in cartridge %.3f t",
                nm, (double)f->x, (double)f->z, (int)(f->wear * 100), (int)(FilterWorks(f->wear) * 100), f->swaps, (double)f->tonnes, (double)f->load);
        }
        SaveFilters();
    }
}

// How well scrubber s runs, 0..1. With a recipe that produces something: the game's own production rate.
// Without one (the workshop produces nothing, its waste goes to the trash): workers present / worker places.
static float Efficiency(unsigned char* s)
{
    unsigned char* t = *(unsigned char**)(s + B_TYPE);
    if (t && rd(t + T_PROD, 16)) {
        unsigned char* pb = *(unsigned char**)(t + T_PROD);
        unsigned char* pe = *(unsigned char**)(t + T_PROD_END);
        if (pb && pe > pb) {
            float rate = *(float*)(s + B_PRODRATE);
            return rate > 1.0f ? 1.0f : (rate > 0.0f ? rate : 0.0f);
        }
    }
    if (!rd(s + 0xBC0, 16) || !rd(s + 0xDEC, 4)) return 0;
    unsigned char** vb = *(unsigned char***)(s + 0xBC0);
    unsigned char** ve = *(unsigned char***)(s + 0xBC8);
    int places = *(int*)(s + 0xDEC);
    if (!vb || ve < vb || places <= 0 || places > 100000) return 0;
    float e = (float)(ve - vb) / (float)places;
    return e > 1.0f ? 1.0f : e;
}


// ------------------------------------------------------------- repair_probe: watch repair offices at work
static int   s_repProbe;
static DWORD g_lastRep;
static const char* TypeName(unsigned char* b)
{
    unsigned char* ty = (b && rd(b + B_TYPE, 8)) ? *(unsigned char**)(b + B_TYPE) : 0;
    return (ty && rd(ty, 64)) ? (const char*)ty : "?";
}
static void RepairProbe(unsigned char* world)
{
    if (!rd(world + W_BUILDINGS, 16)) return;
    unsigned char** bb = *(unsigned char***)(world + W_BUILDINGS);
    unsigned char** be = *(unsigned char***)(world + W_BUILDINGS_END);
    if (!bb || be < bb || (size_t)(be - bb) > 2000000 || !rd(bb, (size_t)(be - bb) * 8)) return;
    for (unsigned char** p = bb; p < be; ++p) {
        unsigned char* b = *p;
        if (!b || !rd(b, 0x1200)) continue;
        unsigned char* ty = *(unsigned char**)(b + B_TYPE);
        if (!ty || !rd(ty + 0x368, 4) || *(int*)(ty + 0x368) != 0x6c) continue;
        unsigned char* jb = *(unsigned char**)(b + 0xFF0); unsigned char* je = *(unsigned char**)(b + 0xFF8);
        unsigned char* vb = *(unsigned char**)(b + 0xC70); unsigned char* ve = *(unsigned char**)(b + 0xC78);
        int nj = (jb && je >= jb) ? (int)((je - jb) / 0x48) : -1;
        int nv = (vb && ve >= vb) ? (int)((ve - vb) / 8) : -1;
        H->log(TAG "  REP office %p %s jobs %d workvehicles %d timer %.1f flag11c1 %d", b, TypeName(b), nj, nv, (double)*(float*)(b + 0xFC0), *(unsigned char*)(b + 0x11C1));
        for (int i = 0; i < nj && i < 8 && rd(jb + i * 0x48, 0x48); ++i) {
            unsigned char* j = jb + i * 0x48;
            unsigned char* tv = *(unsigned char**)(j + 0x20); unsigned char* wv = *(unsigned char**)(j + 0x28);
            unsigned char* rb0 = *(unsigned char**)(j + 0x30); unsigned char* re0 = *(unsigned char**)(j + 0x38);
            H->log(TAG "    job %d: f%d state %d w%d need%d t%.2f target %p at %p(%s) worker %p res %d",
                i, j[0], *(int*)(j + 4), *(int*)(j + 8), *(int*)(j + 0xC), (double)*(float*)(j + 0x14), tv,
                (tv && rd(tv + 0x4f8, 8)) ? *(void**)(tv + 0x4f8) : 0, (tv && rd(tv + 0x4f8, 8)) ? TypeName(*(unsigned char**)(tv + 0x4f8)) : "-",
                wv, (rb0 && re0 >= rb0) ? (int)((re0 - rb0) / 16) : -1);
        }
        for (int i = 0; i < nv && i < 8; ++i) {
            unsigned char* v = rd(vb + i * 8, 8) ? *(unsigned char**)(vb + i * 8) : 0;
            if (!v || !rd(v, 0x1c40)) continue;
            unsigned char* at = *(unsigned char**)(v + 0x4f8);
            H->log(TAG "    wv %d %p task %d at %p(%s) 528 %p 5e8 %p 600 %p 1748 %p 1c20 %.2f 1c28 %p 3b8n %d",
                i, v, *(int*)(v + 0x50c), at, at ? TypeName(at) : "-", *(void**)(v + 0x528), *(void**)(v + 0x5e8), *(void**)(v + 0x600),
                *(void**)(v + 0x1748), (double)*(float*)(v + 0x1c20), *(void**)(v + 0x1c28),
                (int)((*(unsigned char**)(v + 0x3c0) - *(unsigned char**)(v + 0x3b8)) / 16));
        }
    }
}

static int IsVehicleScrubber(unsigned char* b);
static int IsMine(unsigned char* b);
static int InReach(unsigned char* office, float ox, float oz, unsigned char* fb, float fx, float fz);
static void FilterHighlight(unsigned char* wnd);
static int BuildWant(unsigned char* office, void* rv, unsigned char** want, size_t* pw);

static void RefreshReach(unsigned char* off);
static int Excluded(float ox, float oz, float fx, float fz);
static int Manual(float ox, float oz, float fx, float fz);
static void ServiceJobs(void* world);
static int s_vehicles;
static DWORD g_lastJobs, g_lastTrack;
static void TrackJobs(void);
static void Detour(unsigned char* world, unsigned char* b)
{
    if (!world || !b || !*(int*)(world + W_POLL_ON)) {
        g_orig(world, b); return;
    }
    if (world != g_world || ++g_calls % (unsigned)s_rescanCalls == 0) Rescan(world);

    ++st_calls;
    if (s_vehicles && g_jobCreate && g_np && GetTickCount() - g_lastTrack > 100u) { g_lastTrack = GetTickCount(); TrackJobs(); }
    if (s_vehicles && g_jobCreate && GetTickCount() - g_lastJobs > 2000u) { g_lastJobs = GetTickCount(); ServiceJobs(world); }
    if (s_repProbe && GetTickCount() - g_lastRep > 5000u) { g_lastRep = GetTickCount(); RepairProbe(world); }
    if (s_statusSec > 0 && GetTickCount() - g_lastStatus > (DWORD)s_statusSec * 1000u) { g_lastStatus = GetTickCount(); Status(); }
    unsigned char* t = *(unsigned char**)(b + B_TYPE);
    float T = (t && rd(t + T_POLLUTION, 4)) ? *(float*)(t + T_POLLUTION) : 0.0f;
    if (T > 0.0f) ++st_polluters;
    if (g_n == 0 || !(T > 0.0f) || *(float*)(b + B_ACCUM) <= 10.0f || *(unsigned char*)(b + B_RADIOACTIVE)) {
        g_orig(world, b); return;
    }

    float bx, bz;
    if (!Pos(b, &bx, &bz)) { g_orig(world, b); return; }

    float share[MAX_SCRUB]; unsigned char* trash[MAX_SCRUB]; unsigned char* matSlot[MAX_SCRUB][M_N];
    float pass = 1.0f; float r2 = s_radius * s_radius;
    for (int i = 0; i < g_n; ++i) {
        share[i] = 0;
        Scrub* s = &g_s[i];
        if (s->b == b) {                                          // a workshop itself: emits own_pollution x its t/year
            *(float*)(t + T_POLLUTION) = T * s_ownPollution;
            g_orig(world, b);
            *(float*)(t + T_POLLUTION) = T;
            return;
        }
        (void)r2;
        if (!rd(s->b, 0x1200) || *(unsigned char*)(s->b + B_DEMOLISHED) || !InReach(s->b, s->x, s->z, b, bx, bz)) continue;
        ++st_near[i];
        trash[i] = TrashStore(s->b);
        int ok = trash[i] != 0, have = 1;
        for (int m = 0; m < M_N; ++m) {
            matSlot[i][m] = 0;
            if (s_perTon[m] <= 0) continue;
            matSlot[i][m] = SlotFor(s->b, g_mat[m], 0);
            if (!matSlot[i][m]) ok = 0;
            else if (*(float*)(matSlot[i][m] + SLOT_CONTENT) <= 0.0f) have = 0;
        }
        if (!ok) { ++st_noslot[i]; continue; }
        if (!have) { ++st_nochem[i]; continue; }
        float f = s_maxFilter * Efficiency(s->b);
        if (f <= 0.0f) { ++st_noeff[i]; continue; }
        ++st_ok[i];
        share[i] = f; pass *= 1.0f - f;
    }
    float total = 1.0f - pass;                                  // several scrubbers stack, never above 100 %
    if (total > s_maxFilter) total = s_maxFilter;
    if (total <= 0.0f) { g_orig(world, b); return; }

    Filter* fl = FilterFor(b, bx, bz);
    if (fl && fl->wear >= s_swapAt) {                           // due: the first serving workshop without vans swaps it on the spot
        for (int i = 0; i < g_n; ++i) if (share[i] > 0 && !(s_vehicles && IsVehicleScrubber(g_s[i].b)) && SwapFilter(fl, g_s[i].b, trash[i])) break;
    }
    float works = fl ? FilterWorks(fl->wear) : 1.0f;
    total *= works;
    if (fl && fl->coal && s_maxFilter > 0) total *= s_maxCoal / s_maxFilter;   // coal cartridge: less effective
    if (total <= 0.0f) { g_orig(world, b); return; }
    float chemFactor = 1.0f + s_chemExtra * (fl ? fl->wear : 0.0f);   // a dirty filter needs more chemicals

    float k = (*(unsigned char*)(world + W_FILTER_A) && *(unsigned char*)(world + W_FILTER_B)) ? 0.775f : 1.0f;
    float tonnes = T * k * 10.0f / (60.0f * s_daysPerYear) * total;

    *(float*)(t + T_POLLUTION) = T * (1.0f - total);
    g_orig(world, b);
    *(float*)(t + T_POLLUTION) = T;

    float sum = 0;
    for (int i = 0; i < g_n; ++i) sum += share[i];
    for (int i = 0; i < g_n && sum > 0; ++i) {
        if (share[i] <= 0) continue;
        float part = tonnes * share[i] / sum;
        float out[M_N + 1]; float need = part;               // waste: the exhaust itself + the used-up materials
        out[M_N] = part;
        for (int m = 0; m < M_N; ++m) {
            out[m] = 0;
            if (!matSlot[i][m]) continue;
            float* c = (float*)(matSlot[i][m] + SLOT_CONTENT);
            float u = part * s_perTon[m] * (m == M_CHEM ? chemFactor : 1.0f); if (u > *c) u = *c;
            *c -= u; g_used[m] += u; out[m] = u; need += u;
        }
        for (int m = 0; m < M_N; ++m) if (out[m] > 0) AddWaste(trash[i], g_wasteRes[m], out[m], &g_wasteOut[m]);   // running material use, if any
        (void)need;
        g_totalTonnes += part; g_totalChem = g_used[M_CHEM];
    }
    float cap = (fl && fl->coal) ? s_capCoal : s_capacity;
    if (fl && cap > 0) { fl->wear += tonnes / cap; if (fl->wear > 1.0f) fl->wear = 1.0f; fl->tonnes += tonnes; fl->load += tonnes; }
    if (s_logTonnes > 0 && g_totalTonnes - g_loggedTonnes >= s_logTonnes) {
        g_loggedTonnes = g_totalTonnes;
        H->log(TAG "  so far %.2f t of exhaust turned into waste_toxic, %.2f t chemicals used (%d workshop(s))",
               g_totalTonnes, g_totalChem, g_n);
    }
}


// ------------------------------------------------------------- research: the original filter research unlocks the workshop
// SOVIET64 + 0x310A60 (no arguments) reads research/research.ini into the vector at exe+0xA30738 (records of
// 0x138 bytes). "$UNLOCK_BUILDING name" looks the name up among the building types (exe+0xA30AF0, 0xE98 each)
// and keeps the type in the record's vector at +0x68. After the original ran, our building type is added
// there for the research named in the ini, so a workshop item needs no change to research.ini.
#define RVA_RESEARCHLOAD 0x310A60u
#define RVA_RESEARCHES   0xA30738u
#define RVA_BTYPES       0xA30AF0u
#define RES_STRIDE       0x138
#define RES_UNLOCKVEC    0x68
#define BTYPE_STRIDE     0xE98
static const unsigned char kResLoadSig[] = { 0x48,0x8B,0xC4, 0x55, 0x41,0x54, 0x41,0x55, 0x41,0x56, 0x41,0x57, 0x48,0x8D,0xA8,0xE8,0xFA,0xFF,0xFF };
static char s_resName[64] = "pollution_filters_installation";
static char s_bldSuffix[64] = "/filterwerkstatt";
void scrubber_host(const TsmHost* h) { H = h; g_exe = h->exeBase; }   // before scr_research_unlock
int scr_research_on;                      // tie the filter workshop to a research (research= not empty)
const unsigned scr_rva_researchload = RVA_RESEARCHLOAD;
const unsigned char* scr_research_sig(size_t* n) { *n = sizeof kResLoadSig; return kResLoadSig; }

// check the tables: every unlock list that is not empty must contain building types
static int ResTables(unsigned char** tb, unsigned char** te, unsigned char** rb, unsigned char** re)
{
    *tb = *(unsigned char**)(g_exe + RVA_BTYPES); *te = *(unsigned char**)(g_exe + RVA_BTYPES + 8);
    *rb = *(unsigned char**)(g_exe + RVA_RESEARCHES); *re = *(unsigned char**)(g_exe + RVA_RESEARCHES + 8);
    if (!*tb || *te <= *tb || !*rb || *re <= *rb || (*re - *rb) % RES_STRIDE || (*te - *tb) % BTYPE_STRIDE) { H->log(TAG "  research: tables not found"); return 0; }
    int ok = 0, bad = 0;
    for (unsigned char* r = *rb; r < *re; r += RES_STRIDE) {
        unsigned char** v = (unsigned char**)(r + RES_UNLOCKVEC);
        if (!v[0] || v[1] <= v[0]) continue;
        for (unsigned char** p = (unsigned char**)v[0]; p < (unsigned char**)v[1]; ++p)
            if (*p < *tb || *p >= *te || (*p - *tb) % BTYPE_STRIDE) { ++bad; break; }
        ++ok;
    }
    if (bad || !ok) { H->log(TAG "  research: unlock lists look different (%d ok, %d odd) - not touched", ok, bad); return 0; }
    return 1;
}
static unsigned char* ResFind(unsigned char* rb, unsigned char* re, const char* nm)
{
    size_t ln = strlen(nm); if (!ln) return 0;
    for (unsigned char* r = rb; r < re; r += RES_STRIDE)
        for (int o = 0; o + ln < 0x68; ++o) if (!memcmp(r + o, nm, ln + 1)) return r;
    return 0;
}
// Research 'res' additionally unlocks all building types whose name ends with 'suffix'. -1 = research missing.
int scr_research_unlock(const char* res, const char* suffix)
{
    unsigned char *tb, *te, *rb, *re;
    if (!ResTables(&tb, &te, &rb, &re)) return 0;
    unsigned char* rec = ResFind(rb, re, res);
    if (!rec) return -1;
    size_t ls = strlen(suffix); int added = 0;
    for (unsigned char* t = tb; t < te; t += BTYPE_STRIDE) {
        size_t lt = strnlen((const char*)t, 0x100);
        if (lt < ls || memcmp(t + lt - ls, suffix, ls)) continue;
        unsigned char** v = (unsigned char**)(rec + RES_UNLOCKVEC); int have = 0;
        for (unsigned char** p = (unsigned char**)v[0]; v[0] && p < (unsigned char**)v[1]; ++p) if (*p == t) have = 1;
        if (have) continue;
        unsigned char* tp = t;
        ((void (*)(void*, void*))(g_exe + 0x054960u))(v, &tp);
        H->log(TAG "  research: '%s' now also unlocks %s", res, (const char*)t); ++added;
    }
    return added;
}
// Building types whose name ends with 'suffix' do not wait for research 'res' ("*" = any) any more: they leave its list. -1 = research missing.
int scr_research_free(const char* res, const char* suffix)
{
    unsigned char *tb, *te, *rb, *re; if (!ResTables(&tb, &te, &rb, &re)) return 0;
    unsigned char* only = strcmp(res, "*") ? ResFind(rb, re, res) : 0; if (strcmp(res, "*") && !only) return -1; size_t ls = strlen(suffix); int gone = 0;
    for (unsigned char* r = rb; r < re; r += RES_STRIDE) {
        if (only && r != only) continue; unsigned char** v = (unsigned char**)(r + RES_UNLOCKVEC); if (!v[0] || v[1] <= v[0]) continue;
        unsigned char **a = (unsigned char**)v[0], **e = (unsigned char**)v[1], **k = a;
        for (unsigned char** p = a; p < e; ++p) { size_t lt = strnlen((const char*)*p, 0x100);
            if (lt >= ls && !memcmp(*p + lt - ls, suffix, ls)) { H->log(TAG "  research: %s does not wait for a research any more", (const char*)*p); ++gone; } else *k++ = *p; }
        v[1] = (unsigned char*)k; }
    return gone;
}
// Called by the core after the game has read its researches (hook in part_b.c).
// First the research from scrubber.ini (tree of the game), otherwise wr_chf of the W&R++ tree.
void scrubber_research_loaded(void)
{
    if (!scr_research_on) return;
    static const char kTreeRes[] = "wr_chf";
    int n = scr_research_unlock(s_resName, s_bldSuffix);
    if (n < 0) {
        n = scr_research_unlock(kTreeRes, s_bldSuffix);
        if (n < 0) { H->log(TAG "  research: neither '%s' nor '%s' found - the workshop is always available", s_resName, kTreeRes); return; }
        H->log(TAG "  research: '%s' not found, used '%s' of the own research tree", s_resName, kTreeRes);
    }
}

// ------------------------------------------------------------- texts: GetString is hooked to name the building ($NAME 9100003)
typedef wchar_t* (*t_GetString)(void* lang, int id);
static t_GetString g_getString;
// ui_trace: which code asks for which text - to find the building window
#define MAX_TR 8192
static int      s_uiTrace;
static unsigned g_trCaller[MAX_TR]; static int g_trId[MAX_TR]; static unsigned g_trCount[MAX_TR];
static volatile LONG g_ntr;
static void TraceText(unsigned caller, int id)
{
    int n = g_ntr;
    for (int i = 0; i < n; ++i) if (g_trCaller[i] == caller && g_trId[i] == id) { ++g_trCount[i]; return; }
    if (n >= MAX_TR) return;
    g_trCaller[n] = caller; g_trId[n] = id; g_trCount[n] = 1; g_ntr = n + 1;
}
static void DumpTrace(void)
{
    int n = g_ntr; if (!n) return;
    H->log(TAG "  ui trace: %d caller/id pairs", n);
    char line[600]; int k = 0;
    for (int i = 0; i < n; ++i) {
        k += wsprintfA(line + k, " %X:%d*%u", g_trCaller[i], g_trId[i], g_trCount[i]);
        if (k > 500 || i == n - 1) { H->log(TAG "  ui%s", line); k = 0; }
    }
    g_ntr = 0;
}
// IAT entry: remember the caller's r13 (the repair office window keeps its building there), then go on
unsigned long long scr_callerR13;
void* scr_gsTarget;
__asm__(".text\n.globl scr_GetStringEntry\nscr_GetStringEntry:\n\tjmp *scr_gsTarget(%rip)\n");   // r13 schreibt LuaGsStub
extern void scr_GetStringEntry(void);

// ------------------------------------------------------------- languages: English texts in the code, German/Russian from this table
static int g_lang = -1;          // 0 de, 1 en, 2 ru (columns of kTr; column 1 is the key)
static const wchar_t* const kTr[][3] = {
    { L"Patronentausch l\x00e4" L"uft: %d", L"Cartridge swaps running: %d", L"\x0417" L"\x0430" L"\x043c" L"\x0435" L"\x043d" L"\x0430" L" \x043a" L"\x0430" L"\x0440" L"\x0442" L"\x0440" L"\x0438" L"\x0434" L"\x0436" L"\x0435" L"\x0439" L": %d" },
    { L"Keine Filterpatrone f\x00e4" L"llig", L"No filter cartridge due", L"\x0417" L"\x0430" L"\x043c" L"\x0435" L"\x043d" L"\x0430" L" \x043a" L"\x0430" L"\x0440" L"\x0442" L"\x0440" L"\x0438" L"\x0434" L"\x0436" L"\x0435" L"\x0439" L" \x043d" L"\x0435" L" \x0442" L"\x0440" L"\x0435" L"\x0431" L"\x0443" L"\x0435" L"\x0442" L"\x0441" L"\x044f" },
    { L"Fabrik der Filterwerkstatt zuweisen", L"Assign factory to the filter workshop", L"\x041d" L"\x0430" L"\x0437" L"\x043d" L"\x0430" L"\x0447" L"\x0438" L"\x0442" L"\x044c" L" \x0437" L"\x0430" L"\x0432" L"\x043e" L"\x0434" L" \x043c" L"\x0430" L"\x0441" L"\x0442" L"\x0435" L"\x0440" L"\x0441" L"\x043a" L"\x043e" L"\x0439" },
    { L"Keine Abgase - braucht keinen Filter", L"No exhaust - needs no filter", L"\x041d" L"\x0435" L"\x0442" L" \x0432" L"\x044b" L"\x0431" L"\x0440" L"\x043e" L"\x0441" L"\x043e" L"\x0432" L" - \x0444" L"\x0438" L"\x043b" L"\x044c" L"\x0442" L"\x0440" L" \x043d" L"\x0435" L" \x043d" L"\x0443" L"\x0436" L"\x0435" L"\x043d" },
    { L"Schon zugewiesen", L"Already assigned", L"\x0423" L"\x0436" L"\x0435" L" \x043d" L"\x0430" L"\x0437" L"\x043d" L"\x0430" L"\x0447" L"\x0435" L"\x043d" },
    { L"Fabrik auf der Karte zuweisen", L"Assign a factory on the map", L"\x041d" L"\x0430" L"\x0437" L"\x043d" L"\x0430" L"\x0447" L"\x0438" L"\x0442" L"\x044c" L" \x0437" L"\x0430" L"\x0432" L"\x043e" L"\x0434" L" \x043d" L"\x0430" L" \x043a" L"\x0430" L"\x0440" L"\x0442" L"\x0435" },
    { L"Fabrik auf der Karte anklicken ...", L"Click a factory on the map ...", L"\x0429" L"\x0451" L"\x043b" L"\x043a" L"\x043d" L"\x0438" L"\x0442" L"\x0435" L" \x043f" L"\x043e" L" \x0437" L"\x0430" L"\x0432" L"\x043e" L"\x0434" L"\x0443" L" \x043d" L"\x0430" L" \x043a" L"\x0430" L"\x0440" L"\x0442" L"\x0435" L" ..." },
    { L"Fabrik zuweisen", L"Assign factory", L"\x041d" L"\x0430" L"\x0437" L"\x043d" L"\x0430" L"\x0447" L"\x0438" L"\x0442" L"\x044c" L" \x0437" L"\x0430" L"\x0432" L"\x043e" L"\x0434" },
    { L"Dieser Werkstatt zugewiesene Fabriken", L"Factories assigned to this workshop", L"\x0417" L"\x0430" L"\x0432" L"\x043e" L"\x0434" L"\x044b" L" \x044d" L"\x0442" L"\x043e" L"\x0439" L" \x043c" L"\x0430" L"\x0441" L"\x0442" L"\x0435" L"\x0440" L"\x0441" L"\x043a" L"\x043e" L"\x0439" },
    { L"Filter", L"Filter", L"\x0424" L"\x0438" L"\x043b" L"\x044c" L"\x0442" L"\x0440" },
    { L"Status", L"Status", L"\x0421" L"\x0442" L"\x0430" L"\x0442" L"\x0443" L"\x0441" },
    { L"Zugewiesene Fabriken", L"Assigned factories", L"\x041d" L"\x0430" L"\x0437" L"\x043d" L"\x0430" L"\x0447" L"\x0435" L"\x043d" L"\x043d" L"\x044b" L"\x0435" L" \x0437" L"\x0430" L"\x0432" L"\x043e" L"\x0434" L"\x044b" },
    { L"in Arbeit %d %%", L"working %d %%", L"\x0432" L" \x0440" L"\x0430" L"\x0431" L"\x043e" L"\x0442" L"\x0435" L" %d %%" },
    { L"Wartung", L"maintenance", L"\x043e" L"\x0431" L"\x0441" L"\x043b" L"\x0443" L"\x0436" L"\x0438" L"\x0432" L"\x0430" L"\x043d" L"\x0438" L"\x0435" },
    { L"unterwegs", L"on the way", L"\x0432" L" \x043f" L"\x0443" L"\x0442" L"\x0438" },
    { L"f\x00e4" L"llig", L"due", L"\x043f" L"\x043e" L"\x0440" L"\x0430" L" \x043c" L"\x0435" L"\x043d" L"\x044f" L"\x0442" L"\x044c" },
    { L"in Ordnung", L"fine", L"\x0432" L" \x043f" L"\x043e" L"\x0440" L"\x044f" L"\x0434" L"\x043a" L"\x0435" },
    { L"Chemie %d %%", L"chem. %d %%", L"\x0445" L"\x0438" L"\x043c" L". %d %%" },
    { L"Kohle %d %%", L"coal %d %%", L"\x0443" L"\x0433" L"\x043e" L"\x043b" L"\x044c" L" %d %%" },
    { L"Nicht mehr versorgen", L"Stop serving", L"\x041d" L"\x0435" L" \x043e" L"\x0431" L"\x0441" L"\x043b" L"\x0443" L"\x0436" L"\x0438" L"\x0432" L"\x0430" L"\x0442" L"\x044c" },
    { L"Zuweisung entfernen", L"Remove assignment", L"\x0423" L"\x0431" L"\x0440" L"\x0430" L"\x0442" L"\x044c" L" \x043d" L"\x0430" L"\x0437" L"\x043d" L"\x0430" L"\x0447" L"\x0435" L"\x043d" L"\x0438" L"\x0435" },
    { L"(Reichweite wird berechnet ...)", L"(computing reach ...)", L"(\x0440" L"\x0430" L"\x0441" L"\x0447" L"\x0451" L"\x0442" L" \x0437" L"\x043e" L"\x043d" L"\x044b" L" ...)" },
    { L"keine Fabrik zugewiesen", L"no factory assigned", L"\x043d" L"\x0435" L"\x0442" L" \x043d" L"\x0430" L"\x0437" L"\x043d" L"\x0430" L"\x0447" L"\x0435" L"\x043d" L"\x043d" L"\x044b" L"\x0445" L" \x0437" L"\x0430" L"\x0432" L"\x043e" L"\x0434" L"\x043e" L"\x0432" },
    { L"Patronentausch ab", L"Swap cartridge at", L"\x0417" L"\x0430" L"\x043c" L"\x0435" L"\x043d" L"\x0430" L" \x043f" L"\x0440" L"\x0438" L" \x0438" L"\x0437" L"\x043d" L"\x043e" L"\x0441" L"\x0435" },
    { L"Fr\x00fc" L"her tauschen", L"Swap earlier", L"\x041c" L"\x0435" L"\x043d" L"\x044f" L"\x0442" L"\x044c" L" \x0440" L"\x0430" L"\x043d" L"\x044c" L"\x0448" L"\x0435" },
    { L"Sp\x00e4" L"ter tauschen", L"Swap later", L"\x041c" L"\x0435" L"\x043d" L"\x044f" L"\x0442" L"\x044c" L" \x043f" L"\x043e" L"\x0437" L"\x0436" L"\x0435" },
    { L"* = von Hand zugewiesen", L"* = assigned by hand", L"* = \x043d" L"\x0430" L"\x0437" L"\x043d" L"\x0430" L"\x0447" L"\x0435" L"\x043d" L" \x0432" L"\x0440" L"\x0443" L"\x0447" L"\x043d" L"\x0443" L"\x044e" },
    { L"Verpasste Tausche: %u ohne Material, %u M\x00fc" L"ll voll", L"Missed swaps: %u no material, %u waste full", L"\x041f" L"\x0440" L"\x043e" L"\x043f" L"\x0443" L"\x0449" L"\x0435" L"\x043d" L"\x043e" L": %u \x043d" L"\x0435" L"\x0442" L" \x043c" L"\x0430" L"\x0442" L"\x0435" L"\x0440" L"\x0438" L"\x0430" L"\x043b" L"\x043e" L"\x0432" L", %u \x043c" L"\x0443" L"\x0441" L"\x043e" L"\x0440" L" \x043f" L"\x043e" L"\x043b" L"\x043e" L"\x043d" },
    { L"Filterpatronen:", L"Filter cartridges:", L"\x0424" L"\x0438" L"\x043b" L"\x044c" L"\x0442" L"\x0440" L"-\x043a" L"\x0430" L"\x0440" L"\x0442" L"\x0440" L"\x0438" L"\x0434" L"\x0436" L"\x0438" L":" },
    { L"Tausch", L"Swaps", L"\x0417" L"\x0430" L"\x043c" L"\x0435" L"\x043d" L"\x044b" },
    { L"Verschlei\x00df", L"Wear", L"\x0418" L"\x0437" L"\x043d" L"\x043e" L"\x0441" },
    { L"Wirkung", L"Effect", L"\x042d" L"\x0444" L"\x0444" L"\x0435" L"\x043a" L"\x0442" },
    { L"keine Fabrik mit Abgasen in Reichweite", L"no factory with exhaust in reach", L"\x043d" L"\x0435" L"\x0442" L" \x0437" L"\x0430" L"\x0432" L"\x043e" L"\x0434" L"\x043e" L"\x0432" L" \x0441" L" \x0432" L"\x044b" L"\x0431" L"\x0440" L"\x043e" L"\x0441" L"\x0430" L"\x043c" L"\x0438" L" \x0440" L"\x044f" L"\x0434" L"\x043e" L"\x043c" },
    { L"Tausch ab %d %%   verpasst: %u Material, %u M\x00fc" L"ll voll", L"Swap at %d %%   missed: %u material, %u waste full", L"\x0417" L"\x0430" L"\x043c" L"\x0435" L"\x043d" L"\x0430" L" \x043f" L"\x0440" L"\x0438" L" %d %%   \x043f" L"\x0440" L"\x043e" L"\x043f" L"\x0443" L"\x0449" L"\x0435" L"\x043d" L"\x043e" L": %u \x043c" L"\x0430" L"\x0442" L"., %u \x043c" L"\x0443" L"\x0441" L"\x043e" L"\x0440" },
    { L"Auftr\x00e4ge laufen: %d", L"Service jobs running: %d", L"\x0417\x0430\x044f\x0432\x043a\x0438: %d" },
    { L"Kein Auftrag f\x00e4llig", L"No service job due", L"\x041d\x0435\x0442 \x0437\x0430\x044f\x0432\x043e\x043a" },
    { L"Filterwerkstatt", L"Filter workshop", L"\x0424" L"\x0438" L"\x043b" L"\x044c" L"\x0442" L"\x0440" L"\x043e" L"\x0432" L"\x0430" L"\x043b" L"\x044c" L"\x043d" L"\x0430" L"\x044f" L" \x043c" L"\x0430" L"\x0441" L"\x0442" L"\x0435" L"\x0440" L"\x0441" L"\x043a" L"\x0430" L"\x044f" },
};
static int Lang(void)
{
    if (g_lang >= 0) return g_lang;
    if (!g_getString) return 1;
    const wchar_t* w = g_getString(g_exe + 0x9E15A0, 4109);        // "Muell" / "Waste" / ...
    if (!w || !rd(w, 4)) return 1;
    if (w[0] == L'M' && (w[1] == 0x00fc || w[1] == L'u')) g_lang = 0;
    else if (w[0] >= 0x0400 && w[0] <= 0x04ff) g_lang = 2;
    else g_lang = 1;
    H->log(TAG "  language: %s", g_lang == 0 ? "German" : g_lang == 2 ? "Russian" : "English");
    return g_lang;
}
static const wchar_t* TR(const wchar_t* en)
{
    int l = Lang();
    if (l == 1) return en;
    for (size_t i = 0; i < sizeof kTr / sizeof kTr[0]; ++i) if (!lstrcmpW(kTr[i][1], en)) return kTr[i][l];
    return en;
}


// ------------------------------------------------------------- build menu: put the workshop under waste / recycling
// The build menu: groups at exe+0xA2B888 (0xB0 each), group+0x50 = items (0x30 each), item+0 = shown tool,
// item+8 = vector of tools (the variants in the sub menu), tool+0x48 = building type. The workshop is taken out of
// whatever item holds it and added to the item that holds the recycling plants.
#define RVA_MENU      0xA2B888u
#define MENU_GSTRIDE  0xB0
#define MENU_ISTRIDE  0x30
static char s_menuNear[64] = "waste_treatment_plant_v2";
static int  g_menuLogged;
static int IsOurType(unsigned char* t, unsigned char* tb, unsigned char* te)
{
    if (!t || t < tb || t >= te) return 0;
    size_t ls = strlen(s_bldSuffix), lt = strnlen((const char*)t, 0x100);
    return lt >= ls && !memcmp(t + lt - ls, s_bldSuffix, ls);
}
static unsigned char* ToolType(unsigned char* d) { return (d && rd(d + 0x48, 8)) ? *(unsigned char**)(d + 0x48) : 0; }
// own button for the workshop in the group of the waste plants, right after the item 'menue_neben'
static void MoveMenuEntry(void)
{
    unsigned char* tb = *(unsigned char**)(g_exe + RVA_BTYPES); unsigned char* te = *(unsigned char**)(g_exe + RVA_BTYPES + 8);
    unsigned char* gb = *(unsigned char**)(g_exe + RVA_MENU);    unsigned char* ge = *(unsigned char**)(g_exe + RVA_MENU + 8);
    if (!tb || te <= tb || !gb || ge <= gb || (ge - gb) % MENU_GSTRIDE || !rd(gb, (size_t)(ge - gb))) return;
    size_t ln = strlen(s_menuNear);
    unsigned char* mine = 0; unsigned char* tgtGroup = 0; size_t tgtIdx = 0; int haveOwn = 0, moved = 0;
    for (unsigned char* g = gb; g < ge; g += MENU_GSTRIDE) {
        unsigned char** iv = (unsigned char**)(g + 0x50);
        if (!iv[0] || iv[1] <= iv[0] || (iv[1] - iv[0]) % MENU_ISTRIDE || !rd(iv[0], (size_t)(iv[1] - iv[0]))) continue;
        for (unsigned char* it = iv[0]; it < iv[1]; ) {
            unsigned char* main = *(unsigned char**)it;
            unsigned char** v = (unsigned char**)(it + 8);
            unsigned char* mt = ToolType(main);
            if (mt && mt >= tb && mt < te && strnlen((const char*)mt, 0x100) == ln && !memcmp(mt, s_menuNear, ln)) { tgtGroup = g; tgtIdx = (size_t)(it - iv[0]) / MENU_ISTRIDE; }
            // our tool among the variants of an item: take it out
            if (v[0] && v[1] > v[0] && rd(v[0], (size_t)(v[1] - v[0])))
                for (unsigned char** p = (unsigned char**)v[0]; p < (unsigned char**)v[1]; ) {
                    if (IsOurType(ToolType(*p), tb, te) && !(v[1] - v[0] == 8 && main == *p && g == tgtGroup)) {
                        mine = *p;
                        memmove(p, p + 1, (size_t)((unsigned char**)v[1] - (p + 1)) * 8); v[1] -= 8; ++moved;
                        continue;
                    }
                    ++p;
                }
            if (IsOurType(ToolType(main), tb, te)) {
                int empty = !v[0] || v[1] <= v[0];
                if (empty && g != tgtGroup) {                     // a button of its own somewhere else: remove it
                    mine = main;
                    size_t idx = (size_t)(it - iv[0]) / MENU_ISTRIDE;
                    memmove(it, it + MENU_ISTRIDE, (size_t)(iv[1] - (it + MENU_ISTRIDE)));
                    iv[1] -= MENU_ISTRIDE; ++moved;
                    unsigned int** sv = (unsigned int**)(g + 0x80);       // section starts after it move one up
                    if (sv[0] && sv[1] > sv[0] && rd(sv[0], (size_t)((unsigned char*)sv[1] - (unsigned char*)sv[0])))
                        for (unsigned int* q = sv[0]; q < sv[1]; ++q) if (*q > idx) --*q;
                    continue;
                }
                if (empty) haveOwn = 1;
                else {                                            // the shown tool of a mixed item: show another one
                    mine = main; *(unsigned char**)it = *(unsigned char**)v[0];
                }
            }
            it += MENU_ISTRIDE;
        }
    }
    if (!tgtGroup) { if (!g_menuLogged) H->log(TAG "  menu: no button '%s' found", s_menuNear); g_menuLogged = 1; return; }
    if (haveOwn || !mine) { if (moved && !g_menuLogged) H->log(TAG "  menu: workshop entries cleaned (%d)", moved); return; }
    // new item after the target: emplace at the end, then rotate it into place
    unsigned char** iv = (unsigned char**)(tgtGroup + 0x50);
    __attribute__((aligned(16))) unsigned char item[MENU_ISTRIDE];
    memset(item, 0, sizeof item);
    *(unsigned char**)item = mine;
    ((void (*)(void*, void*))(g_exe + 0x0A62A0u))(iv, item);
    size_t n = (size_t)(iv[1] - iv[0]) / MENU_ISTRIDE, pos = tgtIdx + 1;
    if (pos < n - 1) {
        unsigned char tmp[MENU_ISTRIDE];
        memcpy(tmp, iv[0] + (n - 1) * MENU_ISTRIDE, MENU_ISTRIDE);
        memmove(iv[0] + (pos + 1) * MENU_ISTRIDE, iv[0] + pos * MENU_ISTRIDE, (n - 1 - pos) * MENU_ISTRIDE);
        memcpy(iv[0] + pos * MENU_ISTRIDE, tmp, MENU_ISTRIDE);
        unsigned int** sv = (unsigned int**)(tgtGroup + 0x80);
        if (sv[0] && sv[1] > sv[0] && rd(sv[0], (size_t)((unsigned char*)sv[1] - (unsigned char*)sv[0])))
            for (unsigned int* q = sv[0]; q < sv[1]; ++q) if (*q >= pos) ++*q;
    }
    H->log(TAG "  menu: workshop has its own button after %s (%d entr%s moved)", s_menuNear, moved, moved == 1 ? "y" : "ies");
}

int svc_is_office(unsigned char* b); int svc_running(unsigned char* office);
static wchar_t* GetStringDetour(void* lang, int id)
{
    if (s_menuNear[0]) {                               // UI thread: check the build menu now and then
        static DWORD t; DWORD now = GetTickCount();
        if (now - t > 3000u) { t = now; MoveMenuEntry(); }
    }
    if (s_uiTrace) {
        unsigned char* ra = (unsigned char*)__builtin_return_address(0);
        if (ra >= g_exe && ra < g_exe + H->exeSize) TraceText((unsigned)(ra - g_exe), id);
    }
    if (id == 4340) {
        unsigned char* ra = (unsigned char*)__builtin_return_address(0);
        unsigned char* b = (unsigned char*)scr_callerR13;   // r13 of the window code = the office shown
        if (ra == g_exe + 0x788584) {
            int mine = 0; for (int i = 1; b && i <= (int)g_winTbl[0] && i <= 16; ++i) if ((unsigned char*)g_winTbl[i] == b) mine = 1;
            if (g_statusColor) *g_statusColor = mine ? 0xff009900u : 0xff990000u;   // the line is printed right after, in this colour
            if (mine) {
                int svc = svc_is_office(b);
                int run = svc ? svc_running(b) : RunningJobs(b);
                static wchar_t buf[64];
                if (run) { wsprintfW(buf, svc ? TR(L"Service jobs running: %d") : TR(L"Cartridge swaps running: %d"), run); return buf; }
                return (wchar_t*)(svc ? TR(L"No service job due") : TR(L"No filter cartridge due"));
            }
        }
    }
    if (id == 9100003) return (wchar_t*)TR(L"Filter workshop");
    return g_getString(lang, id);
}


// ------------------------------------------------------------- service vehicles (Filterwerkstatt, repair office 0x6C)
// A Filterwerkstatt swaps cartridges with its own service vehicles. For a due filter the plugin puts a
// repair job into the workshop's job list (building+0xFF0, 0x48 bytes each) whose target is a stand-in
// "vehicle" (zeroed block, +0x4F8/+0x4F0 = the factory) and whose resource list is the cartridge.
// The workshop then sends a vehicle with the material; when the game removes the finished job the
// plugin swaps the filter. The game's own repair jobs are not created for a Filterwerkstatt.
#define RVA_JOBCREATE  0x1C69C0u
#define RVA_JOBSCAN    0x1C5AE0u
#define RVA_VECGROW    0x0C9690u
#define RVA_ADDJOB     0x1C6B10u
#define RVA_FREE       0x001A90u
typedef unsigned (*t_AddJob)(void* a, unsigned char* office, unsigned char* job);
typedef void (*t_Free)(void* p, u64 n, u64 size);
static t_AddJob g_addJob;
static t_Free g_free;
#define T_KIND         0x368
#define KIND_REPAIR    0x6C
static const unsigned char kJobScanSig[16] = { 0x48,0x8B,0xC4, 0x44,0x89,0x40,0x18, 0x48,0x89,0x48,0x08, 0x55, 0x56, 0x57, 0x41,0x54 };
typedef unsigned (*t_JobCreate)(void* world, unsigned char* office, unsigned char* vehicle, int state);
typedef void (*t_JobScan)(void* a, unsigned char* office, int n);
typedef void (*t_VecGrow)(void* vec, u64 n);
static t_JobScan   g_origJobScan;
static t_VecGrow   g_vecGrow;
static int   s_jobWorkers = 2;
typedef struct { unsigned char* fake; unsigned char* office; Filter* f; int seenWorker; float delivered; DWORD since; int coal; int doneSeen; float chemDone; } Pending;
#define MAX_PEND 256
static Pending g_p[MAX_PEND];

static int IsVehicleScrubber(unsigned char* b)
{
    unsigned char* ty = rd(b + B_TYPE, 8) ? *(unsigned char**)(b + B_TYPE) : 0;
    return ty && rd(ty + T_KIND, 4) && *(int*)(ty + T_KIND) == KIND_REPAIR;
}
static int IsMine(unsigned char* b) { for (int i = 0; i < g_n; ++i) if (g_s[i].b == b) return 1; return 0; }
int svc_is_office(unsigned char* b); int svc_running(unsigned char* office); static int SvcTypeMatch(unsigned char* b);
static int IsWorkshopType(unsigned char* b)       // name of the building type ends like the filter workshop
{
    unsigned char* ty = rd(b + B_TYPE, 8) ? *(unsigned char**)(b + B_TYPE) : 0;
    if (!ty || !rd(ty, 0x100)) return 0;
    size_t ls = strlen(s_bldSuffix), lt = strnlen((const char*)ty, 0x100);
    return ls && lt >= ls && !memcmp(ty + lt - ls, s_bldSuffix, ls);
}
static void JobScanDetour(void* a, unsigned char* office, int n)
{
    // by type, not by our lists: those are refreshed every few seconds, and a workshop just finished took vehicles in for repair until then (0.14.3)
    if (s_vehicles && office && (IsMine(office) || IsWorkshopType(office) || SvcTypeMatch(office)) && IsVehicleScrubber(office)) return;   // no ordinary repair jobs
    g_origJobScan(a, office, n);
}
static int RunningJobs(unsigned char* office) { int n = 0; for (int i = 0; i < g_np; ++i) if (g_p[i].office == office) ++n; return n; }
static unsigned char* FindJob(unsigned char* office, unsigned char* fake)
{
    unsigned char* jb = *(unsigned char**)(office + 0xFF0); unsigned char* je = *(unsigned char**)(office + 0xFF8);
    if (!jb || je < jb || (je - jb) % 0x48 || !rd(jb, (size_t)(je - jb))) return 0;
    for (unsigned char* j = jb; j < je; j += 0x48) if (*(unsigned char**)(j + 0x20) == fake) return j;
    return 0;
}
static void PushRes(unsigned char* job, void* res, float amount)
{
    if (!res || amount <= 0) return;
    unsigned char** v = (unsigned char**)(job + 0x30);           // begin, end, capacity
    if (v[1] == v[2]) g_vecGrow(job + 0x30, 1);
    if (!v[1]) return;
    *(void**)(v[1]) = res; *(float*)(v[1] + 8) = 0.0f; *(float*)(v[1] + 12) = amount;
    v[1] += 16;
}
static float Delivered(unsigned char* job)
{
    unsigned char* b = *(unsigned char**)(job + 0x30); unsigned char* e = *(unsigned char**)(job + 0x38);
    float d = 0; if (!b || e < b || !rd(b, (size_t)(e - b))) return 0;
    for (; b < e; b += 16) d += *(float*)(b + 8);
    return d;
}
// The job tile in the window shows the target vehicle's picture: type+0x7880/0x7980[idx]. A copy of the
// service vehicle's type with the cartridge resource's icon (resource+0x48) stands in for it.
static void DisplayName(unsigned char* b, wchar_t* out, int n);
static int s_cartIcon = 1;
static void* CartType(void* vt, int coal)
{
    static void* made[2]; static void* from[2];
    if (!s_cartIcon || !vt) return 0;
    if (made[coal] && from[coal] == vt) return made[coal];
    void* res = coal ? g_coal : g_mat[M_CHEM];
    if (!res || !rd((unsigned char*)res + 0x48, 8) || !*(void**)((unsigned char*)res + 0x48)) return 0;
    size_t n = 0x20000; while (n > 0xA000 && !rd(vt, n)) n -= 0x200;     // the type is bigger than 0x9F50
    if (n < 0xA000 || !rd(vt, n)) return 0;
    unsigned char* t = (unsigned char*)VirtualAlloc(NULL, 0x20000, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    if (!t) return 0;
    memcpy(t, vt, n);
    void* tex = *(void**)((unsigned char*)res + 0x48);
    for (int i = 0; i < 32; ++i) { *(void**)(t + 0x7880 + i * 8) = tex; *(void**)(t + 0x7980 + i * 8) = tex; }
    made[coal] = t; from[coal] = vt;
    return t;
}
// Looked at every 100 ms: what was delivered, and whether the game's own done-check (0x218500) already says
// "finished". A job that disappears after that was completed; one that disappears before was cancelled.
#define RVA_JOBDONE 0x218500u
static void TrackJobs(void)
{
    for (int i = 0; i < g_np; ++i) {
        Pending* p = &g_p[i];
        if (!rd(p->office, 0x1000)) continue;
        unsigned char* j = FindJob(p->office, p->fake);
        if (!j) continue;
        if (*(void**)(j + 0x28)) p->seenWorker = 1;
        float d = Delivered(j); if (d > p->delivered) p->delivered = d;
        unsigned char** rv = (unsigned char**)(j + 0x30);
        if (rv[0] && rv[1] > rv[0] && rd(rv[0], (size_t)(rv[1] - rv[0])))
            for (unsigned char* e = rv[0]; e < rv[1]; e += 16) if (*(void**)e == g_mat[M_CHEM]) p->chemDone = *(float*)(e + 8);
        if (rv[0] && rv[1] > rv[0] && ((unsigned char (*)(void*))(g_exe + RVA_JOBDONE))(j)) p->doneSeen = 1;
    }
}
static void ServiceJobs(void* world)
{
    // 0. factories that were demolished: forget their filter (also in the saved list), so a new building
    //    at the same place or at the same address starts fresh
    for (int i = 0; i < g_nf; ++i) {
        Filter* f = &g_f[i];
        if (!f->b || (rd(f->b, 0x1200) && !*(unsigned char*)(f->b + B_DEMOLISHED))) continue;
        for (int k = 0; k < g_nsaved; ++k) { float dx = g_saved[k].x - f->x, dz = g_saved[k].z - f->z; if (dx * dx + dz * dz < 1.0f) g_saved[k] = g_saved[--g_nsaved], --k; }
        H->log(TAG "  factory at %.0f/%.0f is gone - its filter is forgotten", (double)f->x, (double)f->z);
        f->b = 0; f->wear = 0; f->load = 0;
    }
    // 1. finished or vanished jobs
    for (int i = 0; i < g_np; ++i) {
        Pending* p = &g_p[i];
        unsigned char* j = (rd(p->office, 0x1000) && !*(unsigned char*)(p->office + B_DEMOLISHED)) ? FindJob(p->office, p->fake) : 0;
        if (j && !p->f) continue;                            // cancelled because the factory is gone; waits until the game drops it
        if (j && p->f && (!p->f->b || !rd(p->f->b, 0x1200) || *(unsigned char*)(p->f->b + B_DEMOLISHED))) {
            *(float*)(j + 0x14) = 100.0f;                      // target gone: the game's done-check (0x218500) ends the job
            p->f = 0;                                          // no filter to swap any more
            *(unsigned char**)(p->fake + 0x4F8) = p->office; *(unsigned char**)(p->fake + 0x4F0) = p->office;
            p->seenWorker = 0; p->doneSeen = 0; p->delivered = 0;   // and it is not counted as a swap
            continue;
        }
        if (j) {
            if (*(void**)(j + 0x28)) p->seenWorker = 1;
            float d = Delivered(j); if (d > p->delivered) p->delivered = d;
            continue;
        }
        unsigned char* trash = TrashStore(p->office);
        float need = (p->coal ? 0.0f : s_cartChem) + s_cartFabric + s_cartSteel;
        if (p->f && (p->doneSeen || (p->seenWorker && p->delivered >= 0.95f * need))) {   // the game closes the job when the work is done; the last deliveries are often not seen   // done: the vehicle brought the cartridge
            Filter* f = p->f;
            float ash = (s_ashShare > 0 && g_ash) ? f->load * s_ashShare : 0.0f;
            if (ash > 0) AddWaste(trash, g_ash, ash, &g_ashOut);
            AddWaste(trash, g_wasteRes[M_N], f->load - ash, &g_wasteOut[M_N]);
            if (p->coal) {                                       // the coal is taken from the workshop's store now
                unsigned char* ks = g_coal ? SlotFor(p->office, g_coal, 0) : 0;
                float* kc = ks ? (float*)(ks + SLOT_CONTENT) : 0;
                if (kc) { if (*kc < s_cartCoal) H->log(TAG "  coal store had only %.2f t for the cartridge", (double)*kc); *kc -= s_cartCoal; if (*kc < 0) *kc = 0; }
                AddWaste(trash, g_coalWaste ? g_coalWaste : g_wasteRes[M_CHEM], s_cartCoal, 0);
            }
            else { AddWaste(trash, g_wasteRes[M_CHEM], s_cartChem, &g_wasteOut[M_CHEM]); g_used[M_CHEM] += s_cartChem; }
            AddWaste(trash, g_wasteRes[M_FABRIC], s_cartFabric, &g_wasteOut[M_FABRIC]);
            AddWaste(trash, g_wasteRes[M_STEEL],  s_cartSteel,  &g_wasteOut[M_STEEL]);
            g_used[M_FABRIC] += s_cartFabric; g_used[M_STEEL] += s_cartSteel;
            f->load = 0; f->wear = 0; f->coal = p->coal; ++f->swaps; ++g_swaps; ++g_jobsDone;
            H->log(TAG "  service vehicle swapped the cartridge at %.0f/%.0f (delivered %.2f t)", (double)f->x, (double)f->z, (double)p->delivered);
        } else {
            ++g_jobsLost;
            H->log(TAG "  service job for %.0f/%.0f ended unfinished (delivered %.2f t) - filter not swapped", p->f ? (double)p->f->x : 0.0, p->f ? (double)p->f->z : 0.0, (double)p->delivered);
        }
        g_p[i] = g_p[--g_np]; --i;                                   // the stand-in block is kept (never freed)
    }
    // 1b. service vehicles left with a job that no longer exists (e.g. after loading a save) are released
    for (int s = 0; s < g_n; ++s) {
        unsigned char* off = g_s[s].b;
        if (!IsVehicleScrubber(off) || !rd(off, 0x1200)) continue;
        unsigned char* vb = *(unsigned char**)(off + 0xC70); unsigned char* ve = *(unsigned char**)(off + 0xC78);
        unsigned char* jb = *(unsigned char**)(off + 0xFF0); unsigned char* je = *(unsigned char**)(off + 0xFF8);
        if (!vb || ve <= vb || !rd(vb, (size_t)(ve - vb))) continue;
        for (unsigned char** pv = (unsigned char**)vb; pv < (unsigned char**)ve; ++pv) {
            unsigned char* v = *pv;
            if (!v || !rd(v + 0x50c, 4) || *(int*)(v + 0x50c) != 0x21) continue;
            int used = 0;
            if (jb && je > jb && rd(jb, (size_t)(je - jb))) for (unsigned char* j = jb; j < je; j += 0x48) if (*(unsigned char**)(j + 0x28) == v) used = 1;
            if (!used) { *(int*)(v + 0x50c) = -1; H->log(TAG "  released a service vehicle without a job"); }
        }
    }
    // 2. new jobs for due filters
    for (int s = 0; s < g_n; ++s) {
        unsigned char* off = g_s[s].b;
        if (!IsVehicleScrubber(off) || !rd(off, 0x1200)) continue;
        *(unsigned char*)(off + 0x11C1) = 1;                  // "repair when idle" - hidden in the window, kept on
        RefreshReach(off);                                    // which factories it serves, every 10 s
        float r2 = s_radius * s_radius;
        for (int i = 0; i < g_nf && g_np < MAX_PEND; ++i) {
            Filter* f = &g_f[i];
            if (!f->b || f->wear < s_swapAt) continue;
            (void)r2;
            if (!InReach(off, g_s[s].x, g_s[s].z, f->b, f->x, f->z)) continue;
            int busy = 0; for (int k = 0; k < g_np; ++k) if (g_p[k].f == f) busy = 1;
            if (busy) continue;
            {   // room for the old cartridge and its dirt in the waste store, also for the jobs already running
                float room = StoreRoom(TrashStore(off)), want = 0;
                for (int k = 0; k < g_np; ++k) if (g_p[k].office == off && g_p[k].f) want += g_p[k].f->load + s_cartChem + s_cartFabric + s_cartSteel;
                want += f->load + s_cartChem + s_cartFabric + s_cartSteel;
                if (room < want) { static DWORD t; if (GetTickCount() - t > 60000u) { t = GetTickCount(); ++g_swapFull; H->log(TAG "  waste store of the workshop is full - no new cartridge jobs"); } continue; }
            }
            unsigned char* fake = (unsigned char*)VirtualAlloc(NULL, 0x2000, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
            if (!fake) return;
            *(unsigned char**)(fake + 0x4F8) = f->b;
            *(unsigned char**)(fake + 0x4F0) = f->b;
            {   // the job list in the window draws the target's vehicle type: borrow the workshop's own
                unsigned char* vb = *(unsigned char**)(off + 0xC70); unsigned char* ve = *(unsigned char**)(off + 0xC78);
                unsigned char* v0 = (vb && ve > vb && rd(vb, 8)) ? *(unsigned char**)vb : 0;
                if (!v0 || !rd(v0, 0x1750) || !*(void**)(v0 + 0x1748)) { VirtualFree(fake, 0, MEM_RELEASE); continue; }   // no service vehicle yet
                *(void**)(fake + 0x1748) = *(void**)(v0 + 0x1748);
                *(int*)(fake + 0x1738) = *(int*)(v0 + 0x1738);
            }
            // build the job as 0x217E30 would, then hand it to the game's own "add job" (0x1C6B10),
            // which copies it into the list and at once looks for a free service vehicle
            __attribute__((aligned(16))) unsigned char job[0x48];
            memset(job, 0, sizeof job);
            *(int*)(job + 4) = 2;                          // repair on site
            *(int*)(job + 0xC) = s_jobWorkers;
            *(double*)(job + 0x18) = 1.0;
            *(unsigned char**)(job + 0x20) = fake;
            int coal = 0;
            {   // chemicals cartridge if there are chemicals for it, else one with coal
                unsigned char* cs = SlotFor(off, g_mat[M_CHEM], 0); unsigned char* ks = g_coal ? SlotFor(off, g_coal, 0) : 0;
                float c = cs ? *(float*)(cs + SLOT_CONTENT) : 0, k = ks ? *(float*)(ks + SLOT_CONTENT) : 0;
                float reserved = 0; for (int q = 0; q < g_np; ++q) if (g_p[q].office == off && !g_p[q].coal) { float r = s_cartChem - g_p[q].chemDone; if (r > 0) reserved += r; }
                float reservedK = 0; for (int q = 0; q < g_np; ++q) if (g_p[q].office == off && g_p[q].coal) reservedK += s_cartCoal;
                if (s_coalMode == 2) coal = 1;
                else if (s_coalMode == 0 && c - reserved < s_cartChem && ks && k - reservedK >= s_cartCoal) coal = 1;
            }
            if (!coal) PushRes(job, g_mat[M_CHEM], s_cartChem);      // coal stays in the workshop: vans cannot load bulk goods
            { void* ct = CartType(*(void**)(fake + 0x1748), coal); if (ct) { *(void**)(fake + 0x1748) = ct; *(int*)(fake + 0x1738) = 0; } }
            {   // the job tile shows the target's own name (vehicle+0x108 flag, name at +0x10A): the factory
                wchar_t fn[32]; DisplayName(f->b, fn, 32); fn[31] = 0;
                lstrcpyW((wchar_t*)(fake + 0x10A), fn); *(unsigned char*)(fake + 0x108) = 1; }
            PushRes(job, g_mat[M_FABRIC], s_cartFabric);
            PushRes(job, g_mat[M_STEEL], s_cartSteel);
            g_addJob(world, off, job);
            if (*(unsigned char**)(job + 0x30)) g_free(*(void**)(job + 0x30), (u64)((*(unsigned char**)(job + 0x40) - *(unsigned char**)(job + 0x30)) / 16), 16);
            unsigned char* j = FindJob(off, fake);
            if (!j) { H->log(TAG "  could not create a service job"); VirtualFree(fake, 0, MEM_RELEASE); continue; }
            Pending* p = &g_p[g_np++]; p->fake = fake; p->office = off; p->f = f; p->seenWorker = 0; p->delivered = 0; p->since = GetTickCount(); p->coal = coal; p->doneSeen = 0; p->chemDone = 0;
            ++g_jobsMade;
            H->log(TAG "  service job: %s cartridge for %.0f/%.0f (wear %d %%)", coal ? "coal" : "chemicals", (double)f->x, (double)f->z, (int)(f->wear * 100));
        }
    }
}


// ============================================================= service vehicles: jobs for Lua
// A service building is a repair office (kind 0x6C) like the filter workshop, recognised by the end of its type name (service_register in Lua).
// Lua decides when something is due and creates a job with svc_job: a repair job as for the filter workshop, with a stand-in "vehicle" whose place is
// the building to be served, and a list of material. A van drives there; when the game closes the job, it is done (or lost). Lua asks for the state.
#define SVC_MAXSUF 8
#define SVC_MAXOFF 64
#define SVC_MAXJOB 512
static char  g_svcSuf[SVC_MAXSUF][48]; static int g_nSvcSuf;
static unsigned char* g_svcOff[SVC_MAXOFF]; static int g_nSvcOff;
typedef struct { int id; unsigned char* fake; unsigned char* office; unsigned char* target; float need, delivered, prog; int seenWorker, doneSeen, state; } SvcJob;   // prog: letzter gesehener Arbeitsfortschritt (job+0x14, 0..100)   // state 1 laeuft, 2 fertig, 3 abgebrochen
static SvcJob g_sj[SVC_MAXJOB]; static int g_nsj, g_svcNextId = 1;
static unsigned char* g_svcFree[SVC_MAXJOB]; static int g_nSvcFree;          // stand-in blocks to use again
static DWORD g_svcLastScan, g_svcLastTrack, g_svcLastHouse;

static int SvcTypeMatch(unsigned char* b)
{
    unsigned char* ty = (b && rd(b + B_TYPE, 8)) ? *(unsigned char**)(b + B_TYPE) : 0;
    if (!ty || !rd(ty, 0x100) || !rd(ty + T_KIND, 4) || *(int*)(ty + T_KIND) != KIND_REPAIR) return 0;
    size_t lt = strnlen((const char*)ty, 0x100);
    for (int i = 0; i < g_nSvcSuf; ++i) { size_t ls = strlen(g_svcSuf[i]); if (lt >= ls && !memcmp(ty + lt - ls, g_svcSuf[i], ls)) return 1; }
    return 0;
}
int svc_is_office(unsigned char* b) { for (int i = 0; i < g_nSvcOff; ++i) if (g_svcOff[i] == b) return 1; return 0; }
int svc_register(const char* suffix)
{
    if (!suffix || !*suffix) return 0;
    for (int i = 0; i < g_nSvcSuf; ++i) if (!strcmp(g_svcSuf[i], suffix)) return 1;
    if (g_nSvcSuf >= SVC_MAXSUF) return 0;
    lstrcpynA(g_svcSuf[g_nSvcSuf++], suffix, 48); g_svcLastScan = 0;
    return 1;
}
static void SvcScan(void)
{
    unsigned char* w = g_exe + RVA_REGISTRY;
    g_nSvcOff = 0;
    if (!g_nSvcSuf || !rd(w + W_BUILDINGS, 16)) { UpdateWinTable(); return; }
    unsigned char** bb = *(unsigned char***)(w + W_BUILDINGS); unsigned char** be = *(unsigned char***)(w + W_BUILDINGS_END);
    if (!bb || be < bb || (size_t)(be - bb) > 2000000 || (be > bb && !rd(bb, (size_t)(be - bb) * 8))) return;
    for (unsigned char** p = bb; p < be && g_nSvcOff < SVC_MAXOFF; ++p) {
        unsigned char* b = *p;
        if (!b || !rd(b, 0x1200) || *(unsigned char*)(b + B_DEMOLISHED)) continue;
        if (SvcTypeMatch(b)) { g_svcOff[g_nSvcOff++] = b; *(unsigned char*)(b + 0x11C1) = 1; }   // "repair when idle" on
    }
    UpdateWinTable();
}
static int SvcIsFake(unsigned char* v) { for (int i = 0; i < g_nsj; ++i) if (g_sj[i].fake == v && g_sj[i].state == 1) return 1; return 0; }
int svc_running(unsigned char* office) { int n = 0; for (int i = 0; i < g_nsj; ++i) if (g_sj[i].office == office && g_sj[i].state == 1) ++n; return n; }

// new job: res/amt = material (name of the good, tonnes). Returns the number of the job, 0 = not possible
static void* g_svcWorld;
int svc_job(unsigned char* office, unsigned char* target, const char** res, const float* amt, int n, int workers, const char** why)
{
    *why = "";
    if (!g_addJob || !g_vecGrow || !g_free) { *why = "service vehicles off (scrubber.ini vehicles=0)"; return 0; }
    if (!svc_is_office(office)) { SvcScan(); if (!svc_is_office(office)) { *why = "not a service building"; return 0; } }
    if (!rd(office, 0x1200) || !target || !rd(target, 0x1200)) { *why = "building gone"; return 0; }
    for (int i = 0; i < g_nsj; ++i) if (g_sj[i].target == target && g_sj[i].office == office && g_sj[i].state == 1) { *why = "already running"; return 0; }
    if (g_nsj >= SVC_MAXJOB) {   // erledigte, abgeholte Eintraege wegraeumen
        int k = 0; for (int i = 0; i < g_nsj; ++i) if (g_sj[i].state == 1) g_sj[k++] = g_sj[i]; g_nsj = k;
        if (g_nsj >= SVC_MAXJOB) { *why = "too many jobs"; return 0; }
    }
    unsigned char* vb = *(unsigned char**)(office + 0xC70); unsigned char* ve = *(unsigned char**)(office + 0xC78);
    unsigned char* v0 = (vb && ve > vb && rd(vb, 8)) ? *(unsigned char**)vb : 0;
    if (!v0 || !rd(v0, 0x1750) || !*(void**)(v0 + 0x1748)) { *why = "no service vehicle yet"; return 0; }
    unsigned char* fake = g_nSvcFree ? g_svcFree[--g_nSvcFree] : (unsigned char*)VirtualAlloc(NULL, 0x2000, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    if (!fake) { *why = "no memory"; return 0; }
    memset(fake, 0, 0x2000);
    *(unsigned char**)(fake + 0x4F8) = target; *(unsigned char**)(fake + 0x4F0) = target;
    *(void**)(fake + 0x1748) = *(void**)(v0 + 0x1748); *(int*)(fake + 0x1738) = *(int*)(v0 + 0x1738);
    { wchar_t fn[32]; DisplayName(target, fn, 32); fn[31] = 0; lstrcpyW((wchar_t*)(fake + 0x10A), fn); *(unsigned char*)(fake + 0x108) = 1; }
    __attribute__((aligned(16))) unsigned char job[0x48];
    memset(job, 0, sizeof job);
    *(int*)(job + 4) = 2; *(int*)(job + 0xC) = workers > 0 ? workers : 2; *(double*)(job + 0x18) = 1.0;
    *(unsigned char**)(job + 0x20) = fake;
    float need = 0;
    for (int i = 0; i < n; ++i) { void* r = g_resGet(g_exe + RVA_REGISTRY, res[i]); if (r && amt[i] > 0) { PushRes(job, r, amt[i]); need += amt[i]; } }
    if (need <= 0) { g_svcFree[g_nSvcFree++] = fake; *why = "no known material"; return 0; }
    void* w = g_world ? (void*)g_world : g_svcWorld;   // like the game: the world pointer, not the registry
    if (!w) { g_svcFree[g_nSvcFree++] = fake; *why = "world not ready"; return 0; }
    g_addJob(w, office, job);
    if (*(unsigned char**)(job + 0x30)) g_free(*(void**)(job + 0x30), (u64)((*(unsigned char**)(job + 0x40) - *(unsigned char**)(job + 0x30)) / 16), 16);
    if (!FindJob(office, fake)) { g_svcFree[g_nSvcFree++] = fake; *why = "game refused the job"; return 0; }
    SvcJob* j = &g_sj[g_nsj++];
    memset(j, 0, sizeof *j); j->id = g_svcNextId++; j->fake = fake; j->office = office; j->target = target; j->need = need; j->state = 1;
    return j->id;
}
// Zustand: 1 laeuft, 2 erledigt, 3 abgebrochen, 0 unbekannt
int svc_state(int id, float* delivered, unsigned char** office, unsigned char** target)
{
    for (int i = 0; i < g_nsj; ++i) if (g_sj[i].id == id) {
        if (delivered) *delivered = g_sj[i].delivered; if (office) *office = g_sj[i].office; if (target) *target = g_sj[i].target;
        return g_sj[i].state;
    }
    return 0;
}
// every world tick
void svc_tick(void* world)
{
    if (world) g_svcWorld = world;
    DWORD now = GetTickCount();
    if (!g_nSvcSuf) return;
    if (now - g_svcLastScan > 5000u) { g_svcLastScan = now; SvcScan(); }
    if (now - g_svcLastTrack > 100u) {
        g_svcLastTrack = now;
        for (int i = 0; i < g_nsj; ++i) {
            SvcJob* p = &g_sj[i]; if (p->state != 1 || !rd(p->office, 0x1200)) continue;
            unsigned char* j = FindJob(p->office, p->fake); if (!j) continue;
            if (*(void**)(j + 0x28)) p->seenWorker = 1;
            float d = Delivered(j); if (d > p->delivered) p->delivered = d;
            float pr = *(float*)(j + 0x14); if (pr > p->prog && pr <= 100.0f) p->prog = pr;
            unsigned char** rv = (unsigned char**)(j + 0x30);
            if (rv[0] && rv[1] > rv[0] && ((unsigned char (*)(void*))(g_exe + RVA_JOBDONE))(j)) p->doneSeen = 1;
        }
    }
    if (now - g_svcLastHouse > 1000u) {
        g_svcLastHouse = now;
        for (int i = 0; i < g_nsj; ++i) {
            SvcJob* p = &g_sj[i]; if (p->state != 1) continue;
            int offOk = rd(p->office, 0x1200) && !*(unsigned char*)(p->office + B_DEMOLISHED);
            unsigned char* j = offOk ? FindJob(p->office, p->fake) : 0;
            int tgtOk = p->target && rd(p->target, 0x1200) && !*(unsigned char*)(p->target + B_DEMOLISHED);
            if (j && !tgtOk) {             // target demolished: the game shall end the job, it does not count
                *(float*)(j + 0x14) = 100.0f;
                *(unsigned char**)(p->fake + 0x4F8) = p->office; *(unsigned char**)(p->fake + 0x4F0) = p->office;
                p->target = 0; p->seenWorker = 0; p->doneSeen = 0; p->delivered = 0; continue;
            }
            if (j) continue;
            // The game removes the job in the same tick in which the work reaches 100 %; for such small amounts the vans load
            // no material (Lua books it). Done = a van was there and has worked (progress > 0; last seen mostly ~60 %).
            p->state = (p->target && (p->doneSeen || (p->seenWorker && (p->prog > 0.0f || p->delivered >= 0.95f * p->need)))) ? 2 : 3;
            if (g_nSvcFree < SVC_MAXJOB) g_svcFree[g_nSvcFree++] = p->fake;   // use the block again (do not free it: the game may still point to it)
            H->log(TAG "  service job %d %s (work %.0f %%, van %s)", p->id, p->state == 2 ? "done" : "ended unfinished", (double)p->prog, p->seenWorker ? "came" : "never came");
        }
        // release vans without a job (after loading, for example)
        for (int s = 0; s < g_nSvcOff; ++s) {
            unsigned char* off = g_svcOff[s]; if (!rd(off, 0x1200)) continue;
            unsigned char* vb = *(unsigned char**)(off + 0xC70); unsigned char* ve = *(unsigned char**)(off + 0xC78);
            unsigned char* jb = *(unsigned char**)(off + 0xFF0); unsigned char* je = *(unsigned char**)(off + 0xFF8);
            if (!vb || ve <= vb || !rd(vb, (size_t)(ve - vb))) continue;
            for (unsigned char** pv = (unsigned char**)vb; pv < (unsigned char**)ve; ++pv) {
                unsigned char* v = *pv; if (!v || !rd(v + 0x50c, 4) || *(int*)(v + 0x50c) != 0x21) continue;
                int used = 0;
                if (jb && je > jb && rd(jb, (size_t)(je - jb))) for (unsigned char* jj = jb; jj < je; jj += 0x48) if (*(unsigned char**)(jj + 0x28) == v) used = 1;
                if (!used) *(int*)(v + 0x50c) = -1;
            }
        }
    }
}
// test: jobs and vans of an office as text
int svc_dump(unsigned char* off, char* out, int cap)
{
    int n = 0; out[0] = 0;
    if (!rd(off, 0x1200)) return 0;
    unsigned char* jb = *(unsigned char**)(off + 0xFF0); unsigned char* je = *(unsigned char**)(off + 0xFF8);
    n += snprintf(out + n, cap - n, "jobs %d flag11C1=%d area=%d world=%p/%p\n", (jb && je > jb) ? (int)((je - jb) / 0x48) : 0, *(unsigned char*)(off + 0x11C1), *(int*)(off + 0xFC8), (void*)g_world, g_svcWorld);
    if (jb && je > jb && rd(jb, (size_t)(je - jb)))
        for (unsigned char* j = jb; j < je && n < cap - 200; j += 0x48) {
            unsigned char* f = *(unsigned char**)(j + 0x20);
            n += snprintf(out + n, cap - n, " job kind=%d w=%d prog=%.2f x18=%.2f fake=%p mine=%d veh=%p del=%.2f\n", *(int*)(j + 4), *(int*)(j + 0xC), (double)*(float*)(j + 0x14), *(double*)(j + 0x18), (void*)f, SvcIsFake(f), *(void**)(j + 0x28), (double)Delivered(j));
        }
    unsigned char* vb = *(unsigned char**)(off + 0xC70); unsigned char* ve = *(unsigned char**)(off + 0xC78);
    if (vb && ve > vb && rd(vb, (size_t)(ve - vb)))
        for (unsigned char** pv = (unsigned char**)vb; pv < (unsigned char**)ve && n < cap - 100; ++pv) {
            unsigned char* v = *pv; if (!v || !rd(v + 0x50c, 4)) continue;
            n += snprintf(out + n, cap - n, " veh %p state=%d\n", (void*)v, *(int*)(v + 0x50c));
        }
    return n;
}
// name as in the window of the game
unsigned char* g_svcOffExt(int i) { return i >= 0 && i < g_nSvcOff ? g_svcOff[i] : 0; }

// Saving: the stand-in jobs must not reach the save file (their target is no real vehicle). While a
// Filterwerkstatt is written (SOVIET64 + 0x208840, building, FILE*) its stand-in jobs are moved to the
// end of the job list and the list is cut short; afterwards it is restored.
#define RVA_BLDSAVE 0x208840u
static const unsigned char kBldSaveSig[20] = { 0x40,0x55, 0x56, 0x57, 0x41,0x54, 0x41,0x55, 0x41,0x56, 0x41,0x57, 0x48,0x8D,0xAC,0x24,0xF0,0xF7,0xFF,0xFF };
typedef void (*t_BldSave)(unsigned char* b, void* file);
static t_BldSave g_origBldSave;
static int IsFake(unsigned char* v) { for (int i = 0; i < g_np; ++i) if (g_p[i].fake == v) return 1; return SvcIsFake(v); }
static void BldSaveDetour(unsigned char* b, void* file)
{
    unsigned char** v = b ? (unsigned char**)(b + 0xFF0) : 0;
    int cut = 0;
    if (v && (g_np || g_nsj) && rd(v, 24) && v[0] && v[1] > v[0] && (v[1] - v[0]) % 0x48 == 0 && rd(v[0], (size_t)(v[1] - v[0]))) {
        unsigned char tmp[0x48];
        unsigned char* end = v[1];
        for (unsigned char* j = v[0]; j < end; ) {
            if (IsFake(*(unsigned char**)(j + 0x20))) {
                end -= 0x48;
                if (j != end) { memcpy(tmp, j, 0x48); memcpy(j, end, 0x48); memcpy(end, tmp, 0x48); }
                ++cut;
            } else j += 0x48;
        }
        if (cut) v[1] = end;
    }
    g_origBldSave(b, file);
    if (cut) { v[1] += cut * 0x48; H->log(TAG "  save: %d service job(s) kept out of the save file", cut); }
}


// ------------------------------------------------------------- workshop window: hide the repair rows
// In the repair office window (SOVIET64 + 0x787780, r13 = building) two code caves skip, for a
// filter workshop only, the rows "Allow repair ..." (2 checkboxes, 0x78955A..0x7896BB) and
// "Max. workers per vehicle" + "Allowed vehicle types" (0x789D5E..0x78AE6A).
static const unsigned char kCave[160] = { 0x50,0x51,0x48,0x8B,0x05,0x97,0x00,0x00,0x00,0x48,0x8B,0x08,0x48,0x85,0xC9,0x74,0x0B,0x4C,0x3B,0x2C,0xC8,0x74,0x17,0x48,0xFF,0xC9,0xEB,0xF0,0x59,0x58,0x48,0x8B,0x1D,0x83,0x00,0x00,0x00,0x48,0x8B,0x1B,0xFF,0x25,0x92,0x00,0x00,0x00,0x59,0x58,0xBE,0x01,0x00,0x00,0x00,0x50,0x48,0x8B,0x05,0x73,0x00,0x00,0x00,0xF3,0x0F,0x10,0x30,0x48,0x8B,0x05,0x70,0x00,0x00,0x00,0xF3,0x44,0x0F,0x10,0x30,0x58,0xF3,0x0F,0x10,0x4D,0x8C,0xF3,0x0F,0x11,0x4D,0x84,0xFF,0x25,0x6A,0x00,0x00,0x00,0x51,0x48,0x8B,0x05,0x3A,0x00,0x00,0x00,0x48,0x8B,0x08,0x48,0x85,0xC9,0x74,0x0B,0x4C,0x3B,0x2C,0xC8,0x74,0x16,0x48,0xFF,0xC9,0xEB,0xF0,0x59,0x48,0x8B,0x05,0x27,0x00,0x00,0x00,0x48,0x8B,0x00,0xFF,0x25,0x46,0x00,0x00,0x00,0x59,0x48,0xC7,0x45,0xE8,0x00,0x00,0x00,0x00,0xC7,0x45,0xF0,0x00,0x00,0x00,0x00,0xFF,0x25,0x38,0x00,0x00,0x00 };


static void DrawJobs(unsigned char* office, unsigned char* mgr, float* py, unsigned char* panel, float* px);
static int s_resRow;
static int s_listFont = 1;
static int s_hiliteMs = 0;
static const unsigned char kJobsStub[42] = { 0x48,0x83,0xEC,0x30,0x4C,0x89,0xE9,0x4C,0x89,0xF2,0x4C,0x8D,0x45,0x80,0x4D,0x89,0xE1,0x48,0x8D,0x45,0x8C,0x48,0x89,0x44,0x24,0x20,0xFF,0x15,0x20,0x00,0x00,0x00,0x48,0x83,0xC4,0x30,0xFF,0x25,0x1E,0x00,0x00,0x00 };

static int  s_hideRows = 1;
static int  s_jobList = 1;
static void UpdateWinTable(void)
{
    u64 n = 0;
    for (int i = 0; i < g_n && n < 16; ++i) if (IsVehicleScrubber(g_s[i].b)) g_winTbl[++n] = (u64)g_s[i].b;
    { extern unsigned char* g_svcOffExt(int i); for (int i = 0; n < 16 && g_svcOffExt(i); ++i) g_winTbl[++n] = (u64)g_svcOffExt(i); }
    g_winTbl[0] = n;
}
static int PatchJmp(unsigned char* site, const unsigned char* expect, unsigned char* to)
{
    if (memcmp(site, expect, 7)) return 0;
    long long rel = (long long)(to - (site + 5));
    if (rel > 0x7fffffffLL || rel < -0x80000000LL) return 0;
    DWORD old; if (!VirtualProtect(site, 7, PAGE_EXECUTE_READWRITE, &old)) return 0;
    site[0] = 0xE9; *(int*)(site + 1) = (int)rel; site[5] = 0x90; site[6] = 0x90;
    VirtualProtect(site, 7, old, &old); FlushInstructionCache(GetCurrentProcess(), site, 7);
    return 1;
}
static void InstallRowHider(void)
{
    static const unsigned char sA[7] = { 0x48,0x8B,0x1D,0xD7,0x5D,0x25,0x00 };
    static const unsigned char sB[7] = { 0x48,0x8B,0x05,0xD3,0x55,0x25,0x00 };
    unsigned char* a = g_exe + 0x78955A; unsigned char* b = g_exe + 0x789D5E;
    if (!rd(a, 7) || !rd(b, 7) || memcmp(a, sA, 7) || memcmp(b, sB, 7)) { H->log(TAG "  workshop window rows: code differs - not hidden"); return; }
    unsigned char* cave = H->allocNear(g_exe + 0x789000, 512);
    if (!cave) { H->log(TAG "  workshop window rows: no memory"); return; }
    memcpy(cave, kCave, sizeof kCave);
    u64* d = (u64*)(cave + 160);
    d[0] = (u64)&g_winTbl[0]; d[1] = (u64)(g_exe + 0x9DF338); d[2] = (u64)(g_exe + 0x951FB8); d[3] = (u64)(g_exe + 0x951F54);
    d[4] = (u64)(g_exe + 0x789561); d[5] = (u64)(g_exe + 0x7896BB); d[6] = (u64)(g_exe + 0x789D65); d[7] = (u64)(g_exe + 0x78AE6A);
    memcpy(cave + 256, kJobsStub, sizeof kJobsStub);                    // list of open jobs, then on
    *(u64*)(cave + 256 + 0x40) = (u64)DrawJobs; *(u64*)(cave + 256 + 0x48) = (u64)(g_exe + 0x78AE6A);
    if (s_jobList) d[7] = (u64)(cave + 256);
    FlushInstructionCache(GetCurrentProcess(), cave, 512);
    if (PatchJmp(a, sA, cave) && PatchJmp(b, sB, cave + 94)) H->log(TAG "  workshop window: repair rows hidden for Filterwerkstatt");
    else H->log(TAG "  workshop window rows: patch failed");
}


// ------------------------------------------------------------- reach: which factories a workshop serves
// A filter workshop serves the factories its window highlights: the game's own road search from the
// workshop up to its "office work area" (office+0xFC8, metres), cached in window+0xCC30 for the
// building in window+0xCC28. The plugin keeps a copy per workshop. Until the window was opened once,
// straight-line distance up to the same number of metres is used. Without a window (no vans) `radius` is used.
#define MAX_REACH 512
typedef struct { unsigned char* office; int n; DWORD stamp; int road; unsigned char* b[MAX_REACH]; } Reach;
static Reach g_reach[16];
static int   g_nreach;
static Reach* ReachOf(unsigned char* office) { for (int i = 0; i < g_nreach; ++i) if (g_reach[i].office == office) return &g_reach[i]; return 0; }
static int InReach(unsigned char* office, float ox, float oz, unsigned char* fb, float fx, float fz)
{
    float dx = fx - ox, dz = fz - oz, d2 = dx * dx + dz * dz;
    if (!IsVehicleScrubber(office)) return d2 <= s_radius * s_radius;
    if (Manual(ox, oz, fx, fz)) return 1;              // assigned by hand: always served
    if (Excluded(ox, oz, fx, fz)) return 0;
    Reach* r = ReachOf(office);
    if (r) { for (int i = 0; i < r->n; ++i) if (r->b[i] == fb) return 1; return 0; }
    int m = rd(office + 0xFC8, 4) ? *(int*)(office + 0xFC8) : 0;
    float rr = m > 0 ? (float)m : s_radius;
    return d2 <= rr * rr;
}
static int Polluter(unsigned char* b)
{
    unsigned char* ty = (b && rd(b + B_TYPE, 8)) ? *(unsigned char**)(b + B_TYPE) : 0;
    return ty && rd(ty + T_POLLUTION, 4) && *(float*)(ty + T_POLLUTION) > 0.0f && !IsMine(b);
}
// window+0xCC30: the buildings highlighted on the map while the window is open. The game fills it
// with buildings that have vehicles; for a Filterwerkstatt it is replaced by the polluting factories
// within its "office work area" (straight line), recomputed once a second.
#define RVA_VEC8PUSH 0x054960u
typedef void (*t_Vec8Push)(void* vec, void* val);
static void RecomputeReach(Reach* r, unsigned char* office)
{
    float ox, oz; if (!Pos(office, &ox, &oz) || !g_world) return;
    int m = rd(office + 0xFC8, 4) ? *(int*)(office + 0xFC8) : 0;
    float rr = m > 0 ? (float)m : s_radius; rr *= rr;
    unsigned char** bb = *(unsigned char***)(g_world + W_BUILDINGS);
    unsigned char** be = *(unsigned char***)(g_world + W_BUILDINGS_END);
    r->n = 0; r->stamp = GetTickCount();
    if (!bb || be < bb || (size_t)(be - bb) > 2000000 || !rd(bb, (size_t)(be - bb) * 8)) return;
    for (unsigned char** p = bb; p < be && r->n < MAX_REACH; ++p) {
        unsigned char* b = *p; float x, z;
        if (!b || !rd(b, 0x1200) || *(unsigned char*)(b + B_DEMOLISHED) || !Polluter(b) || !Pos(b, &x, &z)) continue;
        float dx = x - ox, dz = z - oz;
        if (dx * dx + dz * dz <= rr) r->b[r->n++] = b;
    }
}
static void RefreshReach(unsigned char* off)
{
    Reach* rr = ReachOf(off);
    if (!rr && g_nreach < 16) { rr = &g_reach[g_nreach++]; rr->office = off; rr->n = 0; rr->stamp = 0; }
    if (rr && !rr->road && (!rr->stamp || GetTickCount() - rr->stamp > 10000u)) RecomputeReach(rr, off);   // straight line until the window computed the road reach
}
static void FilterHighlight(unsigned char* wnd)
{
    // The road search of the window (patched below to keep polluting factories for a Filterwerkstatt)
    // leaves them in window+0xCC30; that list becomes the workshop's reach.
    if (!rd(wnd + 0xCC28, 0x40)) return;
    unsigned char* panel = *(unsigned char**)(wnd + 0xCC28);
    unsigned char* office = (panel && rd(panel + 0x240, 8)) ? *(unsigned char**)(panel + 0x240) : 0;
    if (!office || !IsMine(office) || !IsVehicleScrubber(office)) return;
    unsigned char** v = (unsigned char**)(wnd + 0xCC30);
    if (!rd(v, 24) || v[1] < v[0] || (v[0] && ((v[1] - v[0]) % 8 || !rd(v[0], (size_t)(v[1] - v[0])))) || (!v[0] && v[1])) return;
    Reach* r = ReachOf(office);
    if (!r) { if (g_nreach >= 16) return; r = &g_reach[g_nreach++]; r->office = office; r->n = 0; }
    size_t n = (size_t)(v[1] - v[0]) / 8;
    static unsigned char* last[1024]; static size_t lastN; static unsigned char* lastOff;
    int ours = office == lastOff && n == lastN && n <= 1024 && (!n || !memcmp(v[0], last, n * 8));
    if (!ours) {                                     // a fresh result of the game's road search
        r->n = 0; r->road = 1; r->stamp = GetTickCount();
        for (unsigned char** p = (unsigned char**)v[0]; p < (unsigned char**)v[1] && r->n < MAX_REACH; ++p) if (Polluter(*p)) r->b[r->n++] = *p;
    }
    unsigned char* want[1024]; size_t w = 0;
    if (!BuildWant(office, r, want, &w)) return;
    if (ours && w == n && (!n || !memcmp(v[0], want, n * 8))) return;   // already showing that
    v[1] = v[0];
    for (size_t k = 0; k < w; ++k) ((t_Vec8Push)(g_exe + RVA_VEC8PUSH))(v, &want[k]);
    lastN = (size_t)(v[1] - v[0]) / 8; lastOff = office;
    if (lastN <= 1024) memcpy(last, v[0], lastN * 8); else lastN = (size_t)-1;
}

// ------------------------------------------------------------- filter list in the building window
// SOVIET64 + 0x73CDB0 draws one storage section of the selected building's window:
//   (?, window, storage, float* x, float* y, ...); window+0x240 = the building.
// After the last storage of a workshop the list of its filters is printed below it with the
// game's own font call, and y is moved on so whatever follows stays below.
#define RVA_STORDRAW   0x73CDB0u
#define RVA_FONTMGR    0x9E0FC0u
#define RVA_FONT       0x9DF338u
#define RVA_UISCALE    0x9DC08Cu
static const unsigned char kStorDrawSig[15] = { 0x48,0x8B,0xC4, 0x55, 0x53, 0x56, 0x57, 0x41,0x54, 0x41,0x55, 0x41,0x56, 0x41,0x57 };
typedef u64 (*t_StorDraw)(u64,u64,u64,u64,u64,u64,u64,u64,u64,u64,u64,u64,u64,u64,u64,u64);
typedef void (*t_Print)(void* mgr, void* font, float x, float y, unsigned color, const wchar_t* fmt, ...);
static t_StorDraw g_origStor;
static t_Print    g_print;
static int        s_list = 1;

static float UiScale(void) { float sc = *(float*)(g_exe + RVA_UISCALE); return (sc > 0.1f && sc < 10.0f) ? sc : 1.0f; }
static unsigned g_textFont = RVA_FONT;            // 0x9DF338 big, 0x9DF330, 0x9DF328 small
static void Text(float x, float y, unsigned color, const wchar_t* text)
{
    void* font = *(void**)(g_exe + g_textFont);
    if (font) g_print(g_exe + RVA_FONTMGR, font, x, y, color, L"%ls", text);
}
// The building's name as the game shows it: type+0x200 is its text number ($NAME / $NAME_STR).
static void DisplayName(unsigned char* b, wchar_t* out, int n)
{
    out[0] = 0;
    unsigned char* ty = rd(b + B_TYPE, 8) ? *(unsigned char**)(b + B_TYPE) : 0;
    if (!ty || !rd(ty, 0x210)) return;
    extern wchar_t* TitleOf(int id); wchar_t* w = TitleOf(*(int*)(ty + 0x200)); if (!w && g_getString) w = g_getString(g_exe + 0x9E15A0, *(int*)(ty + 0x200));
    int i = 0;
    if (w && rd(w, 2)) for (; w[i] && i < n - 1 && i < 24; ++i) out[i] = w[i];
    if (!i) {                                                      // fall back to the type name
        const char* nm = (const char*)ty; const char* sl = nm;
        for (const char* p = nm; *p && p < nm + 63; ++p) if (*p == '/') sl = p + 1;
        for (; sl[i] && i < n - 1 && i < 24; ++i) out[i] = (wchar_t)(sl[i] == '_' ? ' ' : (unsigned char)sl[i]);
    }
    out[i] = 0;
}
#define C_HEAD 0xff990000
#define C_TEXT 0xff000000
#define C_WARN 0xffaa0000
#define C_GOOD 0xff009900


// ------------------------------------------------------------- factories assigned by hand (beyond the reach)
typedef struct { float ox, oz, fx, fz; } Man;
#define MAX_MAN 512
static Man  g_man[MAX_MAN];
static unsigned char* g_manB[MAX_MAN];      // resolved building, runtime only
static DWORD g_manMiss[MAX_MAN];            // last failed search, so a demolished factory is not searched every frame
static int  g_nman, g_manLoaded;
static char g_manPath[MAX_PATH];
static void ManLoad(void)
{
    g_manLoaded = 1;
    HANDLE f = CreateFileA(g_manPath, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    if (f == INVALID_HANDLE_VALUE) return;
    DWORD got = 0; ReadFile(f, g_man, sizeof g_man, &got, NULL); CloseHandle(f);
    g_nman = (int)(got / sizeof(Man));
}
static void ManSave(void)
{
    HANDLE f = CreateFileA(g_manPath, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
    if (f == INVALID_HANDLE_VALUE) return;
    DWORD w; WriteFile(f, g_man, (DWORD)(g_nman * sizeof(Man)), &w, NULL); CloseHandle(f);
}
static int ManFind(float ox, float oz, float fx, float fz)
{
    if (!g_manLoaded) ManLoad();
    for (int i = 0; i < g_nman; ++i) {
        float a = g_man[i].ox - ox, b = g_man[i].oz - oz, c = g_man[i].fx - fx, d = g_man[i].fz - fz;
        if (a * a + b * b < 1.0f && c * c + d * d < 1.0f) return i;
    }
    return -1;
}
static void ManAdd(float ox, float oz, float fx, float fz, unsigned char* b)
{
    if (ManFind(ox, oz, fx, fz) >= 0 || g_nman >= MAX_MAN) return;
    g_man[g_nman].ox = ox; g_man[g_nman].oz = oz; g_man[g_nman].fx = fx; g_man[g_nman].fz = fz; g_manB[g_nman] = b; g_manMiss[g_nman] = 0; ++g_nman; ManSave();
}
static void ManDel(int i) { if (i < 0 || i >= g_nman) return; g_man[i] = g_man[g_nman - 1]; g_manB[i] = g_manB[g_nman - 1]; g_manMiss[i] = 0; --g_nman; ManSave(); }
static int Polluter(unsigned char* b);
static unsigned char* ManBuilding(int i)        // the building at the stored position
{
    float x, z;
    unsigned char* b = g_manB[i];
    if (!b && g_manMiss[i] && GetTickCount() - g_manMiss[i] < 5000u) return 0;
    if (b && rd(b, 0x1200) && !*(unsigned char*)(b + B_DEMOLISHED) && Pos(b, &x, &z)) {
        float dx = x - g_man[i].fx, dz = z - g_man[i].fz; if (dx * dx + dz * dz < 1.0f) return b;
    }
    g_manB[i] = 0;
    if (!g_world || !rd(g_world + W_BUILDINGS, 16)) return 0;
    unsigned char** bb = *(unsigned char***)(g_world + W_BUILDINGS);
    unsigned char** be = *(unsigned char***)(g_world + W_BUILDINGS_END);
    if (!bb || be < bb || (size_t)(be - bb) > 2000000 || !rd(bb, (size_t)(be - bb) * 8)) return 0;
    for (unsigned char** p = bb; p < be; ++p) {
        b = *p;
        if (!b || !rd(b, 0x1200) || *(unsigned char*)(b + B_DEMOLISHED) || !Pos(b, &x, &z)) continue;
        float dx = x - g_man[i].fx, dz = z - g_man[i].fz;
        if (dx * dx + dz * dz < 1.0f && Polluter(b)) { g_manB[i] = b; g_manMiss[i] = 0; return b; }
    }
    g_manMiss[i] = GetTickCount() | 1;
    return 0;
}
static int Manual(float ox, float oz, float fx, float fz) { return ManFind(ox, oz, fx, fz) >= 0; }


// what a workshop serves: its ticked reach + the factories assigned by hand
static int BuildWant(unsigned char* office, void* rv, unsigned char** want, size_t* pw)
{
    Reach* r = (Reach*)rv; size_t w = 0;
    float ox, oz, fx, fz; if (!Pos(office, &ox, &oz)) return 0;
    for (int i = 0; i < r->n && w < 1024; ++i) if (Pos(r->b[i], &fx, &fz) && !Excluded(ox, oz, fx, fz)) want[w++] = r->b[i];
    if (!g_manLoaded) ManLoad();
    for (int i = 0; i < g_nman && w < 1024; ++i) {
        float a2 = g_man[i].ox - ox, b2 = g_man[i].oz - oz; if (a2 * a2 + b2 * b2 >= 1.0f) continue;
        unsigned char* fb = ManBuilding(i); if (!fb) continue;
        int dup = 0; for (size_t k = 0; k < w; ++k) if (want[k] == fb) dup = 1;
        if (!dup) want[w++] = fb;
    }
    *pw = w; return 1;
}

// ------------------------------------------------------------- per-workshop exclusions (checkbox per factory)
typedef struct { float ox, oz, fx, fz; } Excl;
#define MAX_EXCL 1024
static Excl g_ex[MAX_EXCL];
static int  g_nex, g_exLoaded;
static char g_exPath[MAX_PATH];
static void ExLoad(void)
{
    g_exLoaded = 1;
    HANDLE f = CreateFileA(g_exPath, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    if (f == INVALID_HANDLE_VALUE) return;
    DWORD got = 0; ReadFile(f, g_ex, sizeof g_ex, &got, NULL); CloseHandle(f);
    g_nex = (int)(got / sizeof(Excl));
}
static void ExSave(void)
{
    HANDLE f = CreateFileA(g_exPath, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
    if (f == INVALID_HANDLE_VALUE) return;
    DWORD w; WriteFile(f, g_ex, (DWORD)(g_nex * sizeof(Excl)), &w, NULL); CloseHandle(f);
}
static int ExFind(float ox, float oz, float fx, float fz)
{
    if (!g_exLoaded) ExLoad();
    for (int i = 0; i < g_nex; ++i) {
        float a = g_ex[i].ox - ox, b = g_ex[i].oz - oz, c = g_ex[i].fx - fx, d = g_ex[i].fz - fz;
        if (a * a + b * b < 1.0f && c * c + d * d < 1.0f) return i;
    }
    return -1;
}
static int Excluded(float ox, float oz, float fx, float fz) { return ExFind(ox, oz, fx, fz) >= 0; }
static void SetExcluded(float ox, float oz, float fx, float fz, int on)
{
    int i = ExFind(ox, oz, fx, fz);
    if (on && i < 0 && g_nex < MAX_EXCL) { g_ex[g_nex].ox = ox; g_ex[g_nex].oz = oz; g_ex[g_nex].fx = fx; g_ex[g_nex].fz = fz; ++g_nex; ExSave(); }
    if (!on && i >= 0) { g_ex[i] = g_ex[--g_nex]; ExSave(); }
}
#define RVA_CHECKBOX 0x3B4740u
typedef void (*t_Check)(void* mgr, float x, float y, int* val, const wchar_t* label, unsigned color, void* font, float a8, float a9, u64 a10, u64 a11, u64 a12);
static t_Check g_check;
static float s_chkDy = 32.0f;


// ------------------------------------------------------------- game-style icon buttons and the map pick mode
#define RVA_PANEL2D      0xA08070u   // shared C3D_PANEL2D used for window icon buttons
#define RVA_PNL_W        0xA082F8u
#define RVA_PNL_H        0xA082FCu
#define RVA_PNL_POS      0xA08300u
#define RVA_PNL_Z        0xA08308u
#define RVA_PNL_COL      0xA0831Cu
#define RVA_TEXDEV       0xA34DC8u
#define RVA_INPUT        0xA9EC50u
#define RVA_CLICKED      0xA9EF51u
#define IAT_GETMOUSE     0x8B1908u
#define IAT_PNLCOLL      0x8B18F0u
#define IAT_PNLDRAW      0x8B1900u
#define IAT_CRAY         0x8B2010u
#define IAT_C2DBOX       0x8B2030u
#define RVA_MODEDESC     0x3D8D0u
#define RVA_MODEENTER    0x2CDBE0u
#define RVA_SOUND        0x422E60u
#define RVA_HILITE       0x42FC30u
#define RVA_WSTRCPY      0x186E0u
#define RVA_PICKHANDLER  0x1F6310u   // "building_copy_waste" map handler, reused for our pick mode
#define RVA_BLDCOLL      0x9DDC88u
#define RVA_RAYDIR       0xA33DD0u
typedef void* (*t_GetMouse)(void* input, void* ret);
typedef unsigned char (*t_PnlColl)(void* pnl, void* vec, float a, float b);
typedef void (*t_PnlDraw)(void* pnl, float a, float b, float c, float d, float e, int f);
typedef void* (*t_ModeDesc)(void* mgr, const char* name);
typedef void (*t_MgrFn)(void* mgr);
typedef void (*t_Sound)(void* mgr, const char* name, int a);
typedef void (*t_Hilite)(void* mgr, void* b, u64 a, u64 fail, u64 c);
typedef void (*t_TexBind)(void* tex, int stage, void* dev);
typedef unsigned char (*t_CRay)(void* t, void* dir, void* org, int* a, int* b, void* hit, void* n, u64 c, u64 d, u64 e, u64 f, u64 g);
typedef unsigned char (*t_C2D)(void* t, void* p, int* a, int* b, int c, int d, u64 e, float f);
static void (*g_origPick)(unsigned char* mgr);
static unsigned char* volatile g_curPanel;
static unsigned char* volatile g_pickHover;
static volatile DWORD g_pickHoverT;
#define MGR_MODE   0xD4C8
#define MGR_OFFICE 0xD338
#define MGR_PANEL  0xD340

static void* Iat(unsigned rva) { return *(void**)(g_exe + rva); }
static void* ModeDesc(void* mgr, const char* n) { return ((t_ModeDesc)(g_exe + RVA_MODEDESC))(mgr, n); }
// draws the game's icon button (the texture of a tool descriptor), returns 1 when clicked
static int TexButton(void* mgr, void* panel, void* tex, float x, float y, float size, int active, const wchar_t* tip)
{
    if (!tex || !rd(tex, 8)) return 0;
    t_TexBind bind = (t_TexBind)(*(void***)tex)[0x70 / 8];
    bind(tex, 0, *(void**)(g_exe + RVA_TEXDEV));
    *(float*)(g_exe + RVA_PNL_POS) = x; *(float*)(g_exe + RVA_PNL_POS + 4) = y;
    *(int*)(g_exe + RVA_PNL_Z) = 0;
    *(float*)(g_exe + RVA_PNL_W) = size; *(float*)(g_exe + RVA_PNL_H) = size;
    float* col = (float*)(g_exe + RVA_PNL_COL);
    col[0] = col[1] = col[2] = 1.0f; col[3] = active ? 1.0f : 0.5f;
    int clicked = 0;
    float mv[4] = {0};
    void* m = ((t_GetMouse)Iat(IAT_GETMOUSE))(g_exe + RVA_INPUT, mv);
    if (panel && rd((unsigned char*)panel + 0x20, 1) && *((unsigned char*)panel + 0x20) &&
        ((t_PnlColl)Iat(IAT_PNLCOLL))(g_exe + RVA_PANEL2D, m ? m : mv, 0.0f, 0.0f)) {
        col[3] = 1.0f;
        if (tip) ((void (*)(void*, const wchar_t*))(g_exe + RVA_WSTRCPY))((unsigned char*)mgr + 0xD640, tip);
        if (*(unsigned char*)(g_exe + RVA_CLICKED)) { clicked = 1; ((t_Sound)(g_exe + RVA_SOUND))(mgr, "gui_click", 1); }
    }
    ((t_PnlDraw)Iat(IAT_PNLDRAW))(g_exe + RVA_PANEL2D, 0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 1);
    col[3] = 1.0f;
    return clicked;
}
static int IconButton(void* mgr, void* panel, const char* iconMode, float x, float y, float size, int active, const wchar_t* tip)
{
    void* desc = ModeDesc(mgr, iconMode);
    if (!desc || !rd((unsigned char*)desc + 0x58, 8)) return 0;
    return TexButton(mgr, panel, *(void**)((unsigned char*)desc + 0x58), x, y, size, active, tip);
}
static int PickActive(unsigned char* mgr, unsigned char* office)
{
    void* d = ModeDesc(mgr, "building_copy_waste");
    return d && *(void**)(mgr + MGR_MODE) == d && *(unsigned char**)(mgr + MGR_OFFICE) == office;
}
static void PickToggle(unsigned char* mgr, unsigned char* office, unsigned char* panel)
{
    void* d = ModeDesc(mgr, "building_copy_waste");
    if (!d) return;
    if (PickActive(mgr, office)) { *(void**)(mgr + MGR_MODE) = 0; return; }
    *(void**)(mgr + MGR_MODE) = d;
    *(unsigned char**)(mgr + MGR_OFFICE) = office;
    *(unsigned char**)(mgr + MGR_PANEL) = panel;
    ((t_MgrFn)(g_exe + RVA_MODEENTER))(mgr);
}
// the building under the mouse, as the game's own pick handlers find it
static unsigned char* BuildingUnderMouse(unsigned char* mgr)
{
    void* bc = *(void**)(*(unsigned char**)(g_exe + RVA_BLDCOLL) + 0x1098);
    if (!bc) return 0;
    float dir[3], org[3], hit[4] = {0}, p2[3];
    int a = -1, b = -1;
    dir[0] = *(float*)(g_exe + RVA_RAYDIR); dir[1] = *(float*)(g_exe + RVA_RAYDIR + 4); dir[2] = *(float*)(g_exe + RVA_RAYDIR + 8);
    org[0] = *(float*)(mgr + 0xF90); org[1] = *(float*)(mgr + 0xF94); org[2] = *(float*)(mgr + 0xF98);
    if (!((t_CRay)Iat(IAT_CRAY))(bc, dir, org, &a, &b, hit, 0, 0, 1, 0, 0, 1)) {
        p2[0] = *(float*)(mgr + 0xF9C); p2[1] = *(float*)(mgr + 0xFA0); p2[2] = *(float*)(mgr + 0xFA4);
        ((t_C2D)Iat(IAT_C2DBOX))(bc, p2, &a, &b, -1, -1, 1, 0.0f);
    }
    if (b < 0) return 0;
    unsigned char** bb = *(unsigned char***)(mgr + W_BUILDINGS);
    unsigned char** be = *(unsigned char***)(mgr + W_BUILDINGS_END);
    for (unsigned char** p = bb; p && p < be; ++p) {
        unsigned char* x = *p;
        if (!x || *(void**)(x + 0x5D0)) continue;
        unsigned char* t = *(unsigned char**)(x + 0x318);
        if (t && *(int*)(x + 0x5F4) == b && *(int*)(t + 0x418) == a) return x;
    }
    return 0;
}
static void PickDetour(unsigned char* mgr)
{
    unsigned char* office = mgr ? *(unsigned char**)(mgr + MGR_OFFICE) : 0;
    int mine = 0; for (int i = 0; office && i < g_n; ++i) if (g_s[i].b == office) mine = 1;
    if (!mine) { g_origPick(mgr); return; }
    if (*(unsigned char*)(mgr + 0xFEC) || *(unsigned char*)(mgr + 0xFEE) || *(unsigned char*)(mgr + 0xFF3)) return;
    // window closed or not in front: leave the mode, like the game does
    unsigned char** wb = *(unsigned char***)(mgr + 0xCB60); unsigned char** we = *(unsigned char***)(mgr + 0xCB68);
    if (!wb || we <= wb || *(unsigned char**)(mgr + MGR_PANEL) != *wb) { *(void**)(mgr + MGR_MODE) = 0; return; }
    unsigned char* b = BuildingUnderMouse(mgr);
    g_pickHover = b; g_pickHoverT = GetTickCount();
    if (!b || b == office || *(unsigned char*)(b + B_DEMOLISHED)) return;
    int ok = Polluter(b);
    float ox, oz, fx, fz;
    int have = ok && Pos(office, &ox, &oz) && Pos(b, &fx, &fz) && Manual(ox, oz, fx, fz);
    const wchar_t* tip = !ok ? TR(L"No exhaust - needs no filter") : have ? TR(L"Already assigned") : TR(L"Assign factory to the filter workshop");
    ((void (*)(void*, const wchar_t*))(g_exe + RVA_WSTRCPY))(mgr + 0xD640, tip);
    if (!*(unsigned char*)(g_exe + RVA_CLICKED)) return;
    ((t_Sound)(g_exe + RVA_SOUND))(mgr, ok && !have ? "gui_building_assign_ok" : "gui_building_assign_fail", 1);
    if (!ok || have || !Pos(office, &ox, &oz) || !Pos(b, &fx, &fz)) return;
    if (Excluded(ox, oz, fx, fz)) SetExcluded(ox, oz, fx, fz, 0);
    ManAdd(ox, oz, fx, fz, b);
    H->log(TAG "  factory at %.0f/%.0f assigned by click", (double)fx, (double)fz);
}
static const unsigned char kPickSig[] = { 0x4C,0x8B,0xDC, 0x55, 0x53, 0x49,0x8D,0x6B,0xA1, 0x48,0x81,0xEC,0xB8,0x00,0x00,0x00 };


// ------------------------------------------------------------- open jobs below "office work area"
#define RVA_RESROW 0x803460u   // draws a row of resource icons from a {res*, float, float} vector
typedef void (*t_ResRow)(void* mgr, float x, float y, int mode, void* vec, void* p6, u64 a7, u64 a8, u64 a9, u64 a10, u64 a11, u64 a12,
                         void* p13, u64 a14, int a15, u64 a16, int a17, u64 a18);
static int s_resRow = 1;
#define IAT_9PATCH 0x8B18F8u
typedef void (*t_9Patch)(void* pnl, void* rect, float a, float b, float c, float d, float e, float f);
#define C_RED 0xffb01010
static float JobProgress(unsigned char* office, void* fake, int* veh)
{
    *veh = 0;
    unsigned char** v = (unsigned char**)(office + 0xFF0);
    if (!rd(v, 16) || !v[0] || v[1] <= v[0] || (v[1] - v[0]) % 0x48 || !rd(v[0], (size_t)(v[1] - v[0]))) return 0;
    for (unsigned char* j = v[0]; j < v[1]; j += 0x48) {
        if (*(void**)(j + 0x20) != fake) continue;
        *veh = *(void**)(j + 0x28) != 0;
        float got = 0, need = 0; unsigned char** rv = (unsigned char**)(j + 0x30);
        if (rv[0] && rv[1] > rv[0] && rd(rv[0], (size_t)(rv[1] - rv[0])))
            for (unsigned char* e = rv[0]; e < rv[1]; e += 16) { got += *(float*)(e + 8); need += *(float*)(e + 12); }
        return need > 0 ? got / need : 0;
    }
    return 0;
}
static void DrawJobs(unsigned char* office, unsigned char* mgr, float* py, unsigned char* panel, float* px)
{
    if (!g_print || !office || !mgr || !py || !px || !IsMine(office)) return;
    static const unsigned kFonts[4] = { 0x9DF338u, 0x9DF330u, 0x9DF328u, 0x9DF320u };
    g_textFont = kFonts[s_listFont < 0 ? 0 : s_listFont > 3 ? 3 : s_listFont];
    if (!rd(g_exe + g_textFont, 8) || !*(void**)(g_exe + g_textFont)) g_textFont = RVA_FONT;
    float sc = UiScale(), x = *px, y = *py;
    float cS = x + 255 * sc, cF = x + 405 * sc, cX = x + 550 * sc;
    wchar_t nm[40], buf[96];
    float ox, oz; if (!Pos(office, &ox, &oz)) { g_textFont = RVA_FONT; return; }
    Reach* rc = ReachOf(office);
    unsigned char* want[1024]; size_t w = 0;
    if (rc) BuildWant(office, rc, want, &w);
    else { if (!g_manLoaded) ManLoad();
           for (int i = 0; i < g_nman && w < 1024; ++i) { float a2 = g_man[i].ox - ox, b2 = g_man[i].oz - oz;
               if (a2 * a2 + b2 * b2 < 1.0f) { unsigned char* fb = ManBuilding(i); if (fb) want[w++] = fb; } } }
    // map: highlight what this workshop serves (and the factory under the mouse while assigning)
    int picking = PickActive(mgr, office);
    {   // only when something changed, or every hilite_ms as a refresh (0 = every frame)
        unsigned char* hov = (picking && g_pickHover && GetTickCount() - g_pickHoverT < 500 && rd(g_pickHover, 0x1200) && !*(unsigned char*)(g_pickHover + B_DEMOLISHED)) ? g_pickHover : 0;
        unsigned long long sig = (unsigned long long)(size_t)office * 31u + (unsigned long long)(size_t)hov + w;
        for (size_t k = 0; k < w; ++k) sig = sig * 1099511628211ull + (unsigned long long)(size_t)want[k];
        static unsigned long long lastSig; static DWORD lastT;
        if (sig != lastSig || !s_hiliteMs || GetTickCount() - lastT >= (DWORD)s_hiliteMs) {
            lastSig = sig; lastT = GetTickCount();
            for (size_t k = 0; k < w; ++k) ((t_Hilite)(g_exe + RVA_HILITE))(mgr, want[k], 0, 0, k == 0);
            if (hov) ((t_Hilite)(g_exe + RVA_HILITE))(mgr, hov, 0, Polluter(hov) ? 0 : 1, w == 0);
        }
    }
    y += 14.0f * sc;
    // assign button, like "Neue Baustelle zuweisen"
    if (g_origPick) {
        if (IconButton(mgr, panel, "building_addconstruction", x + 24 * sc, y + 24 * sc, 56.0f * sc, picking, TR(L"Assign a factory on the map")))
            PickToggle(mgr, office, panel);
        picking = PickActive(mgr, office);
        Text(x + 64 * sc, y + 14 * sc, picking ? C_GOOD : C_TEXT, picking ? TR(L"Click a factory on the map ...") : TR(L"Assign factory"));
        y += 64.0f * sc;
    }
    { unsigned keep = g_textFont; g_textFont = RVA_FONT;                 // headings one size bigger
      Text(x + 120 * sc, y, C_RED, TR(L"Factories assigned to this workshop")); y += 30.0f * sc;
      Text(x, y, C_RED, TR(L"Assigned factories")); Text(cS, y, C_RED, TR(L"Status")); Text(cF, y, C_RED, TR(L"Filter"));
      g_textFont = keep; }
    y += 34.0f * sc;
    void* rowTex = *(void**)(mgr + 0xB058); void* xTex = *(void**)(mgr + 0xB370);
    float mv[4] = {0}; float* m = (float*)((t_GetMouse)Iat(IAT_GETMOUSE))(g_exe + RVA_INPUT, mv); if (!m) m = mv;
    for (size_t k = 0; k < w && k < 30; ++k) {
        unsigned char* fb = want[k]; float fx, fz;
        if (!Pos(fb, &fx, &fz)) continue;
        int hand = Manual(ox, oz, fx, fz);
        // row background (9-patch of the construction office list)
        float yc = y + 12 * sc;
        int L = (int)(x - 20 * sc), R = (int)(x + 550 * sc), T = (int)(yc - 4 * sc), B = (int)(yc + 4 * sc);
        int hover = m[0] > L && m[0] < R && m[1] > yc - 16 * sc && m[1] < yc + 16 * sc;
        if (rowTex && rd(rowTex, 8)) {
            ((t_TexBind)(*(void***)rowTex)[0x70 / 8])(rowTex, 0, *(void**)(g_exe + RVA_TEXDEV));
            float* col = (float*)(g_exe + RVA_PNL_COL); col[0] = col[1] = col[2] = 1.0f; col[3] = hover ? 1.0f : 0.5f;
            int rect[4] = { L, T, R, B };
            ((t_9Patch)Iat(IAT_9PATCH))(g_exe + RVA_PANEL2D, rect, 60.0f * sc, 60.0f * sc, 0.25f, 0.75f, 0.25f, 0.75f);
            col[3] = 1.0f;
        }
        DisplayName(fb, nm, 40); nm[22] = 0;
        if (hand) { lstrcpynW(buf, nm, 22); lstrcatW(buf, L" *"); Text(x, y, C_TEXT, buf); } else Text(x, y, C_TEXT, nm);
        Filter* f = 0; for (int i = 0; i < g_nf; ++i) if (g_f[i].b == fb) f = &g_f[i];
        Pending* p = 0; for (int i = 0; f && i < g_np; ++i) if (g_p[i].f == f) p = &g_p[i];
        if (p) {
            int veh; float pr = JobProgress(office, p->fake, &veh);
            if (pr > 0.001f) { wsprintfW(buf, TR(L"working %d %%"), (int)(pr * 100 + 0.5f)); Text(cS, y, C_GOOD, buf); }
            else Text(cS, y, veh ? C_GOOD : C_WARN, veh ? TR(L"on the way") : TR(L"maintenance"));
        } else if (f && f->wear >= s_swapAt) Text(cS, y, C_WARN, TR(L"due"));
        else Text(cS, y, C_TEXT, TR(L"fine"));
        if (f) {
            int wr = (int)(f->wear * 100), e = (int)(FilterWorks(f->wear) * 100);
            wsprintfW(buf, f->coal ? TR(L"coal %d %%") : TR(L"chem. %d %%"), wr);
            Text(cF, y, wr >= (int)(s_swapAt * 100) ? C_WARN : (e < 100 ? C_WARN : C_TEXT), buf);
        } else Text(cF, y, C_TEXT, L"0 %");
        if (TexButton(mgr, panel, xTex, cX, yc, 28.0f * sc, 0, hand ? TR(L"Remove assignment") : TR(L"Stop serving"))) {
            int mi = ManFind(ox, oz, fx, fz);
            if (mi >= 0) ManDel(mi);
            if (!hand || mi < 0) SetExcluded(ox, oz, fx, fz, 1);
            else if (rc) { for (int i = 0; i < rc->n; ++i) if (rc->b[i] == fb) SetExcluded(ox, oz, fx, fz, 1); }
        }
        y += 34.0f * sc;
    }
    if (!w) { Text(x + 10 * sc, y, C_TEXT, rc ? TR(L"no factory assigned") : TR(L"(computing reach ...)")); y += 26.0f * sc; }
    y += 6.0f * sc;
    {   // swap threshold, adjustable like "office work area"
        Text(x, y, C_TEXT, TR(L"Swap cartridge at"));
        float bx = x + 230 * sc, yc = y + 12 * sc;
        int pc = (int)(s_swapAt * 100 + 0.5f), was = pc;
        if (TexButton(mgr, panel, *(void**)(mgr + 0xB508), bx, yc, 25.0f * sc, 0, TR(L"Swap earlier"))) pc -= 5;
        wsprintfW(buf, L"%d %%", pc); Text(bx + 30 * sc, y, C_TEXT, buf);
        if (TexButton(mgr, panel, *(void**)(mgr + 0xB500), bx + 105 * sc, yc, 25.0f * sc, 0, TR(L"Swap later"))) pc += 5;
        if (pc < 30) pc = 30; if (pc > 100) pc = 100;
        if (pc != was) {
            s_swapAt = pc / 100.0f;
            char v[16]; wsprintfA(v, "%d.%02d", pc / 100, pc % 100);
            if (g_iniPath[0]) WritePrivateProfileStringA("scrubber", "swap_at", v, g_iniPath);
            H->log(TAG "  swap threshold set to %d %%", pc);
        }
        Text(bx + 160 * sc, y, C_TEXT, TR(L"* = assigned by hand"));
        y += 32.0f * sc;
    }
    if (g_swapNoMat || g_swapFull) { wsprintfW(buf, TR(L"Missed swaps: %u no material, %u waste full"), g_swapNoMat, g_swapFull); Text(x, y, C_WARN, buf); y += 26.0f * sc; }
    *py = y + 30.0f * sc;
    g_textFont = RVA_FONT;
}
static void DrawFilterList(unsigned char* sb, float x, float* y, void* mgr)
{
    Scrub* me = 0;
    for (int i = 0; i < g_n; ++i) if (g_s[i].b == sb) me = &g_s[i];
    if (!me) return;
    float sc = UiScale(), lh = 20.0f * sc;
    float c1 = x + 240 * sc, c2 = x + 345 * sc, c3 = x + 430 * sc;
    wchar_t buf[96], nm[32];
    if (IsVehicleScrubber(sb)) return;
    *y += 10.0f * sc;
    Text(x, *y, C_HEAD, TR(L"Filter cartridges:"));
    Text(c1, *y, C_TEXT, TR(L"Wear")); Text(c2, *y, C_TEXT, TR(L"Effect")); Text(c3, *y, C_TEXT, TR(L"Swaps"));
    *y += lh;
    if (IsVehicleScrubber(sb)) return;                   // the workshop has its own list below "office work area"
    int shown = 0; float r2 = s_radius * s_radius;
    for (int i = 0; i < g_nf && shown < 24; ++i) {
        Filter* f = &g_f[i];
        (void)r2;
        if (!f->b) continue;
        if (!InReach(sb, me->x, me->z, f->b, f->x, f->z)) continue;
        DisplayName(f->b, nm, 32);
        int w = (int)(f->wear * 100), e = (int)(FilterWorks(f->wear) * 100);
        unsigned cw = w >= (int)(s_swapAt * 100) ? C_WARN : C_TEXT;
        Text(x + 10 * sc, *y, C_TEXT, nm);
        wsprintfW(buf, L"%d %%", w);  Text(c1, *y, cw, buf);
        wsprintfW(buf, L"%d %%", e);  Text(c2, *y, e < 100 ? C_WARN : C_GOOD, buf);
        wsprintfW(buf, L"%u\x00d7", f->swaps); Text(c3, *y, C_TEXT, buf);
        *y += lh; ++shown;
    }
    if (!shown) { Text(x + 10 * sc, *y, C_WARN, TR(L"no factory with exhaust in reach")); *y += lh; }
    wsprintfW(buf, TR(L"Swap at %d %%   missed: %u material, %u waste full"), (int)(s_swapAt * 100), g_swapNoMat, g_swapFull);
    Text(x + 10 * sc, *y, (g_swapNoMat || g_swapFull) ? C_WARN : C_TEXT, buf);
    *y += lh + 16.0f * sc;                                       // room before the next section
}
static u64 StorDrawDetour(u64 a1,u64 win,u64 stor,u64 px,u64 py,u64 a6,u64 a7,u64 a8,u64 a9,u64 a10,u64 a11,u64 a12,u64 a13,u64 a14,u64 a15,u64 a16)
{
    if (a1) FilterHighlight((unsigned char*)a1);
    u64 r = g_origStor(a1,win,stor,px,py,a6,a7,a8,a9,a10,a11,a12,a13,a14,a15,a16);
    if (!s_list || !win || !px || !py || !g_print) return r;
    if (!rd((void*)(win + 0x240), 8)) return r;
    unsigned char* b = *(unsigned char**)(win + 0x240);
    g_winBuilding = b;
    g_curPanel = (unsigned char*)win;
    if (!b || !rd(b + B_STOR, 16)) return r;
    int mine = 0; for (int i = 0; i < g_n; ++i) if (g_s[i].b == b) mine = 1;
    if (!mine) return r;
    unsigned char* sb = *(unsigned char**)(b + B_STOR);
    unsigned char* se = *(unsigned char**)(b + B_STOR_END);
    unsigned char* tr = TrashStore(b);                                   // after the trash container if there is one,
    if (!sb || se <= sb || (tr ? (u64)tr != stor : (u64)(se - S_STRIDE) != stor)) return r;   // else after the last storage
    if (!rd((void*)px, 4) || !rd((void*)py, 4)) return r;
    DrawFilterList(b, *(float*)px, (float*)py, (void*)a1);
    return r;
}




// Road search in the workshop window (SOVIET64 + 0x787B3B, rbx = candidate building, rsi = its type,
// [rbp+0x10] = the workshop): for a Filterwerkstatt only polluting factories are taken into the list.
static const unsigned char kCaveC[96] = { 0x50,0x51,0x52,0x48,0x8B,0x05,0x56,0x00,0x00,0x00,0x48,0x8B,0x08,0x48,0x8B,0x55,0x10,0x48,0x85,0xC9,0x74,0x0B,0x48,0x3B,0x14,0xC8,0x74,0x15,0x48,0xFF,0xC9,0xEB,0xF0,0x5A,0x59,0x58,0x44,0x8B,0xBE,0x68,0x03,0x00,0x00,0xFF,0x25,0x37,0x00,0x00,0x00,0x8B,0x86,0x6C,0x0B,0x00,0x00,0x85,0xC0,0x7E,0x15,0x48,0x39,0xD3,0x74,0x10,0x5A,0x59,0x58,0x44,0x8B,0xBE,0x68,0x03,0x00,0x00,0xFF,0x25,0x20,0x00,0x00,0x00,0x5A,0x59,0x58,0x44,0x8B,0xBE,0x68,0x03,0x00,0x00,0xFF,0x25,0x18,0x00,0x00,0x00 };
static void InstallRoadReach(void)
{
    static const unsigned char sC[7] = { 0x44,0x8B,0xBE,0x68,0x03,0x00,0x00 };
    unsigned char* c = g_exe + 0x787B3B;
    if (!rd(c, 7) || memcmp(c, sC, 7)) { H->log(TAG "  road reach: code differs - straight line only"); return; }
    unsigned char* cave = H->allocNear(g_exe + 0x787000, 160);
    if (!cave) return;
    memcpy(cave, kCaveC, sizeof kCaveC);
    u64* d = (u64*)(cave + 96);
    d[0] = (u64)&g_winTbl[0]; d[1] = (u64)(g_exe + 0x787B42); d[2] = (u64)(g_exe + 0x787BA0); d[3] = (u64)(g_exe + 0x787BC7);
    FlushInstructionCache(GetCurrentProcess(), cave, 160);
    if (PatchJmp(c, sC, cave)) H->log(TAG "  workshop window: road reach finds polluting factories");
}

static int Check(const char* what, const unsigned char* at, const unsigned char* sig, size_t n)
{
    if (!rd(at, n) || memcmp(at, sig, n)) { H->log(TAG "  %s does not match WRSR 1.2.0.9 - refusing to start", what); return 0; }
    return 1;
}

int scrubber_init(const TsmHost* host)
{
    H = host; g_exe = host->exeBase;
    {   const char* pd = host->pluginDir ? host->pluginDir : ""; lstrcpynA(g_iniPath, pd, MAX_PATH - 16); lstrcatA(g_iniPath, "\\scrubber.ini");
        // Exhaust Filters keeps its settings and filter states beside its scrubber.dll, in the workshop item. Taken over once, when we have none yet.
        static const char* const kFile[4] = { "scrubber.ini", "scrubber_filter.dat", "scrubber_manuell.dat", "scrubber_zuweisung.dat" }; char p[MAX_PATH];
        if (GetModuleFileNameA((HMODULE)host->exeModule, p, sizeof p)) {      // <library>/steamapps/common/<game>/SOVIET64.exe -> steamapps/workshop/content/784150/3856890137
            for (int i = 0; i < 3; ++i) { char* c = strrchr(p, '\\'); if (c) *c = 0; }
            for (int i = 0; i < 4; ++i) { char q[MAX_PATH * 2], z[MAX_PATH * 2]; snprintf(q, sizeof q, "%s\\workshop\\content\\784150\\3856890137\\plugins\\%s", p, kFile[i]); snprintf(z, sizeof z, "%s\\%s", pd, kFile[i]);
                if (GetFileAttributesA(z) == INVALID_FILE_ATTRIBUTES && CopyFileA(q, z, TRUE)) H->log(TAG "  %s of Exhaust Filters taken over", kFile[i]); } } }
    if (!IniInt("enabled", 1)) return 1;
    s_maxFilter   = ConfigFloat("max_filter", 0.8f);
    s_radius      = ConfigFloat("radius", 300.0f);
    s_chemPerTon  = ConfigFloat("chemicals_per_ton", 0.0f);
    s_marker      = ConfigFloat("marker_capacity", 24.75f);
    s_daysPerYear = ConfigFloat("days_per_year", 365.0f);
    s_logTonnes   = ConfigFloat("log_every_tonnes", 5.0f);
    s_rescanCalls = IniInt("rescan_calls", 2048);
    s_perTon[M_CHEM]   = s_chemPerTon;
    s_perTon[M_FABRIC] = ConfigFloat2("fabric_per_ton", "stoff_pro_tonne", 0.0f);
    s_perTon[M_STEEL]  = ConfigFloat2("steel_per_ton", "stahl_pro_tonne", 0.0f);
    CfgStr("exhaust_waste", "abgas_muell",      s_wasteName[M_N],      32, "waste_toxic");
    CfgStr("chemicals_waste", "chemikalien_muell", s_wasteName[M_CHEM],  32, "waste_toxic");
    CfgStr("fabric_waste", "stoff_muell",      s_wasteName[M_FABRIC], 32, "waste_burnable");
    CfgStr("steel_waste", "stahl_muell",      s_wasteName[M_STEEL],  32, "waste_steel");
    s_ashShare     = ConfigFloat2("ash_share", "asche_anteil", 0.3f);
    s_repProbe     = IniInt("repair_probe", 0);
    s_uiTrace      = IniInt("ui_trace", 0);
    s_capacity     = ConfigFloat2("capacity", "filter_kapazitaet", 2.0f);
    s_wearFrom     = ConfigFloat2("wear_from", "verschleiss_ab", 0.75f);
    s_swapAt       = ConfigFloat2("swap_at", "tausch_ab", 0.7f);
    s_cartFabric   = ConfigFloat2("cartridge_fabric", "patrone_stoff", 0.4f);
    s_cartSteel    = ConfigFloat2("cartridge_steel", "patrone_stahl", 0.13f);
    s_cartChem     = ConfigFloat2("cartridge_chemicals", "patrone_chemikalien", 1.35f);
    s_chemExtra    = ConfigFloat2("chemicals_extra", "chemie_mehrverbrauch", 0.5f);
    s_cartCoal     = ConfigFloat2("cartridge_coal", "patrone_kohle", 2.0f);
    s_maxCoal      = ConfigFloat2("max_filter_coal", "max_filter_kohle", 0.5f);
    s_capCoal      = ConfigFloat2("capacity_coal", "filter_kapazitaet_kohle", 1.0f);
    s_coalMode     = CfgInt("cartridge_type", "patrone_art", 0);
    CfgStr("coal_waste", "kohle_muell", s_coalWasteName, sizeof s_coalWasteName, "waste_toxic");
    {
        const char* pd = host->pluginDir; int n = 0;
        if (pd) { while (pd[n] && n < MAX_PATH - 24) { g_datPath[n] = pd[n]; ++n; } }
        const char* fn = "\\scrubber_filter.dat"; for (int k = 0; fn[k]; ++k) g_datPath[n++] = fn[k];
        g_datPath[n] = 0;
    }
    if (s_ashShare > 1.0f) s_ashShare = 1.0f;
    s_ownPollution = ConfigFloat2("own_pollution", "eigene_verschmutzung", 0.0f);
    s_statusSec   = IniInt("status_seconds", 60);
    if (s_maxFilter > 1.0f) s_maxFilter = 1.0f;
    if (s_maxFilter < 0.0f) s_maxFilter = 0.0f;
    if (s_rescanCalls < 64) s_rescanCalls = 64;
    if (!(s_daysPerYear > 0)) s_daysPerYear = 365.0f;
    return 0;
}

int scrubber_start(void)
{
    if (H->exeSize != 0xAE9000) { H->log(TAG "  SOVIET64.exe is not 1.2.0.9 - refusing"); return 1; }
    unsigned char* emit = g_exe + RVA_EMIT;
    if (!Check("emitter prologue", emit, kEmitSig, sizeof kEmitSig)) return 1;
    if (!Check("emitter radioactive test", emit + 0x25, kEmitBody1, sizeof kEmitBody1)) return 1;
    if (!Check("emitter research flag A", emit + 0x38, kEmitBody2, sizeof kEmitBody2)) return 1;
    if (!Check("emitter research flag B", emit + 0x49, kEmitBody3, sizeof kEmitBody3)) return 1;
    if (!Check("emitter t/year read", emit + 0x6D, kEmitBody4, sizeof kEmitBody4)) return 1;
    if (!Check("ResourceGet", g_exe + RVA_RESGET, kResGetSig, sizeof kResGetSig)) return 1;
    g_resGet = (t_ResGet)(g_exe + RVA_RESGET);
    g_getPos = (t_GetPos)GetProcAddress((HMODULE)H->engineModule, "?GetPosition@C3D_NODE@@QEAA?AVC3DVECTOR3@@XZ");
    if (!g_getPos) { H->log(TAG "  C3D_NODE::GetPosition not exported - refusing"); return 1; }
    scr_gsTarget = (void*)GetStringDetour;
    if (!H->patchIat(H->exeModule, "C3DDLL64.dll", "?GetString@C3D_LANGUAGE@@QEAAPEA_WH@Z", (void*)scr_GetStringEntry, (void**)&g_getString, "scrubber texts"))
        H->log(TAG "  texts not hooked - building without name, window texts in German");
    s_list = CfgInt("filter_list", "filterliste", 1);
    s_chkDy = (float)CfgInt("checkbox_offset", "haekchen_versatz", 32);
    g_check = (t_Check)(g_exe + RVA_CHECKBOX);
    { const char* pd = H->pluginDir; int n = 0; if (pd) while (pd[n] && n < MAX_PATH - 24) { g_exPath[n] = pd[n]; ++n; }
      const char* fn = "\\scrubber_zuweisung.dat"; for (int k = 0; fn[k]; ++k) g_exPath[n++] = fn[k]; g_exPath[n] = 0;
      for (int k = 0; k <= n; ++k) g_manPath[k] = g_exPath[k];
      const char* f2 = "\\scrubber_manuell.dat"; char* sl = g_manPath; for (char* q = g_manPath; *q; ++q) if (*q == '\\') sl = q;
      for (int k = 0; f2[k]; ++k) sl[k] = f2[k]; sl[lstrlenA(f2)] = 0; }
    g_print = (t_Print)GetProcAddress((HMODULE)H->engineModule, "?PrintLeftUnicode@C3D_FONTMANAGER@@QEAAXPEAVC3D_FONT@@MMKPEB_WZZ");
    if (s_list && g_print) {
        if (!H->installInlineHook(g_exe + RVA_STORDRAW, (void*)StorDrawDetour, (void**)&g_origStor, kStorDrawSig, sizeof kStorDrawSig, "scrubber filter list"))
            H->log(TAG "  filter list not hooked - no list in the window");
    }
    s_vehicles   = CfgInt("vehicles", "fahrzeuge", 1);
    s_jobWorkers = CfgInt("vehicle_workers", "fahrzeug_arbeiter", 2);
    if (s_vehicles) {
        g_jobCreate = (unsigned (*)(void*, unsigned char*, unsigned char*, int))(g_exe + RVA_JOBCREATE);
        g_vecGrow   = (t_VecGrow)(g_exe + RVA_VECGROW);
        g_addJob    = (t_AddJob)(g_exe + RVA_ADDJOB);
        g_free      = (t_Free)(g_exe + RVA_FREE);
        if (!H->installInlineHook(g_exe + RVA_JOBSCAN, (void*)JobScanDetour, (void**)&g_origJobScan, kJobScanSig, sizeof kJobScanSig, "scrubber repair job scan")) {
            H->log(TAG "  repair job scan not hooked - service vehicles off"); g_jobCreate = 0; s_vehicles = 0;
        }
    }
    if (s_vehicles && !H->installInlineHook(g_exe + RVA_BLDSAVE, (void*)BldSaveDetour, (void**)&g_origBldSave, kBldSaveSig, sizeof kBldSaveSig, "scrubber building save"))
        H->log(TAG "  building save not hooked - do not save while service jobs run");
    if (s_vehicles && !H->installInlineHook(g_exe + RVA_PICKHANDLER, (void*)PickDetour, (void**)&g_origPick, kPickSig, sizeof kPickSig, "scrubber map pick"))
        { g_origPick = 0; H->log(TAG "  map pick not hooked - no assign button"); }
    s_cartIcon = CfgInt("cartridge_icon", "patronen_symbol", 1);
    s_hiliteMs = CfgInt("highlight_ms", "hervorhebung_ms", 0);
    s_listFont = CfgInt("list_font", "liste_schrift", 1);
    s_jobList = CfgInt("job_list", "auftragsliste", 1);
    s_resRow = CfgInt("job_material", "auftrag_material", 1);
    {   unsigned char* c = g_exe + 0x788EC4; static const unsigned char e[8] = { 0xC7,0x44,0x24,0x20,0x00,0x00,0x99,0xFF }; DWORD old;
        if (rd(c, 8) && !memcmp(c, e, 8) && VirtualProtect(c, 8, PAGE_EXECUTE_READWRITE, &old)) g_statusColor = (volatile unsigned*)(c + 4);
        else H->log(TAG "  status colour: code differs - stays red"); }
    CfgStr("research", "forschung", s_resName, sizeof s_resName, "pollution_filters_installation");
    CfgStr("menu_near", "menue_neben", s_menuNear, sizeof s_menuNear, "waste_treatment_plant_v2");
    CfgStr("building", "gebaeude", s_bldSuffix, sizeof s_bldSuffix, "/filterwerkstatt");
    scr_research_on = s_resName[0] != 0;      // the core hooks the reading of the researches (part_b.c)
    if (!scr_research_on) H->log(TAG "  research: empty in scrubber.ini - the workshop is always available");
    s_hideRows = CfgInt("hide_repair_rows", "werkstatt_zeilen_ausblenden", 1);
    if (s_vehicles && s_hideRows) InstallRowHider();
    if (s_vehicles) InstallRoadReach();
    if (!H->installInlineHook(emit, (void*)Detour, (void**)&g_orig, kEmitSig, sizeof kEmitSig, "scrubber building emitter")) {
        H->log(TAG "  hook refused - nothing changed"); return 1;
    }
    H->log(TAG "  active %s: cartridges filter up to %.0f%% (chemicals) / %.0f%% (coal), swap at %.0f%%",
           info_version, (double)(s_maxFilter * 100.0f), (double)(s_maxCoal * 100.0f), (double)(s_swapAt * 100.0f));
    return 0;
}
