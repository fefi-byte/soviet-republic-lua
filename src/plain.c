// plain.c - included by part_b.c: names of buildings. Service vehicles, building unlocks from research.ini and the control of the mod Exhaust Filters are
// in filter_workshop.c (compiled on its own).
static int g_blockScrubber;                                // scrubber.dll of Exhaust Filters is not loaded: its work is done here
extern int scrubber_init(const TsmHost* host); extern int scrubber_start(void);
static void ServicesStart(void)
{
    if (GetModuleHandleA("scrubber.dll")) { LOG("Exhaust Filters: scrubber.dll was loaded before the Lua API - it keeps running, no service vehicles"); return; }
    if (scrubber_init(H)) { LOG("service vehicles and exhaust filters are switched off in scrubber.ini"); return; }
    if (scrubber_start()) { LOG("service vehicles and exhaust filters not started - see the lines above"); return; }
    g_blockScrubber = 1;
}
// name as in the game's window: type+0x200 = text number ($NAME / $NAME_STR), otherwise the type name
void scr_display_name(unsigned char* b, wchar_t* out, int n)
{
    out[0] = 0; unsigned char* ty = rd(b, 0x1200) ? *(unsigned char**)(b + 0x318) : 0; if (!ty || !rd(ty, 0x210)) return;
    extern wchar_t* TitleOf(int id); wchar_t* w = TitleOf(*(int*)(ty + 0x200)); if (!w && g_origGS) w = g_origGS(g_exe + 0x9E15A0, *(int*)(ty + 0x200)); int i = 0;
    if (w && rd(w, 2)) for (; w[i] && i < n - 1 && i < 60; ++i) out[i] = w[i];
    if (!i) { const char* nm = (const char*)ty, *sl = nm; for (const char* p = nm; *p && p < nm + 63; ++p) if (*p == '/') sl = p + 1;
        for (; sl[i] && i < n - 1 && i < 60; ++i) out[i] = (wchar_t)(sl[i] == '_' ? ' ' : (unsigned char)sl[i]); }
    out[i] = 0;
}
