// values.c - what citizens, buildings and vehicles use up and how fast things wear out (included by part_b.c, 0.9.2)
// All of it are factors for game_value, 1 = as in the game.
//   clothes_wear, electronics_wear         loss per round of a citizen in the daily plan (exe+0x878270)
//   food_use, meat_use, clothes_use, electronics_use, alcohol_use   amounts on the shopping list of a citizen; what it does to the citizen stays the same
//   home_electricity, home_water           residents at home (exe+0x1D5FC0, 0x1D5F20 radio and television, 0x1A8BD0)
//   building_electricity                   lighting and staff of all other buildings (exe+0x1D5C30); electricity of a production is an input like any other
//   heating                                heat used by heated buildings (exe+0x4AE620): demand and flow are divided by the same 60, the temperature stays
//   vehicle_wear                           loss of remaining life of vehicles (exe+0x6F5C20)
//   fuel_use                               consumption per second, a field of the vehicle type, so that windows and range show it too
#define W_VTYPES 0x128F8           // vector of vehicle types
#define VT_SIZE  0xA0C8
#define VT_FUEL  0x86DC
static struct { float homeA, homeB, water, build, heat, pad; double vehicle; } *g_use;             // near the exe, read by the game's code
static float *g_vtOrig, *g_vtSet; static unsigned char* g_vtBase; static int g_nvt;
static void FuelPush(float f)
{
    unsigned char** v = (unsigned char**)(World() + W_VTYPES); if (!rd(v, 16) || !v[0] || v[1] <= v[0] || (v[1] - v[0]) % VT_SIZE) return;
    int n = (int)((v[1] - v[0]) / VT_SIZE); if (n > 20000 || !rd(v[0], VT_SIZE) || !rd(v[1] - VT_SIZE, VT_SIZE)) return;
    if (v[0] != g_vtBase || n != g_nvt) {                              // first time or the list was read again: these are the original values
        float *a = realloc(g_vtOrig, n * 4), *b; if (!a) return; g_vtOrig = a; b = realloc(g_vtSet, n * 4); if (!b) return; g_vtSet = b;
        for (int i = 0; i < n; ++i) g_vtOrig[i] = g_vtSet[i] = *(float*)(v[0] + (size_t)i * VT_SIZE + VT_FUEL);
        g_vtBase = v[0]; g_nvt = n;
    }
    for (int i = 0; i < n; ++i) { float* p = (float*)(v[0] + (size_t)i * VT_SIZE + VT_FUEL); if (*p != g_vtSet[i]) g_vtOrig[i] = *p; *p = g_vtSet[i] = g_vtOrig[i] * f; }
}
static void UsePush(int i)
{
    float v = g_gv[i].val;
    if (i == GV_FUEL) FuelPush(v);
    if (!g_use) return;
    if (i == GV_HOMEEL) { g_use->homeA = *(float*)(g_exe + 0x951048) * v; g_use->homeB = *(float*)(g_exe + 0x951040) * v; }
    else if (i == GV_HOMEWA) g_use->water = *(float*)(g_exe + 0x95105C) * v;
    else if (i == GV_BUILDEL) g_use->build = *(float*)(g_exe + 0x951048) * v;
    else if (i == GV_HEATING) g_use->heat = *(float*)(g_exe + 0x952064) / v;
    else if (i == GV_VWEAR) g_use->vehicle = v;
}
// around the daily plan of a citizen: clothes and electronics of the person and up to three children
typedef struct { unsigned char* p[4]; float c[4], e[4]; int on; } UseSave;
static void UseKeep(UseSave* u, unsigned char* p)
{
    u->on = p && (g_gv[GV_CWEAR].val != 1 || g_gv[GV_EWEAR].val != 1); if (!u->on) return;
    u->p[0] = p; for (int i = 0; i < 3; ++i) u->p[i + 1] = *(unsigned char**)(p + 0xB0 + 8 * i);
    for (int i = 0; i < 4; ++i) if (u->p[i]) { u->c[i] = *(float*)(u->p[i] + 0xF8); u->e[i] = *(float*)(u->p[i] + 0xFC); }
}
static void UseBack(UseSave* u, unsigned char* p)
{
    if (u->on) for (int i = 0; i < 4; ++i) if (u->p[i]) for (int k = 0; k < 2; ++k) {
        float *x = (float*)(u->p[i] + 0xF8 + 4 * k), was = k ? u->e[i] : u->c[i]; if (*x >= was) continue;
        float y = was - (was - *x) * g_gv[k ? GV_EWEAR : GV_CWEAR].val; *x = y > 0 ? y : 0; }
    static const char* const good[4] = { "food", "meat", "clothes", "eletronics" };                // spelled like this in the game
    if (!p || (g_gv[GV_UFOOD].val == 1 && g_gv[GV_UMEAT].val == 1 && g_gv[GV_UCLOTH].val == 1 && g_gv[GV_UELEC].val == 1 && g_gv[GV_UALCO].val == 1)) return;
    int n = *(int*)(p + P_NDEM); if (n > 7) n = 7;
    for (int i = 0; i < n; ++i) { unsigned char *e = p + P_DEM + 0x80 * i, *r = *(unsigned char**)(e + 0x10); int kd = *(int*)(e + 8), k = 4;      // 1 food shop, 2 department store, 3 pub (tonnes of alcohol, no good given)
        if (kd == 1 || kd == 2) { for (k = 0; k < 4; ++k) if (r && !strcmp((char*)r, good[k])) break; if (k == 4) continue; } else if (kd != 3) continue;
        float f = g_gv[GV_UFOOD + k].val; *(float*)e *= f; *(float*)(e + 4) *= f; }
}
static int DispIs(unsigned site, const char* op, int n, unsigned target)                            // op code and constant at this place as expected?
{ int d; if (!GvSig(site, op, n)) return 0; memcpy(&d, g_exe + site + n, 4); return site + n + 4 + d == target; }
static void UseInstall(void)
{
    unsigned char* m = (unsigned char*)H->allocNear(g_exe + 0x450000, 256); DWORD old; if (!m || !VirtualProtect(m, 256, PAGE_EXECUTE_READWRITE, &old)) return;
    g_use = (void*)m; for (int i = GV_CWEAR; i < GV_N; ++i) UsePush(i);
    if (DispIs(0x1D606F, "\xF3\x0F\x59\x1D", 4, 0x951048) && DispIs(0x1D6082, "\xF3\x0F\x59\x2D", 4, 0x951040) && DispIs(0x1D5F20, "\xF3\x0F\x59\x1D", 4, 0x951040))
        g_gv[GV_HOMEEL].ok = GvDisp(0x1D6073, &g_use->homeA) && GvDisp(0x1D6086, &g_use->homeB) && GvDisp(0x1D5F24, &g_use->homeB);
    if (DispIs(0x1A8CCD, "\xF3\x0F\x59\x15", 4, 0x95105C)) g_gv[GV_HOMEWA].ok = GvDisp(0x1A8CD1, &g_use->water);
    if (DispIs(0x1D5CF0, "\xF3\x44\x0F\x10\x1D", 5, 0x951048)) g_gv[GV_BUILDEL].ok = GvDisp(0x1D5CF5, &g_use->build);
    if (DispIs(0x4AE732, "\xF3\x0F\x5E\x15", 4, 0x952064) && DispIs(0x4AE754, "\xF3\x0F\x5E\x05", 4, 0x952064)) g_gv[GV_HEATING].ok = GvDisp(0x4AE736, &g_use->heat) && GvDisp(0x4AE758, &g_use->heat);
    static const unsigned char sV[8] = { 0xF2,0x0F,0x58,0xB3,0xA8,0x1B,0x00,0x00 };                 // addsd xmm6, [rbx+1BA8h]: wear of this step
    if (GvSig(0x6F5D6D, sV, 8)) {
        unsigned char *st = m + 64, c[64]; memcpy(c, sV, 8); memcpy(c + 8, "\xF2\x0F\x59\x35", 4); int d = (int)((unsigned char*)&g_use->vehicle - (st + 16)); memcpy(c + 12, &d, 4);      // mulsd xmm6, [factor]
        g_gv[GV_VWEAR].ok = GvJump(0x6F5D6D, st, c, 16, 8);
    }
    int pl = g_gv[GV_SPORTH].ok; g_gv[GV_CWEAR].ok = g_gv[GV_EWEAR].ok = g_gv[GV_UFOOD].ok = g_gv[GV_UMEAT].ok = g_gv[GV_UCLOTH].ok = g_gv[GV_UELEC].ok = g_gv[GV_UALCO].ok = pl;
    g_gv[GV_FUEL].ok = 1;
}
