// calendar.c - longer calendar days (included by part_b.c, 0.15.0)
// calendar_stretch(3.6): a day of the calendar takes 3.6 times as long. Only the date goes slower; walking, driving, building, production keep their pace.
// The clock of the day grows in one place only (exe+0x35370D, C3D_TIMER::PowerTime through the import table). That call goes through CalPower here.
// What the game does once per day of the calendar would then be too rare compared with everything that runs on game time, so it is kept at its pace:
//   exe+0x4FC5A0 pollution of homes and its decay, 0x4DFAD0 loans, 0x4F39D0 notices and offers: called in between, one run per 60 units of game time
//   exe+0x432F20 growth of the fields (call at 0x432A76): growth x factor; decay in the cold stays as it is
//   exe+0x3527F0 sky (call at 0x32C1F0): day, night and rain follow days of the old length, so a night does not take 3.6 times as long
// Another plugin that changes the calendar has priority: with daynight.dll loaded, with the place already changed or with a clock that does not run as in
// the game (measured in part_a.c before anything is touched), nothing is patched. If the clock later deviates from what is set here, this lets go.
#define CAL_IAT 0x8B1030u
static double g_calWant = 1; static int g_calState;                    // 0 not decided yet, 1 ours, 2 another plugin or not possible
static double g_calAcc; static int g_calPassDay, g_calSkyDay = -1, g_calPatched;
static float (*g_calSlot)(void*, float, char, char);
static void (*g_calSky)(unsigned char*, char); static void (*g_calField)(unsigned char*, float);

static int CalDue(double* acc, int* last, int day, double dt)           // how many runs of the daily work are due (the game does one itself at each change of the date)
{
    int n = 0; if (day != *last) { if (day == *last + 1) *acc -= 60; else *acc = 0; *last = day; }
    *acc += dt; if (*acc < -120) *acc = -120;
    while (*acc >= 60 && n < 3) { *acc -= 60; ++n; }
    if (*acc > 120) *acc = 120;
    return n;
}
static void CalSkyDay(int year, int day, float clock, double s, int* last, int* fday, float* fclock)      // day and clock for the sky: same cycle of 13, near the real date (winter, rainy season)
{
    double b = ((year * 365.0 + day) * 60.0 + clock) * s / 60; long long n = (long long)b; int want = (int)(n % 13), have = day % 13, d = day + want - have;
    if (want - have > 6) d -= 13; else if (want - have < -6) d += 13;
    if (d < 0) d += 13; if (d > 364) d -= 13;
    *fday = d; *fclock = (float)((b - n) * 60);
    int k = (int)(n % 1000003); if (*last != k) { if (*last >= 0) *fclock = 0; *last = k; } else if (*fclock == 0) *fclock = 0.0001f;    // the game rolls the weather when the clock is exactly 0
}
#ifndef CAL_TEST
static float CalPower(void* t, float p, char a, char b)
{
    float dt = ((float (*)(void*, float, char, char))*(void**)(g_exe + CAL_IAT))(t, p, a, b);
    if (g_calState != 1 || g_dayLen <= 1) return dt;
    unsigned char* w = World(); int n = CalDue(&g_calAcc, &g_calPassDay, Today(), dt);
    while (n-- > 0) { ((void (*)(void*))(g_exe + 0x4FC5A0))(w); ((void (*)(void*))(g_exe + 0x4DFAD0))(w); ((void (*)(void*))(g_exe + 0x4F39D0))(w); }
    return (float)(dt / g_dayLen);
}
static void CalSky(unsigned char* w, char init)
{
    if (g_calState != 1 || g_dayLen <= 1 || init || w[0x10C0]) { g_calSky(w, init); return; }
    int day = *(int*)(w + W_DAY), fd; float clock = *(float*)(w + 0x5C4), fc;
    CalSkyDay(*(int*)(w + W_YEAR), day, clock, g_dayLen, &g_calSkyDay, &fd, &fc);
    *(int*)(w + W_DAY) = fd; *(float*)(w + 0x5C4) = fc; g_calSky(w, init); *(int*)(w + W_DAY) = day; *(float*)(w + 0x5C4) = clock;
}
static void CalField(unsigned char* w, float grow) { g_calField(w, g_calState == 1 && grow > 0 ? (float)(grow * g_dayLen) : grow); }
static int CalCall(unsigned rva, unsigned target, unsigned char* stub, void* fn)      // turns "call target" into a call of fn
{
    unsigned char c[5] = { 0xE8 }, j[12] = { 0x48, 0xB8 }; int d = (int)target - (int)(rva + 5); memcpy(c + 1, &d, 4);
    if (!GvSig(rva, c, 5)) return 0;
    memcpy(j + 2, &fn, 8); j[10] = 0xFF; j[11] = 0xE0; memcpy(stub, j, 12);                                  // mov rax, fn; jmp rax
    long long k = stub - (g_exe + rva + 5); d = (int)k; if (k != d) return 0; return MedPoke(g_exe + rva + 1, &d, 4);
}
static int CalPatch(void)
{
    static const unsigned char sig[6] = { 0xFF, 0x15, 0x1D, 0xD9, 0x55, 0x00 }, add[8] = { 0xF3, 0x0F, 0x58, 0x85, 0xC4, 0x05, 0x00, 0x00 };
    if (g_calPatched) return g_calPatched > 0;
    g_calPatched = -1; DWORD old;
    if (!GvSig(0x35370D, sig, 6) || !GvSig(0x353713, add, 8)) { LOG("calendar: the place is not as in the game - days keep their length"); return 0; }
    // the daily work is called at these places of the game; if they fit, the functions do as well
    static const struct { unsigned at, fn; } d[3] = { { 0x353763, 0x4FC5A0 }, { 0x353947, 0x4DFAD0 }, { 0x353CB8, 0x4F39D0 } };
    for (int i = 0; i < 3; ++i) { unsigned char c[5] = { 0xE8 }; int k = (int)d[i].fn - (int)(d[i].at + 5); memcpy(c + 1, &k, 4); if (!GvSig(d[i].at, c, 5)) { LOG("calendar: daily work not found - days keep their length"); return 0; } }
    unsigned char* m = (unsigned char*)H->allocNear(g_exe + 0x353000, 64); if (!m || !VirtualProtect(m, 64, PAGE_EXECUTE_READWRITE, &old)) return 0;
    void* f = (void*)CalPower; memcpy(m, &f, 8); long long k = m - (g_exe + 0x353713); int k4 = (int)k; if (k != k4) return 0;
    g_calSky = (void*)(g_exe + 0x3527F0); g_calField = (void*)(g_exe + 0x432F20);
    int a = CalCall(0x432A76, 0x432F20, m + 32, (void*)CalField); if (!a) { LOG("calendar: fields not found - days keep their length"); return 0; }
    int s = CalCall(0x32C1F0, 0x3527F0, m + 16, (void*)CalSky); if (!s) LOG("calendar: sky not found - nights take longer as well");
    if (!MedPoke(g_exe + 0x35370F, &k4, 4)) return 0;
    g_calPatched = 1; return 1;
}
static void CalSet(double x) { g_dayLen = x; g_calAcc = 0; g_calPassDay = Today(); g_calSkyDay = -1; g_calSum = g_dtSum = g_calPrev = 0; g_calN = 0; g_dayLenNew = 1; }
// after the length of the days has been read from the clock (part_a.c)
static void CalDecide(void)
{
    if (g_calState == 1) { if (g_dayLen > g_calWant * 1.02 || g_dayLen < g_calWant * 0.98) { g_calState = 2; g_dayKnown = 0; LOG("calendar: another plugin changes it as well - it keeps the calendar"); } return; }
    if (g_calState || g_calWant <= 1) return;
    if (GetModuleHandleA("daynight.dll") || g_dayLen != 1) { g_calState = 2; LOG("calendar: another plugin is in charge of it (days %.2f times as long)", g_dayLen); return; }
    if (!CalPatch()) { g_calState = 2; return; }
    g_calState = 1; CalSet(g_calWant);
}
// calendar_stretch(x) -> true: ours (or will be in a second), false: another plugin decides. Without a value: what is set, and who decides
static int l_calendar_stretch(lua_State* s)
{
    if (lua_isnoneornil(s, 1)) { lua_pushnumber(s, g_calWant); lua_pushstring(s, g_calState == 1 ? "lua" : g_calState == 2 ? "other" : "undecided"); return 2; }
    double x = luaL_checknumber(s, 1); if (!(x >= 1)) x = 1; if (x > 100) x = 100;
    if (x != g_calWant) { g_calWant = x; if (g_calState == 1) CalSet(x); else if (!g_calState && g_dayKnown) CalDecide(); }
    lua_pushboolean(s, g_calState != 2); return 1;
}
static void CalReset(void) { g_calWant = 1; g_calState = 0; g_dayLen = 1; g_calSkyDay = -1; }      // new world, scripts loaded again: read the clock of the game first
#endif
