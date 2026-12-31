// overlay.c - own needs in the window "Show overlays" (1.11), included by window.c after the needs part.
//
// The overlay (world+0xD4B0, exe+0xA2C3D0) is a page (+0x78), a filter on that page (+0x84), a distance (+0x80) and two lists that are filled anew in every
// frame: buildings (+0x18) and one number per building (+0x30). exe+0x4C7760 draws the window and fills the lists, exe+0x4C57F0 draws icons and numbers on the map
// and empties them. The filter is only a number and the pictures come from tables next to the exe, so ours look like a filter of the game to everybody else:
//   page 3 "preferences of the citizens": filter 18, number = average level of the residents in percent
//   page 0 "access to goods":             filter 2 (clothes), number = tons on the shelf; the homes in reach are coloured by the game itself
// While the window is filled the filter is -1 (nothing selected), then our lists go in. For the map our picture is lent to the table for one call.
#define OV_PAGE   0x78
#define OV_DIST   0x80
#define OV_FILTER 0x84
#define OV_BUILD  0x18
#define OV_VALUE  0x30
static const struct { int page, like, step; unsigned table, anchor; } kOv[2] = {       // table: picture of the filter "like", anchor: picture of the last icon in the row
    { 3, 18, 60, 0xA2A1B8 + 8 * 8, 0xA2A198 + 3 * 8 },                                  // row radio, television, computer, car
    { 0,  2, 60, 0xA2A9E0 + 2 * 8, 0xA2A9E0 + 3 * 8 } };                                // row food, meat, clothes, electronics
typedef void (*t_OvCalc)(unsigned char*, char); typedef void (*t_OvMap)(unsigned char*);
static t_OvCalc o_OvCalc; static t_OvMap o_OvMap; static int g_ovSel = -1, g_ovP; static struct { float x, y, w; } g_ovAt[2];
static void* (*g_nvGood)(int); static void api_needGoods(void* (*fn)(int)) { g_nvGood = fn; }
#define OVI(off) (*(int*)(ov + (off)))
static void OvSee(void)                                        // every picture the window draws: remember where the last icon of the row is
{
    for (int i = 0; i < 2; ++i) if (g_ulast && g_ulast == *(void**)(g_exe + kOv[i].anchor)) { g_ovAt[i].x = U_POSX; g_ovAt[i].y = U_POSY; g_ovAt[i].w = U_DIMX; }
}
static int OvPage(int page) { for (int i = 0; i < 2; ++i) if (kOv[i].page == page) return i; return -1; }
static int OvHas(int i, int k) { return g_nv && k >= 0 && k < g_nv->count() && g_nv->active(k) && (i == 0 || (g_nvGood && g_nvGood(k))); }
static int OvOn(unsigned char* ov) { return g_ovSel >= 0 && OVI(OV_PAGE) == kOv[g_ovP].page && OVI(OV_FILTER) == kOv[g_ovP].like && OvHas(g_ovP, g_ovSel); }
static void OvAdd(unsigned char* ov, unsigned char* b, float v)
{
    ((void (*)(void*, void*))(g_exe + 0x54960))(ov + OV_BUILD, &b); ((void (*)(void*, void*))(g_exe + 0x45C20))(ov + OV_VALUE, &v);
}
static void OvFill(unsigned char* ov)
{
    *(void**)(ov + OV_BUILD + 8) = *(void**)(ov + OV_BUILD); *(void**)(ov + OV_VALUE + 8) = *(void**)(ov + OV_VALUE);
    unsigned char** v = *(unsigned char***)(g_exe + 0xA30AD8), **e = *(unsigned char***)(g_exe + 0xA30AE0); float dist = *(float*)(ov + OV_DIST); void* good = g_ovP ? g_nvGood(g_ovSel) : 0;
    for (; v && v < e; ++v) {                                  // the same conditions as in the game: finished, in reach of the camera, in use
        unsigned char* b = *v, *t = *(unsigned char**)(b + 0x318); if (!t || b[0xEA8] || !b[0x115A] || !(*(float*)(b + 0x115C) < dist) || !(*(float*)(b + 0x604) >= 1)) continue;
        int kind = *(int*)(t + 0x368);
        if (!g_ovP) { if (kind != 2) continue; float p = g_nv->list(g_ovSel, b + 0xBC0); if (p >= 0) OvAdd(ov, b, p * 100); continue; }
        if (kind != 3) continue; int done = 0;
        for (unsigned char* s = *(unsigned char**)(b + 0x970), *se = *(unsigned char**)(b + 0x978); s && s < se && !done; s += 0xE0) {
            unsigned c = *(unsigned*)(s + 0x90); if (c >= 12 || !(0x821u >> c & 1)) continue;
            for (unsigned char* q = *(unsigned char**)s; q < *(unsigned char**)(s + 8); q += 16) if (*(void**)q == good) { OvAdd(ov, b, *(float*)(q + 8)); done = 1; break; }
        }
    }
}
static void OvClick(void)                                      // the sound of the game for a click on such an icon
{
    typedef char (*t_CfgHas)(void*, const char*); typedef char* (*t_CfgStr)(void*, const char*); typedef char (*t_Play)(void*, const char*, char, float, const char*);
    t_CfgHas has = (t_CfgHas)Sym("?GetValueExist@C3D_CONFIGURATOR@@QEAA_NPEAD@Z"); t_CfgStr str = (t_CfgStr)Sym("?GetValueString@C3D_CONFIGURATOR@@QEAAPEADPEAD@Z"); t_Play play = (t_Play)Sym("?PlaySound2D@C3D_SOUNDMANAGER@@QEAA_NPEAD_NM0@Z");
    void* sm = *(void**)(g_exe + 0xA2ECC8), *cfg = g_exe + 0xA2ECD0; if (!has || !str || !play || !sm || g_exe[0xA1EF5C] || !has(cfg, "gui_subtab_click")) return;
    play(sm, str(cfg, "gui_subtab_click"), 1, 1, 0);
}
static void OvIcons(unsigned char* ov)
{
    int i = OvPage(OVI(OV_PAGE)); if (i < 0 || g_ovAt[i].w <= 0) return;
    float z = GF(0x9DC08C), x = g_ovAt[i].x; int n = 4, on = OvOn(ov) ? g_ovSel : -1, pick = -1; __attribute__((aligned(16))) float m[16] = { 0 }; e_Mouse(Input(), (V3*)m);
    for (int k = 0; g_nv && k < g_nv->count() && n < 10; ++k) {
        if (!OvHas(i, k)) continue; TexInfo* t = Tex(g_nv->icon(k)); if (!t || !t->tex) continue; ++n; x += kOv[i].step * z;
        NvIcon(k, x, g_ovAt[i].y, g_ovAt[i].w); int hov = e_Coll && e_Coll(Panel(), (V3*)m, 1, 1);
        FCOL c = { 1, 1, 1, k == on || hov ? 1.0f : i ? GF(0x9537CC) : GF(0x95136C) }; e_Col(Panel(), &c);
        if (hov) { wcsncpy((wchar_t*)(g_exe + 0xA2C560), g_nv->title(k), 95); ((wchar_t*)(g_exe + 0xA2C560))[95] = 0; if (g_exe[0xA9EF51]) pick = k; }
        o_UDraw(Panel(), 0, 0, 1, 1, 0, 1);
    }
    FCOL white = { 1, 1, 1, 1 }; e_Col(Panel(), &white); if (pick < 0) return;
    g_ovSel = pick; g_ovP = i; OVI(OV_FILTER) = kOv[i].like; OvClick(); OvFill(ov);
}
static void d_OvCalc(unsigned char* ov, char hidden)
{
    int mine = OvOn(ov), page = OVI(OV_PAGE); if (!mine) g_ovSel = -1; if (mine) OVI(OV_FILTER) = -1;
    g_ovAt[0].w = g_ovAt[1].w = 0; g_ovRec = !hidden; o_OvCalc(ov, hidden); g_ovRec = 0;
    if (mine) { if (OVI(OV_PAGE) != page || OVI(OV_FILTER) != -1) g_ovSel = -1; else { OVI(OV_FILTER) = kOv[g_ovP].like; OvFill(ov); } }
    if (!hidden) OvIcons(ov);
}
static void d_OvMap(unsigned char* ov)
{
    void** slot = 0, *old = 0; if (OvOn(ov)) { TexInfo* t = Tex(g_nv->icon(g_ovSel)); if (t && t->tex) { slot = (void**)(g_exe + kOv[g_ovP].table); old = *slot; *slot = t->tex; } }
    o_OvMap(ov); if (slot) *slot = old;
}
static void PatchOverlay(void)
{
    static const unsigned char sC[19] = { 0x48,0x8B,0xC4,0x55,0x41,0x54,0x41,0x55,0x41,0x56,0x41,0x57,0x48,0x8D,0xA8,0x78,0xFA,0xFF,0xFF }, sM[15] = { 0x48,0x8B,0xC4,0x48,0x89,0x58,0x10,0x48,0x89,0x70,0x18,0x48,0x89,0x78,0x20 },
        sP[15] = { 0x48,0x89,0x5C,0x24,0x08,0x57,0x48,0x83,0xEC,0x20,0x48,0x8B,0x41,0x08,0x48 };
    if (!g_uok || memcmp(g_exe + 0x54960, sP, 15) || memcmp(g_exe + 0x45C20, sP, 15) || memcmp(g_exe + 0x4C7760, sC, 19) || memcmp(g_exe + 0x4C57F0, sM, 15)) { LOG("needs: the overlay window looks different - not shown there"); return; }
    if (!H->installInlineHook(g_exe + 0x4C57F0, (void*)d_OvMap, (void**)&o_OvMap, sM, 15, "window overlay map")
        || !H->installInlineHook(g_exe + 0x4C7760, (void*)d_OvCalc, (void**)&o_OvCalc, sC, 19, "window overlay")) { LOG("needs: overlay window not hooked"); return; }
    LOG("needs: shown in the overlay window");
}
