// vehicles.c - vehicle types: list them and change their data (included by values.c, 0.9.2)
// The game reads consumption, speed, engine, load, tank and years of construction straight from the type (vector in the world), everywhere:
// driving, filling stations, purchase and vehicle windows. So the numbers are changed there. The original of every type is kept; what is
// written is always original * factor, a new list from the game (after loading) is noticed by address, number and values.
//   price and material: the list { good, tonnes } of the type; the price in the game is the sum of it
//   wear: no field of its own (the life span only sets the scale), a factor per type read by the stub at exe+0x6F5D6D
#define W_VTYPES 0x128F8           // vector of vehicle types
#define VT_SIZE  0xA0C8
#define VT_TEXT  0x280             // number of the name in the language file
#define VT_KIND  0x2B8
#define VT_WEIGHT 0x86CC
#define VT_LIFE  0x9F4C            // days, 0 = by kind
#define VT_FROM  0x9BA0            // year, day, year, day
#define VT_TO    0x9BA8
#define VT_COST  0x8618            // vector { good, float }
enum { VF_FUEL, VF_TANK, VF_SPEED, VF_POWER, VF_LOAD, VF_N, VF_WEAR = VF_N, VF_COST, VF_ALL };
static const struct { const char* name; int off; float lo, hi; } kVf[VF_ALL] = {
    {"fuel", 0x86DC, 0, 20}, {"tank", 0x86D4, 0.1f, 20}, {"speed", 0x8674, 0.1f, 5}, {"power", 0x86C8, 0.1f, 20}, {"capacity", 0x8654, 0.05f, 20}, {"wear", 0, 0, 20}, {"cost", 0, 0.01f, 100} };
static const char* const kVk[11] = { "none", "road", "road_service", "wagon", "locomotive", "rail_service", "ship", "cabin", "airplane", "container", "helicopter" };
typedef struct { float org[VF_N], set[VF_N], fac[VF_ALL]; int year[2], yset[2]; float *cost, *cset; int ncost; } VType;                // yset 0 = as in the game
static VType* g_vt; static unsigned char* g_vtBase; static int g_nvt, g_vtTouched; static double* g_vtWear;
static int VehList(unsigned char** b)
{
    unsigned char** v = (unsigned char**)(World() + W_VTYPES); if (!rd(v, 16) || !v[0] || v[1] <= v[0] || (v[1] - v[0]) % VT_SIZE) return 0;
    int n = (int)((v[1] - v[0]) / VT_SIZE); if (n > 20000 || !rd(v[0], VT_SIZE) || !rd(v[1] - VT_SIZE, VT_SIZE)) return 0;
    *b = v[0]; return n;
}
static int VehCost(unsigned char* t, unsigned char** b)                // number of entries, 16 bytes each, tonnes at +8
{ unsigned char** v = (unsigned char**)(t + VT_COST); if (!v[0] || v[1] <= v[0] || (v[1] - v[0]) % 16 || v[1] - v[0] > 16 * 64 || !rd(v[0], v[1] - v[0])) return 0; *b = v[0]; return (int)((v[1] - v[0]) / 16); }
static void VehWearTable(void)
{
    if (!g_use) return;
    g_use->vtCount = 0; for (int i = 0; i < g_nvt; ++i) g_vtWear[i] = g_vt[i].fac[VF_WEAR];
    g_use->vtTable = g_vtWear; g_use->vtBase = g_vtBase; g_use->vtCount = g_nvt;
}
static int VehSync(void)                                               // our table fits the list of the game
{
    unsigned char* b; int n = VehList(&b); if (!n) return 0;
    if (b == g_vtBase && n == g_nvt) return 1;
    VType* v = calloc(n, sizeof *v); double* w = malloc(n * sizeof *w); if (!v || !w) { free(v); free(w); return 0; }
    for (int i = 0; i < n; ++i) for (int k = 0; k < VF_ALL; ++k) v[i].fac[k] = 1;
    if (g_use) g_use->vtCount = 0; for (int i = 0; i < g_nvt; ++i) { free(g_vt[i].cost); free(g_vt[i].cset); } free(g_vt); free(g_vtWear);
    g_vt = v; g_vtWear = w; g_vtBase = b; g_nvt = n;
    for (int i = 0; i < n; ++i) { unsigned char* t = b + (size_t)i * VT_SIZE; for (int k = 0; k < VF_N; ++k) v[i].org[k] = v[i].set[k] = *(float*)(t + kVf[k].off); v[i].year[0] = *(int*)(t + VT_FROM); v[i].year[1] = *(int*)(t + VT_TO); }
    VehWearTable(); return 1;
}
static void VehPush(int i)                                             // original * factor -> game
{
    VType* v = &g_vt[i]; unsigned char *t = g_vtBase + (size_t)i * VT_SIZE, *c;
    for (int k = 0; k < VF_N; ++k) {
        float *p = (float*)(t + kVf[k].off), f = v->fac[k] * (k == VF_FUEL ? g_gv[GV_FUEL].val : 1); if (*p != v->set[k]) v->org[k] = *p;      // read again by the game
        *p = v->set[k] = f == 1 ? v->org[k] : v->org[k] * f; }
    for (int k = 0; k < 2; ++k) { int* p = (int*)(t + (k ? VT_TO : VT_FROM)); if (*p != (v->yset[k] ? v->yset[k] : v->year[k])) v->year[k] = *p; }
    if (v->fac[VF_COST] == 1 && !v->cost) return;
    int n = VehCost(t, &c), fresh = !v->cost || n != v->ncost;
    if (fresh) { free(v->cost); free(v->cset); v->cost = malloc(n * 4 + 4); v->cset = malloc(n * 4 + 4); v->ncost = n; if (!v->cost || !v->cset) { free(v->cost); free(v->cset); v->cost = v->cset = 0; return; } }
    for (int k = 0; k < n; ++k) { float* p = (float*)(c + 16 * k + 8); if (fresh || *p != v->cset[k]) v->cost[k] = *p; *p = v->cset[k] = v->fac[VF_COST] == 1 ? v->cost[k] : v->cost[k] * v->fac[VF_COST]; }
}
static void VehYear(int i, int k, int y)                               // k 0 from, 1 to; y 0 = back to the original
{ VType* v = &g_vt[i]; int* p = (int*)(g_vtBase + (size_t)i * VT_SIZE + (k ? VT_TO : VT_FROM)); if (*p != (v->yset[k] ? v->yset[k] : v->year[k])) v->year[k] = *p; v->yset[k] = y; *p = y ? y : v->year[k]; }
static void FuelPush(void) { if (VehSync()) for (int i = 0; i < g_nvt; ++i) VehPush(i); }
static void VehReset(void)                                             // new state of the scripts: everything as in the game
{
    if (!g_vtTouched || !VehSync()) return; g_vtTouched = 0;
    for (int i = 0; i < g_nvt; ++i) { for (int k = 0; k < VF_ALL; ++k) g_vt[i].fac[k] = 1; VehPush(i); VehYear(i, 0, 0); VehYear(i, 1, 0); }
    VehWearTable();
}
// filter: nothing = all, "text" = part of the name, "=text" = exactly this name, or { name =, kind = }
typedef struct { const char* name; int kind; } VFilter;
static VFilter VehFilter(lua_State* s, int a)
{
    VFilter f = { 0, -1 };
    if (lua_type(s, a) == LUA_TSTRING) f.name = lua_tostring(s, a);
    else if (lua_istable(s, a)) {
        lua_getfield(s, a, "name"); f.name = lua_tostring(s, -1); lua_pop(s, 1);           // stays in the table
        lua_getfield(s, a, "kind"); const char* k = lua_tostring(s, -1); if (k) { for (int i = 0; i < 11; ++i) if (!strcmp(k, kVk[i])) f.kind = i; if (f.kind < 0) luaL_error(s, "unknown kind of vehicle '%s'", k); } lua_pop(s, 1);
    } else if (!lua_isnoneornil(s, a)) luaL_error(s, "vehicle type: part of a name or { name =, kind = } expected");
    return f;
}
static int VehIs(const VFilter* f, unsigned char* t)
{ if (f->kind >= 0 && *(int*)(t + VT_KIND) != f->kind) return 0; if (!f->name) return 1; return f->name[0] == '=' ? !strcmp((char*)t, f->name + 1) : strstr((char*)t, f->name) != 0; }
static int l_vehicle_types(lua_State* s)
{
    VFilter f = VehFilter(s, 1); lua_newtable(s); if (!VehSync()) return 1; int out = 0;
    for (int i = 0; i < g_nvt; ++i) {
        unsigned char *t = g_vtBase + (size_t)i * VT_SIZE, *c; if (!t[0] || !VehIs(&f, t)) continue; int kd = *(int*)(t + VT_KIND);
        lua_newtable(s); lua_pushlstring(s, (char*)t, strnlen((char*)t, 0x100)); lua_setfield(s, -2, "name"); lua_pushstring(s, kd >= 0 && kd < 11 ? kVk[kd] : "none"); lua_setfield(s, -2, "kind"); lua_pushinteger(s, *(int*)(t + VT_TEXT)); lua_setfield(s, -2, "text");
        for (int k = 0; k < VF_N; ++k) { lua_pushnumber(s, *(float*)(t + kVf[k].off)); lua_setfield(s, -2, kVf[k].name); }
        lua_pushnumber(s, *(float*)(t + VT_WEIGHT)); lua_setfield(s, -2, "weight"); lua_pushnumber(s, *(float*)(t + VT_LIFE)); lua_setfield(s, -2, "lifespan"); lua_pushnumber(s, g_vt[i].fac[VF_WEAR]); lua_setfield(s, -2, "wear");
        lua_pushinteger(s, *(int*)(t + VT_FROM)); lua_setfield(s, -2, "from"); lua_pushinteger(s, *(int*)(t + VT_TO)); lua_setfield(s, -2, "to");
        lua_newtable(s); int n = VehCost(t, &c); for (int k = 0; k < n; ++k) { const char* r = *(const char**)(c + 16 * k); if (r && rd(r, 16)) { lua_pushnumber(s, *(float*)(c + 16 * k + 8)); lua_setfield(s, -2, r); } } lua_setfield(s, -2, "material");
        lua_rawseti(s, -2, ++out);
    }
    return 1;
}
// vehicle_set(filter, { fuel =, tank =, speed =, power =, capacity =, wear =, cost = (factors), from =, to = (years) }) -> number of types
static int l_vehicle_set(lua_State* s)
{
    VFilter f = VehFilter(s, 1); luaL_checktype(s, 2, LUA_TTABLE); NeedGame(s); float v[VF_ALL]; int y[2];
    for (lua_pushnil(s); lua_next(s, 2); lua_pop(s, 1)) {              // a misspelled field would do nothing without a word
        const char* k = lua_type(s, -2) == LUA_TSTRING ? lua_tostring(s, -2) : "?"; int ok = !strcmp(k, "from") || !strcmp(k, "to"); for (int i = 0; i < VF_ALL; ++i) ok |= !strcmp(k, kVf[i].name);
        if (!ok) return luaL_error(s, "vehicle_set: unknown field '%s'", k); if (!lua_isnumber(s, -1)) return luaL_error(s, "vehicle_set: %s must be a number", k); }
    for (int i = 0; i < VF_ALL; ++i) { lua_getfield(s, 2, kVf[i].name); v[i] = -1; if (!lua_isnil(s, -1)) { float x = (float)lua_tonumber(s, -1); if (!(x >= kVf[i].lo)) x = kVf[i].lo; v[i] = x > kVf[i].hi ? kVf[i].hi : x; } lua_pop(s, 1); }
    for (int i = 0; i < 2; ++i) { lua_getfield(s, 2, i ? "to" : "from"); y[i] = lua_isnil(s, -1) ? -1 : (int)lua_tonumber(s, -1); lua_pop(s, 1); if (y[i] < -1 || y[i] > 9999) return luaL_error(s, "vehicle_set: year 0 to 9999"); }
    int n = 0; if (!VehSync()) { lua_pushinteger(s, 0); return 1; }
    for (int i = 0; i < g_nvt; ++i) {
        unsigned char* t = g_vtBase + (size_t)i * VT_SIZE; if (!t[0] || !VehIs(&f, t)) continue; ++n;
        for (int k = 0; k < VF_ALL; ++k) if (v[k] >= 0) g_vt[i].fac[k] = v[k];
        VehPush(i); for (int k = 0; k < 2; ++k) if (y[k] >= 0) VehYear(i, k, y[k]); }
    if (n) { g_vtTouched = 1; VehWearTable(); } lua_pushinteger(s, n); return 1;
}
