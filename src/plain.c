// plain.c - included by part_b.c: names of buildings, unlocks from research.ini, access to the service vehicles of another plugin.
unsigned long long scr_callerR13;                          // written by LuaGsStub
static int g_blockScrubber;
int scr_research_on = 0; const unsigned scr_rva_researchload = 0x310A60u;
static const unsigned char kResLoadSig[] = { 0x48,0x8B,0xC4, 0x55, 0x41,0x54, 0x41,0x55, 0x41,0x56, 0x41,0x57, 0x48,0x8D,0xA8,0xE8,0xFA,0xFF,0xFF };
const unsigned char* scr_research_sig(size_t* n) { *n = sizeof kResLoadSig; return kResLoadSig; }
// Research 'res' additionally unlocks all building types whose name ends with 'suffix'. -1 = research missing.
#define PU_BSTRIDE 0xE98
#define PU_RSTRIDE 0x138
#define PU_UNLOCK  0x68
int scr_research_unlock(const char* res, const char* suffix)
{
    unsigned char *tb = *(unsigned char**)(g_exe + 0xA30AF0), *te = *(unsigned char**)(g_exe + 0xA30AF8), *rb = *(unsigned char**)(g_exe + 0xA30738), *re = *(unsigned char**)(g_exe + 0xA30740), *rec = 0;
    size_t ln = strlen(res), ls = strlen(suffix); int added = 0, ok = 0;
    if (!tb || te <= tb || !rb || re <= rb || (re - rb) % PU_RSTRIDE || (te - tb) % PU_BSTRIDE || !ln || !ls) return 0;
    for (unsigned char* r = rb; r < re; r += PU_RSTRIDE) {                        // every unlock vector must point to building types
        unsigned char** v = (unsigned char**)(r + PU_UNLOCK);
        if (v[0] && v[1] > v[0]) { ++ok; for (unsigned char** p = (unsigned char**)v[0]; p < (unsigned char**)v[1]; ++p) if (*p < tb || *p >= te || (*p - tb) % PU_BSTRIDE) { LOG("research: unlock lists look different - not touched"); return 0; } }
        for (int o = 0; !rec && o + ln < 0x68; ++o) if (!memcmp(r + o, res, ln + 1)) rec = r;
    }
    if (!ok) return 0; if (!rec) return -1;
    for (unsigned char* t = tb; t < te; t += PU_BSTRIDE) {
        size_t lt = strnlen((const char*)t, 0x100); if (lt < ls || memcmp(t + lt - ls, suffix, ls)) continue;
        unsigned char** v = (unsigned char**)(rec + PU_UNLOCK); int have = 0;
        for (unsigned char** p = (unsigned char**)v[0]; v[0] && p < (unsigned char**)v[1]; ++p) if (*p == t) have = 1;
        if (have) continue;
        unsigned char* tp = t; ((void (*)(void*, void*))(g_exe + 0x054960))(v, &tp); ++added;                 // the game's push_back
        LOG("research: '%s' now also unlocks %s", res, (const char*)t);
    }
    return added;
}
// 0.9.1: the plugin Exhaust Filters (scrubber.dll) wants to hook the same place in the game to tie its workshop to a research. lua is
// loaded first, so its hook is refused; lua does it instead, with the settings of that plugin.
static void ServicesResearch(void);
void scrubber_research_loaded(void)
{
    ServicesResearch();
    if (!GetModuleHandleA("scrubber.dll") || !H->configInt("scrubber.ini", "scrubber", "enabled", 1)) return;
    char old[64], res[64]; H->configString("scrubber.ini", "scrubber", "forschung", old, sizeof old, "pollution_filters_installation");
    H->configString("scrubber.ini", "scrubber", "research", res, sizeof res, old); if (!res[0]) return;       // empty = always available
    int k = scr_research_unlock(res, "/filterwerkstatt");
    if (k < 0) LOG("exhaust filters: research '%s' not found - the workshop is always available", res);
    else if (k > 0) LOG("exhaust filters: workshop tied to research '%s' (done by lua, scrubber.dll cannot hook the same place)", res);
}
// name as in the game's window: type+0x200 = text number ($NAME / $NAME_STR), otherwise the type name
void scr_display_name(unsigned char* b, wchar_t* out, int n)
{
    out[0] = 0; unsigned char* ty = rd(b, 0x1200) ? *(unsigned char**)(b + 0x318) : 0; if (!ty || !rd(ty, 0x210)) return;
    wchar_t* w = g_origGS ? g_origGS(g_exe + 0x9E15A0, *(int*)(ty + 0x200)) : 0; int i = 0;
    if (w && rd(w, 2)) for (; w[i] && i < n - 1 && i < 24; ++i) out[i] = w[i];
    if (!i) { const char* nm = (const char*)ty, *sl = nm; for (const char* p = nm; *p && p < nm + 63; ++p) if (*p == '/') sl = p + 1;
        for (; sl[i] && i < n - 1 && i < 24; ++i) out[i] = (wchar_t)(sl[i] == '_' ? ' ' : (unsigned char)sl[i]); }
    out[i] = 0;
}
// service vehicles: from another plugin, see services_api.h
#include "services_api.h"
static const ServiceApi* g_svc;
static void ServicesFind(void)
{
    if (g_svc) return; const ServiceApi* t = (const ServiceApi*)H->consume(SERVICE_NAME, 1); if (!t || t->size < sizeof *t) return;
    g_svc = t; g_svcR13 = t->caller_r13; g_blockScrubber = 1; LOG("service vehicles: plugin found, service_* available");
}
int svc_register(const char* s) { if (g_svc) return g_svc->reg(s); static int said; if (!said++) LOG("service_register: no plugin with service vehicles is running (W&R++ New Industry brings one)"); return 0; }
int svc_job(unsigned char* o, unsigned char* t, const char** r, const float* a, int n, int w, const char** why) { if (g_svc) return g_svc->job(o, t, r, a, n, w, why); *why = "no plugin with service vehicles"; return 0; }
int svc_state(int id, float* d, unsigned char** o, unsigned char** t) { return g_svc ? g_svc->state(id, d, o, t) : 0; }
int svc_is_office(unsigned char* b) { return g_svc ? g_svc->is_office(b) : 0; }
int svc_running(unsigned char* o) { return g_svc ? g_svc->running(o) : 0; }
void svc_tick(void* w) { if (g_svc) g_svc->tick(w); }
int svc_dump(unsigned char* o, char* out, int cap) { return g_svc ? g_svc->dump(o, out, cap) : snprintf(out, cap, "no plugin with service vehicles"); }
static void ServicesResearch(void) { if (g_svc) g_svc->research_loaded(); }
