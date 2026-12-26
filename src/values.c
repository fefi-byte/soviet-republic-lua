// values.c - what citizens, buildings and vehicles use up and how fast things wear out (included by part_b.c, 0.9.2)
// All of it are factors for game_value, 1 = as in the game.
//   clothes_wear, electronics_wear         loss per round of a citizen in the daily plan (exe+0x878270)
//   food_use, meat_use, clothes_use, electronics_use, alcohol_use   amounts on the shopping list of a citizen; what it does to the citizen stays the same
//   home_electricity, home_water           residents at home (exe+0x1D5FC0, 0x1D5F20 radio and television, 0x1A8BD0)
//   building_electricity                   lighting and staff of all other buildings (exe+0x1D5C30); electricity of a production is an input like any other
//   heating                                heat used by heated buildings (exe+0x4AE620): demand and flow are divided by the same 60, the temperature stays
//   vehicle_wear                           loss of remaining life of vehicles (exe+0x6F5C20)
//   fuel_use                               consumption per second, a field of the vehicle type, so that windows and range show it too
//   construction_speed                     work done on building sites (exe+0x1719A0): work = time * (people + machines) / workdays, at 0x173513 for buildings,
//                                          0x171FE5 for roads and tracks built by vehicles, 0x173696 for sites paid with money; the material follows the progress
//   aging, birth_rate, life_expectancy, escape    round of a citizen: exe+0x8765B3, 0x8763A7, 0x865AF0, 0x876717
static struct { float homeA, homeB, water, build, heat, age, birth, life[3], esc, hundred, site, pad; double vehicle; unsigned char* vtBase; unsigned long long vtCount; double* vtTable; } *g_use;             // near the exe, read by the game's code
#include "vehicles.c"
static void UsePush(int i)
{
    float v = g_gv[i].val;
    if (i == GV_FUEL) { FuelPush(); return; }
    if (!g_use) return;
    if (i == GV_HOMEEL) { g_use->homeA = *(float*)(g_exe + 0x951048) * v; g_use->homeB = *(float*)(g_exe + 0x951040) * v; }
    else if (i == GV_HOMEWA) g_use->water = *(float*)(g_exe + 0x95105C) * v;
    else if (i == GV_BUILDEL) g_use->build = *(float*)(g_exe + 0x951048) * v;
    else if (i == GV_HEATING) g_use->heat = *(float*)(g_exe + 0x952064) / v;
    else if (i == GV_VWEAR) g_use->vehicle = v;
    else if (i == GV_AGING) g_use->age = *(float*)(g_exe + 0x951238) * v;
    else if (i == GV_BIRTH) g_use->birth = *(float*)(g_exe + 0x9513CC) * v;
    else if (i == GV_LIFE) { g_use->life[0] = *(float*)(g_exe + 0x951FB8) * v; g_use->life[1] = *(float*)(g_exe + 0x951F54) * v; g_use->life[2] = *(float*)(g_exe + 0x951F8C) * v; }
    else if (i == GV_ESCAPE) g_use->esc = v;
    else if (i == GV_SITE) g_use->site = v;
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
    unsigned char* m = (unsigned char*)H->allocNear(g_exe + 0x450000, 1024); DWORD old; if (!m || !VirtualProtect(m, 1024, PAGE_EXECUTE_READWRITE, &old)) return;
    g_use = (void*)m; g_use->hundred = 100; g_use->vtCount = 0; for (int i = GV_CWEAR; i < GV_N; ++i) UsePush(i);
    if (DispIs(0x1D606F, "\xF3\x0F\x59\x1D", 4, 0x951048) && DispIs(0x1D6082, "\xF3\x0F\x59\x2D", 4, 0x951040) && DispIs(0x1D5F20, "\xF3\x0F\x59\x1D", 4, 0x951040))
        g_gv[GV_HOMEEL].ok = GvDisp(0x1D6073, &g_use->homeA) && GvDisp(0x1D6086, &g_use->homeB) && GvDisp(0x1D5F24, &g_use->homeB);
    if (DispIs(0x1A8CCD, "\xF3\x0F\x59\x15", 4, 0x95105C)) g_gv[GV_HOMEWA].ok = GvDisp(0x1A8CD1, &g_use->water);
    if (DispIs(0x1D5CF0, "\xF3\x44\x0F\x10\x1D", 5, 0x951048)) g_gv[GV_BUILDEL].ok = GvDisp(0x1D5CF5, &g_use->build);
    if (DispIs(0x4AE732, "\xF3\x0F\x5E\x15", 4, 0x952064) && DispIs(0x4AE754, "\xF3\x0F\x5E\x05", 4, 0x952064)) g_gv[GV_HEATING].ok = GvDisp(0x4AE736, &g_use->heat) && GvDisp(0x4AE758, &g_use->heat);
    static const unsigned char sV[8] = { 0xF2,0x0F,0x58,0xB3,0xA8,0x1B,0x00,0x00 };                 // addsd xmm6, [rbx+1BA8h]: wear of this step
    if (GvSig(0x6F5D6D, sV, 8)) {
        unsigned char *st = m + 256, c[96]; int k = 0, d;               // rax, rcx, rdx are free here
        #define UB(...) do { const unsigned char _b[] = { __VA_ARGS__ }; memcpy(c + k, _b, sizeof _b); k += sizeof _b; } while (0)
        #define UR(p) do { d = (int)((unsigned char*)(p) - (st + k + 4)); memcpy(c + k, &d, 4); k += 4; } while (0)
        memcpy(c, sV, 8); k = 8; UB(0xF2,0x0F,0x59,0x35); UR(&g_use->vehicle);                      // mulsd xmm6, [factor for all]
        UB(0x48,0x8B,0x83,0x48,0x17,0x00,0x00, 0x48,0x2B,0x05); UR(&g_use->vtBase);                  // mov rax, [rbx+1748h]; sub rax, [first type]
        UB(0x31,0xD2, 0xB9,0xC8,0xA0,0x00,0x00, 0x48,0xF7,0xF1, 0x48,0x3B,0x05); UR(&g_use->vtCount); // xor edx, edx; mov ecx, 0A0C8h; div rcx; cmp rax, [number]
        UB(0x73,0x0C, 0x48,0x8B,0x0D); UR(&g_use->vtTable); UB(0xF2,0x0F,0x59,0x34,0xC1);            // jae +12; mov rcx, [table]; mulsd xmm6, [rcx+rax*8]
        g_gv[GV_VWEAR].ok = GvJump(0x6F5D6D, st, c, k, 8);
    }
    if (DispIs(0x8765B3, "\xF3\x0F\x58\x05", 4, 0x951238)) g_gv[GV_AGING].ok = GvDisp(0x8765B7, &g_use->age);
    if (DispIs(0x8763A7, "\xF3\x0F\x59\x35", 4, 0x9513CC)) g_gv[GV_BIRTH].ok = GvDisp(0x8763AB, &g_use->birth);
    if (DispIs(0x865AF0, "\xF3\x0F\x10\x05", 4, 0x951FB8) && DispIs(0x865B11, "\xF3\x0F\x59\x0D", 4, 0x951F54) && DispIs(0x865B20, "\xF3\x0F\x59\x05", 4, 0x951F8C))
        g_gv[GV_LIFE].ok = GvDisp(0x865AF4, &g_use->life[0]) && GvDisp(0x865B15, &g_use->life[1]) && GvDisp(0x865B24, &g_use->life[2]);
    if (DispIs(0x876717, "\xF3\x0F\x59\x05", 4, 0x952160)) {                                       // xmm0 = chance to stay in %; away from 100 by the factor
        unsigned char *st = m + 384, c[64]; int k = 0, d;
        UB(0xF3,0x0F,0x59,0x05); UR(&g_use->hundred); UB(0xF3,0x0F,0x5C,0x05); UR(&g_use->hundred); UB(0xF3,0x0F,0x59,0x05); UR(&g_use->esc); UB(0xF3,0x0F,0x58,0x05); UR(&g_use->hundred);
        g_gv[GV_ESCAPE].ok = GvJump(0x876717, st, c, k, 8);
    }
    static const struct { unsigned at; unsigned char op, fac; } site[3] = { { 0x173513, 0xE6, 0x25 }, { 0x171FE5, 0xD6, 0x15 }, { 0x173696, 0xC6, 0x05 } };       // mulss xmm12 / xmm10 / xmm8, xmm6
    int ns = 0; for (int i = 0; i < 3; ++i) { unsigned char q[5] = { 0xF3,0x44,0x0F,0x59, site[i].op }; ns += GvSig(site[i].at, q, 5) != 0; }
    if (ns == 3) { g_gv[GV_SITE].ok = 1; for (int i = 0; i < 3; ++i) {
        unsigned char *st = m + 512 + 64 * i, c[64]; int k = 0, d;
        UB(0xF3,0x44,0x0F,0x59,site[i].op, 0xF3,0x44,0x0F,0x59,site[i].fac); UR(&g_use->site);
        g_gv[GV_SITE].ok &= GvJump(site[i].at, st, c, k, 5); } }
    int pl = g_gv[GV_SPORTH].ok; g_gv[GV_CWEAR].ok = g_gv[GV_EWEAR].ok = g_gv[GV_UFOOD].ok = g_gv[GV_UMEAT].ok = g_gv[GV_UCLOTH].ok = g_gv[GV_UELEC].ok = g_gv[GV_UALCO].ok = pl;
    g_gv[GV_FUEL].ok = 1;
}
