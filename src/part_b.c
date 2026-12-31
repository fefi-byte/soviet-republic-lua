#include <stddef.h>

// ---------------------------------------------------------------- Lua: output capture, time limit
static char* g_out; static size_t g_outLen, g_outCap;
static void Out(const char* s, size_t n)
{
    if (!g_out) return;
    if (g_outLen + n + 1 > g_outCap) { size_t c = (g_outCap + n + 1) * 2; char* p = realloc(g_out, c); if (!p) return; g_out = p; g_outCap = c; }
    memcpy(g_out + g_outLen, s, n); g_outLen += n; g_out[g_outLen] = 0;
}
static void OutS(const char* s) { Out(s, strlen(s)); }
static int l_print(lua_State* s)
{
    int n = lua_gettop(s); char line[2048]; size_t len = 0; line[0] = 0;
    for (int i = 1; i <= n; ++i) {
        size_t l; const char* t = luaL_tolstring(s, i, &l);
        if (i > 1 && len < sizeof line - 1) line[len++] = '\t';
        size_t c = l < sizeof line - 1 - len ? l : sizeof line - 1 - len; memcpy(line + len, t, c); len += c; line[len] = 0;
        lua_pop(s, 1);
    }
    if (g_out) { Out(line, len); Out("\n", 1); } else LOG("%s", line);
    return 0;
}
#include "sandbox.c"
static int Call(lua_State* s, int nargs, int nres, const char* what)
{
    int r = TimedCall(s, nargs, nres);
    if (r != LUA_OK) {
        const char* e = lua_tostring(s, -1); if (!e) e = "?";
        LOG("error in %s: %s", what, e);
        if (g_out) { OutS("error: "); OutS(e); OutS("\n"); }
        lua_pop(s, 1);
    }
    return r == LUA_OK;
}
// all Lua runs in the tick since 0.9.1; stays as a safety net for functions that change the game
static void NeedGame(lua_State* s) { if (!g_onGame) luaL_error(s, "only possible in the game tick"); }

// ---------------------------------------------------------------- Lua: buildings
#define MT_B "wrsr.building"
static void PushB(lua_State* s, unsigned char* b)
{
    if (!b) { lua_pushnil(s); return; }
    unsigned char** u = (unsigned char**)lua_newuserdatauv(s, sizeof(void*), 0); *u = b;
    luaL_setmetatable(s, MT_B);
}
static unsigned char* ToB(lua_State* s, int i)
{
    unsigned char** u = (unsigned char**)luaL_checkudata(s, i, MT_B);
    if (!IsBuilding(*u)) luaL_error(s, "building no longer exists");
    return *u;
}
static void PushBData(lua_State* s, unsigned char* b)   // building_data[key], created on demand
{
    char key[128]; Key(b, key, sizeof key);
    lua_getglobal(s, "building_data");
    if (!lua_istable(s, -1)) { lua_pop(s, 1); lua_newtable(s); lua_pushvalue(s, -1); lua_setglobal(s, "building_data"); }
    if (lua_getfield(s, -1, key) != LUA_TTABLE) { lua_pop(s, 1); lua_newtable(s); lua_pushvalue(s, -1); lua_setfield(s, -3, key); }
    lua_remove(s, -2);
}
static int StorageTableFn(unsigned char* p, unsigned char* st, void* u)
{
    lua_State* s = (lua_State*)u; (void)st; const char* nm = *(char**)p;
    lua_getfield(s, -1, nm); double have = lua_tonumber(s, -1); lua_pop(s, 1);
    lua_pushnumber(s, have + *(float*)(p + 8)); lua_setfield(s, -2, nm);
    return 0;
}
// ---------------------------------------------------------------- 0.5.10: buildings joined by factory connections
// Building +0xA10: connections (0x60 each): +0 kind (3 = factory connection), +0x28 link. Link: +0x20/+0x28 end nodes, +0x141 finished,
// +0x1BC one-way (0 both, 1 from +0x20 to +0x28, 2 reverse). Node +0x70: list of buildings. Like exe+0x446DF0 (input), read-only and
// without its shared cache in the world. Taking works as in factories (exe+0x1B3070): not from import storages (+0x84) of the neighbour.
static int Connected(unsigned char* b, unsigned char** out, int max)
{
    unsigned char** cv = (unsigned char**)(b + 0xA10); int n = 0;
    if (!rd(cv, 16) || !cv[0] || cv[1] <= cv[0] || cv[1] - cv[0] > 0x60 * 128 || !rd(cv[0], cv[1] - cv[0])) return 0;
    for (unsigned char* c = cv[0]; c + 0x60 <= cv[1] && n < max; c += 0x60) {
        unsigned char* e = *(unsigned char**)(c + 0x28); if (*(int*)c != 3 || !e || !rd(e, 0x1C0) || !e[0x141]) continue;
        unsigned char* k[2] = { *(unsigned char**)(e + 0x20), *(unsigned char**)(e + 0x28) }, *g[2] = { 0, 0 };
        for (int i = 0; i < 2; ++i) {
            if (!k[i] || !rd(k[i] + 0x70, 16)) continue;
            unsigned char*** v = (unsigned char***)(k[i] + 0x70); if (v[0] && v[1] > v[0] && rd(v[0], 8)) g[i] = v[0][0];
        }
        if (!g[0] || !g[1] || g[0] == g[1]) continue;
        int wir = g[0] == b ? 0 : g[1] == b ? 1 : -1, oneway = *(int*)(e + 0x1BC); if (wir < 0) continue;
        if ((oneway == 1 && wir == 0) || (oneway == 2 && wir == 1)) continue;          // one-way, leading away from us
        unsigned char* a = g[1 - wir]; if (!IsBuilding(a) || UnderConstruction(a)) continue;
        int da = 0; for (int i = 0; i < n; ++i) if (out[i] == a) da = 1;
        if (!da) out[n++] = a;
    }
    return n;
}
static int SumOutFn(unsigned char* p, unsigned char* st, void* u) { return st[0x84] ? 0 : SumFn(p, st, u); }
static int TableOutFn(unsigned char* p, unsigned char* st, void* u) { return st[0x84] ? 0 : StorageTableFn(p, st, u); }
static int TakeOutFn(unsigned char* p, unsigned char* st, void* u) { return st[0x84] ? 0 : TakeFn(p, st, u); }
// take_connected(b, { fabric = 2 }) -> { fabric = amount really taken }: in turn from the connected buildings, at most what is there
static int l_take_connected_(lua_State* s)
{
    NeedGame(s); unsigned char* b = ToB(s, 1); luaL_checktype(s, 2, LUA_TTABLE);
    lua_settop(s, 2); unsigned char* g[32]; int n = Connected(b, g, 32);
    lua_newtable(s); lua_pushnil(s);
    while (lua_next(s, 2)) {
        unsigned char* rec = lua_type(s, -2) == LUA_TSTRING ? Resource(lua_tostring(s, -2)) : 0; double will = lua_tonumber(s, -1), gotten = 0;
        for (int i = 0; rec && i < n && will - gotten > 1e-7; ++i) {
            Amt da = { rec, 0, 0 }; ForSlots(g[i], SumOutFn, &da); double t = will - gotten < da.sum ? will - gotten : da.sum;
            if (t <= 0) continue;
            Amt a = { rec, t, 0 }; ForSlots(g[i], TakeOutFn, &a); gotten += t;
        }
        lua_pop(s, 1); lua_pushvalue(s, -1); lua_pushnumber(s, gotten); lua_settable(s, 3);
    }
    return 1;
}
static int l_take_connected(lua_State* s) { RdFlush(); int r = l_take_connected_(s); RdFlush(); return r; }

static void PushRecipe(lua_State* s, unsigned char* t, int off)
{
    lua_newtable(s); unsigned char** v = (unsigned char**)(t + off);
    if (rd(v, 16) && v[0] && v[1] >= v[0] && v[1] - v[0] <= 16 * 64)
        for (unsigned char* p = v[0]; p < v[1]; p += 16) { unsigned char* rec = *(unsigned char**)p; if (rd(rec, 32)) { lua_pushnumber(s, *(float*)(p + 8)); lua_setfield(s, -2, (char*)rec); } }
}
static int b_index(lua_State* s)
{
    unsigned char* b = ToB(s, 1); const char* k = luaL_checkstring(s, 2); unsigned char* t = TypeOf(b);
    if (!strcmp(k, "type")) lua_pushstring(s, TName(t));
    else if (!strcmp(k, "kind")) lua_pushinteger(s, Kind(t));
    else if (!strcmp(k, "under_construction")) lua_pushboolean(s, UnderConstruction(b));
    else if (!strcmp(k, "display")) { wchar_t w[64]; char u[192]; scr_display_name(b, w, 64); w[63] = 0; u[0] = 0; WideCharToMultiByte(CP_UTF8, 0, w, -1, u, sizeof u, 0, 0); lua_pushstring(s, u[0] ? u : ""); }   // 0.5.1: Anzeigename
    else if (!strcmp(k, "name")) { char nm[200]; BName(b, nm, sizeof nm); lua_pushstring(s, nm); }
    else if (!strcmp(k, "key")) { char key[128]; Key(b, key, sizeof key); lua_pushstring(s, key); }
    else if (!strcmp(k, "productivity")) lua_pushnumber(s, *(float*)(b + B_RATE));
    else if (!strcmp(k, "efficiency")) lua_pushnumber(s, *(float*)(b + B_EFFAVG));
    else if (!strcmp(k, "worker_limit")) lua_pushinteger(s, *(int*)(b + B_WLIMIT));
    else if (!strcmp(k, "area") || !strcmp(k, "area_key")) {         // 0.16.0: city/area the building belongs to
        unsigned char* p = AreaOf(b); char nm[384]; if (!p) lua_pushnil(s); else { if (k[4]) AreaKey(p, nm, sizeof nm); else AreaName(p, nm, sizeof nm); lua_pushstring(s, nm); } }
    else if (!strcmp(k, "demolished")) lua_pushboolean(s, rd(b + 0xEA8, 1) && *(b + 0xEA8));        // 0.14.3: from the order on, while it still stands
    else if (!strcmp(k, "professional_limit")) lua_pushinteger(s, *(int*)(b + B_WLIMIT + 4));       // 0.14.3
    else if (!strcmp(k, "workers_needed")) lua_pushinteger(s, rd(t + T_WORKERS, 4) ? *(int*)(t + T_WORKERS) : 0);
    else if (!strcmp(k, "professionals_needed")) lua_pushinteger(s, rd(t + T_PROFS, 4) ? *(int*)(t + T_PROFS) : 0);
    else if (!strcmp(k, "workers")) { int n; AvgEducation(b, &n); lua_pushinteger(s, n); }
    else if (!strcmp(k, "education")) { int n; lua_pushnumber(s, AvgEducation(b, &n)); }
    else if (!strcmp(k, "building_wear")) lua_pushnumber(s, rd(b + B_WEAR, 8) ? *(double*)(b + B_WEAR) : 0);
    else if (!strcmp(k, "machine_wear")) {
        float life = rd(t + T_MACHLIFE, 4) ? *(float*)(t + T_MACHLIFE) : 0; double rest = *(double*)(b + B_MACHINE);
        double v = life > 0 ? 1.0 - rest / (life * 0.85) : 0; if (v < 0) v = 0; if (v > 1) v = 1; lua_pushnumber(s, v);
    }
    else if (!strcmp(k, "machine_life")) lua_pushnumber(s, *(double*)(b + B_MACHINE));
    else if (!strcmp(k, "border")) { int v = rd(b + B_BORDER, 4) ? *(int*)(b + B_BORDER) : 0; lua_pushstring(s, v == 3 ? "west" : v == 4 ? "east" : ""); }
    else if (!strcmp(k, "x") || !strcmp(k, "z")) { float x = 0, z = 0; Pos(b, &x, &z); lua_pushnumber(s, k[0] == 'x' ? x : z); }
    else if (!strcmp(k, "data")) PushBData(s, b);
    else if (!strcmp(k, "storage")) { lua_newtable(s); ForSlots(b, StorageTableFn, s); }
    else if (!strcmp(k, "connected")) { unsigned char* g[32]; int n = Connected(b, g, 32); lua_newtable(s); for (int i = 0; i < n; ++i) { PushB(s, g[i]); lua_rawseti(s, -2, i + 1); } }   // 0.5.10
    else if (!strcmp(k, "connected_storage")) { unsigned char* g[32]; int n = Connected(b, g, 32); lua_newtable(s); for (int i = 0; i < n; ++i) ForSlots(g[i], TableOutFn, s); }
    else if (!strcmp(k, "work_area")) lua_pushinteger(s, rd(b + 0xFC8, 4) ? *(int*)(b + 0xFC8) : 0);
    else if (!strcmp(k, "living_quality")) lua_pushnumber(s, rd(b + 0xEB4, 4) ? *(float*)(b + 0xEB4) : 0);   // 0.5.4: Wohnwert
    else if (!strcmp(k, "living_quality_base")) lua_pushnumber(s, rd(t + 0x890, 4) ? *(float*)(t + 0x890) : 0);   // 0.5.1: work area of an office (m)
    else if (!strcmp(k, "storages")) {   // 0.4.4: single storages, with capacity
        lua_newtable(s); unsigned char** sv = (unsigned char**)(b + B_STORAGES); int i = 0;
        if (rd(sv, 24) && sv[0] && sv[1] > sv[0] && sv[1] - sv[0] <= ST_STRIDE * 64)
            for (unsigned char* st = sv[0]; st < sv[1]; st += ST_STRIDE) {
                unsigned char** v = (unsigned char**)st;
                if (!rd(st, ST_STRIDE)) continue;
                lua_newtable(s);
                lua_pushnumber(s, *(float*)(st + ST_CAP)); lua_setfield(s, -2, "capacity");
                lua_newtable(s); double used = 0;
                if (v[0] && v[1] >= v[0] && v[1] - v[0] <= 16 * 400 && rd(v[0], v[1] - v[0]))
                    for (unsigned char* q = v[0]; q < v[1]; q += 16) {
                        unsigned char* rec = *(unsigned char**)q; if (!rd(rec, 32)) continue;
                        float f = *(float*)(q + 8); used += f;
                        lua_getfield(s, -1, (char*)rec); double h = lua_tonumber(s, -1); lua_pop(s, 1);
                        lua_pushnumber(s, h + f); lua_setfield(s, -2, (char*)rec);
                    }
                lua_setfield(s, -2, "goods");
                lua_pushnumber(s, used); lua_setfield(s, -2, "used");
                lua_rawseti(s, -2, ++i);
            }
    }
    else if (!strcmp(k, "output")) PushRecipe(s, t, T_PROD);
    else if (!strcmp(k, "input")) PushRecipe(s, t, T_CONS);
    else lua_pushnil(s);
    return 1;
}
static int b_tostring(lua_State* s)
{
    unsigned char** u = (unsigned char**)luaL_checkudata(s, 1, MT_B);
    if (!IsBuilding(*u)) { lua_pushstring(s, "building (demolished)"); return 1; }
    char nm[200]; BName(*u, nm, sizeof nm); lua_pushfstring(s, "building \"%s\" (%s)", nm, TName(TypeOf(*u))); return 1;
}
static int b_eq(lua_State* s) { lua_pushboolean(s, *(void**)lua_touserdata(s, 1) == *(void**)lua_touserdata(s, 2)); return 1; }
// buildings{ type=, kind=, resource= (produces), name=, border= }  ->  array
static int l_buildings(lua_State* s)
{
    const char* type = 0, *res = 0, *name = 0, *border = 0, *area = 0; int kind = -1;
    if (lua_istable(s, 1)) {
        lua_getfield(s, 1, "type"); type = lua_tostring(s, -1); lua_getfield(s, 1, "resource"); res = lua_tostring(s, -1);
        lua_getfield(s, 1, "name"); name = lua_tostring(s, -1); lua_getfield(s, 1, "border"); border = lua_tostring(s, -1);
        lua_getfield(s, 1, "area"); area = lua_tostring(s, -1);
        lua_getfield(s, 1, "kind"); kind = lua_isnumber(s, -1) ? (int)lua_tointeger(s, -1) : -1;
    }
    int bd = border ? (!_stricmp(border, "west") ? 3 : 4) : 0;
    unsigned char* rec = res ? Resource(res) : 0;
    unsigned char** b; int n = Buildings(&b), k = 0;
    lua_newtable(s);
    for (int i = 0; i < n; ++i) {
        unsigned char* t = TypeOf(b[i]); if (!t) continue;
        if (kind >= 0 && Kind(t) != kind) continue;
        if (type && !TypeIs(t, type)) continue;
        if (res && (!rec || !ListHas(t, T_PROD, rec))) continue;
        if (bd && (!rd(b[i] + B_BORDER, 4) || *(int*)(b[i] + B_BORDER) != bd)) continue;
        if (name) { char nm[200]; BName(b[i], nm, sizeof nm); if (strcmp(nm, name)) continue; }
        if (area && !InArea(b[i], area)) continue;
        PushB(s, b[i]); lua_rawseti(s, -2, ++k);
    }
    return 1;
}
static int l_building(lua_State* s)   // building("Building 279") or building("type@x,z") -> first match
{
    const char* nm = luaL_checkstring(s, 1); unsigned char** b; int n = Buildings(&b); int byKey = strchr(nm, '@') != 0;
    for (int i = 0; i < n; ++i) { char x[200]; if (byKey) Key(b[i], x, sizeof x); else BName(b[i], x, sizeof x); if (!strcmp(x, nm)) { PushB(s, b[i]); return 1; } }
    lua_pushnil(s); return 1;
}
// take(b, {plants = 2, chemicals = 0.1}) -> true and taken, or false and nothing taken
// ---- 0.5.1: services (vehicle jobs, code in scrubber.c of W&R++)
extern int svc_register(const char* suffix); extern int svc_job(unsigned char* office, unsigned char* target, const char** res, const float* amt, int n, int workers, const char** why);
extern int svc_state(int id, float* delivered, unsigned char** office, unsigned char** target); extern int svc_is_office(unsigned char* b); extern int svc_running(unsigned char* office);
extern void svc_tick(void* world);
extern int svc_dump(unsigned char* off, char* out, int cap);
static int l_service_debug(lua_State* s) { static char buf[8192]; svc_dump(ToB(s, 1), buf, sizeof buf); lua_pushstring(s, buf); return 1; }
// building_tag(b, "name", true|false) -> true; building_tag(b, "name") -> markiert?   (0.5.2)
static int l_building_tag(lua_State* s)
{
    unsigned char* b = ToB(s, 1); const char* nm = luaL_checkstring(s, 2);
    if (lua_isnoneornil(s, 3)) { unsigned bit = TagBit(nm, 0); EnterCriticalSection(&g_L); int on = bit && (BTags(b) & bit); LeaveCriticalSection(&g_L); lua_pushboolean(s, on); return 1; }
    int on = lua_toboolean(s, 3); unsigned bit = TagBit(nm, 1);
    if (!bit) return luaL_error(s, "building_tag: too many tag names (32)");
    EnterCriticalSection(&g_L);
    TagEnt* e = TagSlot(b, on); int changed = 0;
    if (e) { unsigned m = on ? (e->mask | bit) : (e->mask & ~bit); if (m != e->mask || (on && e->b != b)) { e->b = b; e->mask = m; changed = 1; } }
    if (changed) Invalidate();
    LeaveCriticalSection(&g_L);
    lua_pushboolean(s, e != 0 || !on); return 1;
}
// tag_prune() -> removed entries: delete the tags of demolished buildings (otherwise a new building
// at the same address inherits them). Call it daily from the script.
static int l_tag_prune(lua_State* s)
{
    int n = 0;
    EnterCriticalSection(&g_L);
    if (g_tags) for (int i = 0; i < TAGS_N; ++i) if (g_tags[i].b && g_tags[i].mask && (!IsBuilding(g_tags[i].b) || (rd(g_tags[i].b + 0xEA8, 1) && *(g_tags[i].b + 0xEA8)))) { g_tags[i].mask = 0; ++n; }
    if (n) Invalidate();
    LeaveCriticalSection(&g_L);
    lua_pushinteger(s, n); return 1;
}
// tag_count("name") -> number of tagged buildings
static int l_tag_count(lua_State* s)
{
    unsigned bit = TagBit(luaL_checkstring(s, 1), 0); int n = 0;
    EnterCriticalSection(&g_L);
    if (bit && g_tags) for (int i = 0; i < TAGS_N; ++i) if (g_tags[i].b && (g_tags[i].mask & bit)) ++n;
    LeaveCriticalSection(&g_L);
    lua_pushinteger(s, n); return 1;
}
// timings([threshold_ms]) -> text: maximum and mean per event/script; with a number: set the log threshold (0.5.2)
static int l_timings(lua_State* s)
{
    if (lua_isnumber(s, 1)) g_slowMs = lua_tonumber(s, 1);
    char buf[NTIME * 120 + 64]; int n = snprintf(buf, sizeof buf, "max ms / avg ms / calls (log from %.1f ms)\n", g_slowMs);
    for (int i = 0; i < g_ntime && n < (int)sizeof buf - 130; ++i)
        n += snprintf(buf + n, sizeof buf - n, "%8.1f %8.2f %6d  %s\n", g_time[i].max, g_time[i].n ? g_time[i].sum / g_time[i].n : 0, g_time[i].n, g_time[i].what);
    lua_pushstring(s, buf); return 1;
}
// stats([days]) -> sums from the game statistics of the last N days (default 30; today counts). 0.5.2:
// daily record 0x400 bytes, today world+0x113C8, history world+0x117C8/+0x117D0; names from the script language (StatRecord).
static void StatAddList(lua_State* s, unsigned char* rec, int off, const char* key)
{
    unsigned char** v = (unsigned char**)(rec + off);
    if (!rd(v, 16) || !v[0] || v[1] < v[0] || v[1] - v[0] > 16 * 512 || !rd(v[0], v[1] - v[0])) return;
    lua_getfield(s, -1, key);
    if (lua_isnil(s, -1)) { lua_pop(s, 1); lua_newtable(s); lua_pushvalue(s, -1); lua_setfield(s, -3, key); }
    for (unsigned char* e = v[0]; e < v[1]; e += 16) {
        unsigned char* res = *(unsigned char**)e; if (!rd(res, 32)) continue;
        char nm[40]; lstrcpynA(nm, (char*)res, sizeof nm);
        lua_getfield(s, -1, nm); double old = lua_isnumber(s, -1) ? lua_tonumber(s, -1) : 0; lua_pop(s, 1);
        lua_pushnumber(s, old + *(float*)(e + 8)); lua_setfield(s, -2, nm);
    }
    lua_pop(s, 1);
}
// 0.5.3: value (+12) instead of tonnes (+8), plus the sum under key_sum
static void StatAddValue(lua_State* s, unsigned char* rec, int off, const char* key)
{
    unsigned char** v = (unsigned char**)(rec + off);
    if (!rd(v, 16) || !v[0] || v[1] < v[0] || v[1] - v[0] > 16 * 512 || !rd(v[0], v[1] - v[0])) return;
    lua_getfield(s, -1, key);
    if (lua_isnil(s, -1)) { lua_pop(s, 1); lua_newtable(s); lua_pushvalue(s, -1); lua_setfield(s, -3, key); }
    double sum = 0;
    for (unsigned char* e = v[0]; e < v[1]; e += 16) {
        unsigned char* res = *(unsigned char**)e; if (!rd(res, 32)) continue;
        char nm[40]; lstrcpynA(nm, (char*)res, sizeof nm);
        float val = *(float*)(e + 12); sum += val;
        lua_getfield(s, -1, nm); double old = lua_isnumber(s, -1) ? lua_tonumber(s, -1) : 0; lua_pop(s, 1);
        lua_pushnumber(s, old + val); lua_setfield(s, -2, nm);
    }
    lua_pop(s, 1);
    char k2[48]; snprintf(k2, sizeof k2, "%s_sum", key);
    lua_getfield(s, -1, k2); double old = lua_isnumber(s, -1) ? lua_tonumber(s, -1) : 0; lua_pop(s, 1);
    lua_pushnumber(s, old + sum); lua_setfield(s, -2, k2);
}
static void StatAddNum(lua_State* s, const char* key, double v)
{
    lua_getfield(s, -1, key); double old = lua_isnumber(s, -1) ? lua_tonumber(s, -1) : 0; lua_pop(s, 1);
    lua_pushnumber(s, old + v); lua_setfield(s, -2, key);
}
static int l_stats(lua_State* s)
{
    int days = (int)luaL_optinteger(s, 1, 30); if (days < 1) days = 1;
    int skip = (int)luaL_optinteger(s, 2, 0); if (skip < 0) skip = 0;      // 0.5.3: 1 = starting yesterday
    unsigned char* w = World(); lua_newtable(s);
    unsigned char** hv = (unsigned char**)(w + 0x117C8);
    int nh = (rd(hv, 16) && hv[0] && hv[1] >= hv[0]) ? (int)((hv[1] - hv[0]) / 0x400) : 0;
    int used = 0;
    for (int k = -1 + skip; k < nh && used < days; ++k) {
        unsigned char* rec = k < 0 ? w + 0x113C8 : hv[0] + (size_t)(nh - 1 - k) * 0x400;   // today, then backwards
        if (!rd(rec, 0x400)) continue;
        if (!used) { lua_pushinteger(s, *(int*)rec); lua_setfield(s, -2, "first_day"); lua_pushinteger(s, *(int*)(rec + 4)); lua_setfield(s, -2, "first_year"); }
        ++used;
        StatAddValue(s, rec, 0x08, "import_usd"); StatAddValue(s, rec, 0x20, "export_usd");      // +12: money that was paid directly
        StatAddValue(s, rec, 0x38, "import_rub"); StatAddValue(s, rec, 0x50, "export_rub");      // (only e.g. waste export), not the value of the goods
        StatAddList(s, rec, 0x08, "import_usd_t"); StatAddList(s, rec, 0x20, "export_usd_t");    // tonnes per good (0.5.4)
        StatAddList(s, rec, 0x38, "import_rub_t"); StatAddList(s, rec, 0x50, "export_rub_t");
        StatAddNum(s, "born", *(int*)(rec + 0x248)); StatAddNum(s, "dead", *(int*)(rec + 0x24C));
        StatAddNum(s, "escaped", *(int*)(rec + 0x250)); StatAddNum(s, "immigrants_soviet", *(int*)(rec + 0x254));
        StatAddNum(s, "immigrants_africa", *(int*)(rec + 0x258));
        StatAddNum(s, "vehicles_import_usd", *(float*)(rec + 0x188)); StatAddNum(s, "vehicles_import_rub", *(float*)(rec + 0x18C));
        StatAddNum(s, "vehicles_export_usd", *(float*)(rec + 0x190)); StatAddNum(s, "vehicles_export_rub", *(float*)(rec + 0x194));
        StatAddList(s, rec, 0x128, "produced");
    }
    lua_pushinteger(s, used); lua_setfield(s, -2, "days");
    return 1;
}
// ---- 0.5.2 run-time samples (tests only): profile_start([ms]) / profile_stop(file) -> count
// A thread of its own briefly stops the game thread (which calls the world tick) and notes RIP and game day.
// No memory is requested while the game thread is stopped (otherwise it could deadlock on the heap).
#define PROF_MAX 400000
static unsigned* g_profRip; static unsigned short* g_profDay; static volatile LONG g_profN; static volatile int g_profOn; static DWORD g_gameTid; static HANDLE g_profTh; static int g_profMs = 1;
static DWORD WINAPI ProfThread(void* u)
{
    (void)u; HANDLE th = OpenThread(THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT | THREAD_QUERY_INFORMATION, FALSE, g_gameTid);
    if (!th) return 0;
    unsigned long long lo = (unsigned long long)g_exe, hi = lo + 0xB00000;
    while (g_profOn && g_profN < PROF_MAX) {
        if (SuspendThread(th) != (DWORD)-1) {
            CONTEXT c; c.ContextFlags = CONTEXT_CONTROL;
            unsigned rip = 0xFFFFFFFF;
            if (GetThreadContext(th, &c)) rip = (c.Rip >= lo && c.Rip < hi) ? (unsigned)(c.Rip - lo) : 0xFFFFFFFE;   // FFFFFFFE = outside the exe (engine, system)
            ResumeThread(th);
            LONG i = g_profN; g_profRip[i] = rip; g_profDay[i] = (unsigned short)Today(); g_profN = i + 1;
        }
        Sleep(g_profMs);
    }
    CloseHandle(th); return 0;
}
static int l_profile_start(lua_State* s)
{
    if (g_profOn) return luaL_error(s, "a profile is already running");
    if (!g_gameTid) return luaL_error(s, "the game thread is not known yet - let the game run for a moment");
    g_profMs = (int)luaL_optinteger(s, 1, 1);
    if (!g_profRip) { g_profRip = (unsigned*)malloc(PROF_MAX * 4); g_profDay = (unsigned short*)malloc(PROF_MAX * 2); }
    if (!g_profRip || !g_profDay) return luaL_error(s, "not enough memory");
    g_profN = 0; g_profOn = 1; g_profTh = CreateThread(0, 0, ProfThread, 0, 0, 0);
    lua_pushboolean(s, g_profTh != 0); return 1;
}
static int l_profile_stop(lua_State* s)
{
    const char* fn = luaL_checkstring(s, 1); if (!FileNameOk(fn)) return luaL_error(s, "file name: only letters, digits, _ - and .");
    g_profOn = 0; if (g_profTh) { WaitForSingleObject(g_profTh, 2000); CloseHandle(g_profTh); g_profTh = 0; }
    char path[MAX_PATH]; snprintf(path, sizeof path, "%s\\%s", g_console, fn);
    FILE* f = fopen(path, "w"); if (!f) return luaL_error(s, "could not write %s", path);
    for (LONG i = 0; i < g_profN; i++) fprintf(f, "%X %u\n", g_profRip[i], g_profDay[i]);
    fclose(f); lua_pushinteger(s, g_profN); return 1;
}
static int l_service_register(lua_State* s) { lua_pushboolean(s, svc_register(luaL_checkstring(s, 1))); return 1; }
// service_job{ office = b, target = b, res = { spezialkomponenten = 0.3, steel = 0.2 }, workers = 2 } -> id | nil, reason
static int l_service_job_(lua_State* s);
static int l_service_job(lua_State* s) { RdFlush(); int r = l_service_job_(s); RdFlush(); return r; }
static int l_service_job_(lua_State* s)
{
    luaL_checktype(s, 1, LUA_TTABLE);
    lua_getfield(s, 1, "office"); unsigned char* off = ToB(s, -1); lua_pop(s, 1);
    lua_getfield(s, 1, "target"); unsigned char* tg = ToB(s, -1); lua_pop(s, 1);
    lua_getfield(s, 1, "workers"); int wk = (int)lua_tointeger(s, -1); lua_pop(s, 1);
    const char* res[16]; float amt[16]; char names[16][32]; int n = 0;
    lua_getfield(s, 1, "res");
    if (lua_istable(s, -1)) { lua_pushnil(s); while (n < 16 && lua_next(s, -2)) { lstrcpynA(names[n], lua_tostring(s, -2), 32); res[n] = names[n]; amt[n] = (float)lua_tonumber(s, -1); ++n; lua_pop(s, 1); } }
    lua_pop(s, 1);
    const char* why = ""; int id = svc_job(off, tg, res, amt, n, wk, &why);
    if (!id) { lua_pushnil(s); lua_pushstring(s, why); return 2; }
    lua_pushinteger(s, id); return 1;
}
// service_state(id) -> "running" | "done" | "lost" | nil, geliefert (t)
static int l_service_state(lua_State* s)
{
    float d = 0; int st = svc_state((int)luaL_checkinteger(s, 1), &d, 0, 0);
    if (!st) { lua_pushnil(s); return 1; }
    lua_pushstring(s, st == 1 ? "running" : st == 2 ? "done" : "lost"); lua_pushnumber(s, d); return 2;
}
static int l_service_running(lua_State* s) { lua_pushinteger(s, svc_running(ToB(s, 1))); return 1; }
// customs_only("spezialkomponenten", "west") / "east" / nil (aufheben) - 0.4.5
static int l_customs_only(lua_State* s)
{
    const char* nm = luaL_checkstring(s, 1); const char* w = luaL_optstring(s, 2, "");
    int side = !_stricmp(w, "west") ? 3 : !_stricmp(w, "east") ? 4 : !_stricmp(w, "both") ? 7 : 0;
    EnterCriticalSection(&g_L);
    int i; for (i = 0; i < g_nOnly; ++i) if (!_stricmp(g_only[i].name, nm)) break;
    if (side) {
        if (i == g_nOnly && g_nOnly < 64) ++g_nOnly;
        if (i == g_nOnly) LOG("customs_only: more than 64 resources - %s ignored", nm);
        if (i < g_nOnly) { strncpy(g_only[i].name, nm, 31); g_only[i].name[31] = 0; g_only[i].side = side; }
    } else if (i < g_nOnly) { g_only[i] = g_only[--g_nOnly]; }
    LeaveCriticalSection(&g_L);
    lua_pushboolean(s, Resource(nm) != 0); return 1;
}
static int l_customs_stats(lua_State* s) { lua_pushinteger(s, (lua_Integer)g_slotsAdded); lua_pushinteger(s, (lua_Integer)g_slotsRemoved); lua_pushinteger(s, (lua_Integer)g_listFiltered); lua_pushinteger(s, (lua_Integer)g_buySkipped); return 4; }
static int l_take_(lua_State* s);
static int l_take(lua_State* s) { RdFlush(); int r = l_take_(s); RdFlush(); return r; }
static int l_take_(lua_State* s)
{
    NeedGame(s); unsigned char* b = ToB(s, 1); luaL_checktype(s, 2, LUA_TTABLE);
    lua_pushnil(s);
    while (lua_next(s, 2)) {   // check first
        unsigned char* rec = Resource(lua_tostring(s, -2)); Amt a = { rec, 0, 0 };
        if (!rec) { lua_pop(s, 2); lua_pushboolean(s, 0); return 1; }
        ForSlots(b, SumFn, &a); if (a.sum + 1e-6 < lua_tonumber(s, -1)) { lua_pop(s, 2); lua_pushboolean(s, 0); return 1; }
        lua_pop(s, 1);
    }
    lua_pushnil(s);
    while (lua_next(s, 2)) { Amt a = { Resource(lua_tostring(s, -2)), lua_tonumber(s, -1), 0 }; ForSlots(b, TakeFn, &a); lua_pop(s, 1); }
    lua_pushboolean(s, 1); return 1;
}
// put(b, {fabric = 1}) -> amount that did not fit (0 = all stored)
static int l_put_(lua_State* s);
static int l_put(lua_State* s) { RdFlush(); int r = l_put_(s); RdFlush(); return r; }
static int l_put_(lua_State* s)
{
    NeedGame(s); unsigned char* b = ToB(s, 1); luaL_checktype(s, 2, LUA_TTABLE); double rest = 0;
    lua_pushnil(s);
    while (lua_next(s, 2)) { Amt a = { Resource(lua_tostring(s, -2)), lua_tonumber(s, -1), 0 }; if (a.rec) ForSlots(b, PutFn, &a); rest += a.amount; lua_pop(s, 1); }
    lua_pushnumber(s, rest); return 1;
}

// ---------------------------------------------------------------- Lua: world, resources, research, loans
static int world_index(lua_State* s)
{
    const char* k = luaL_checkstring(s, 2); unsigned char* w = World();
    if (!strcmp(k, "year")) lua_pushinteger(s, *(int*)(w + W_YEAR));
    else if (!strcmp(k, "citizens")) lua_pushinteger(s, *(int*)(w + 0xC780));      // counted by the game every few seconds (exe+339812): inhabitants with children, without tourists
    else if (!strcmp(k, "day")) lua_pushinteger(s, *(int*)(w + W_DAY) + 1);
    else if (!strcmp(k, "month")) lua_pushinteger(s, MonthOf(*(int*)(w + W_DAY)) + 1);
    else if (!strcmp(k, "date")) lua_pushinteger(s, Today());
    else if (!strcmp(k, "day_length")) lua_pushnumber(s, g_dayLen);      // 0.14.3
    else if (!strcmp(k, "usd")) lua_pushnumber(s, *(double*)(w + W_USD));
    else if (!strcmp(k, "rub")) lua_pushnumber(s, *(double*)(w + W_RUB));
    else if (!strcmp(k, "building_count")) { unsigned char** b; lua_pushinteger(s, Buildings(&b)); }
    else if (!strcmp(k, "citizen_count")) {
        unsigned char* v = g_exe + RVA_CITIZENS; long long n = 0;
        if (rd(v, 16)) { unsigned char* b = *(unsigned char**)v, *e = *(unsigned char**)(v + 8); if (b && e >= b) n = (e - b) / 8; }
        lua_pushinteger(s, n);
    }
    else if (!strcmp(k, "settings")) {   // 0.5.2: game settings, names from the script language (GameSetting, command 9000)
        static const struct { const char* n; int off; int byte; } S[] = {
            {"realistic",0x1450A,1},{"research",0x1450B,1},{"traffic",0x14509,1},{"electricity_level",0x5D8,0},
            {"water_management",0x5DC,0},{"waste_management",0x5E0,0},{"maintenance",0x5E4,0},{"seasons",0x5E8,0},
            {"day_night",0x5EC,0},{"worker_demands_level",0x5F0,0},{"events",0x5F4,0},{"fires",0x5F8,0},
            {"pollution",0x5FC,0},{"vehicle_lock",0x600,0},{"education_level",0x604,0},{"crime",0x608,0} };
        lua_newtable(s);
        for (unsigned i = 0; i < sizeof S / sizeof S[0]; i++) {
            if (!rd(w + S[i].off, 4)) continue;
            lua_pushinteger(s, S[i].byte ? (w[S[i].off] != 0) : *(int*)(w + S[i].off)); lua_setfield(s, -2, S[i].n);
        }
    }
    else lua_pushnil(s);
    return 1;
}
static int l_resource(lua_State* s)
{
    unsigned char* r = Resource(luaL_checkstring(s, 1));
    if (!r) { lua_pushnil(s); return 1; }
    lua_newtable(s);
    lua_pushstring(s, (char*)r); lua_setfield(s, -2, "name");
    if (g_lang && g_origGS) { int id = *(int*)(r + 0x40); wchar_t* w = TitleOf(id); char u[256]; if (!w) w = g_origGS(g_lang, id); if (id >= 0) w = ReplLookup(id, w);        // 0.19.0: as the player sees it
        if (w && WideCharToMultiByte(CP_UTF8, 0, w, -1, u, sizeof u, 0, 0) > 1) { lua_pushstring(s, u); lua_setfield(s, -2, "title"); } }
    lua_pushnumber(s, *(float*)(r + 0x58)); lua_setfield(s, -2, "price_usd");   // 0.4.6: +0x58 is dollar (swapped before)
    lua_pushnumber(s, *(float*)(r + 0x5C)); lua_setfield(s, -2, "price_rub");
    lua_pushnumber(s, *(float*)(r + 0x60)); lua_setfield(s, -2, "list_usd");   // Preisliste Zollfenster, $ (0.4.6)
    lua_pushnumber(s, *(float*)(r + 0x64)); lua_setfield(s, -2, "list_rub");   // price list in the customs window, roubles
    lua_pushnumber(s, *(float*)(r + 0x78)); lua_setfield(s, -2, "base_usd");
    lua_pushnumber(s, *(float*)(r + 0x7C)); lua_setfield(s, -2, "base_rub");
    return 1;
}
// produced("fabric") -> tonnes since the world was loaded; produced() -> { good = tonnes, ... } (only > 0)
static int l_produced(lua_State* s)
{
    unsigned char* r; int n = Resources(&r);
    if (lua_isstring(s, 1)) {
        unsigned char* rec = Resource(lua_tostring(s, 1)); int i = rec ? ResIndex(rec) : -1;
        AcquireSRWLockShared(&g_prodLock); double v = i >= 0 ? g_produced[i] : 0; ReleaseSRWLockShared(&g_prodLock);
        lua_pushnumber(s, v); return 1;
    }
    lua_newtable(s);
    AcquireSRWLockShared(&g_prodLock);
    for (int i = 0; i < n && i < 512; ++i) if (g_produced[i] > 0) { lua_pushnumber(s, g_produced[i]); lua_setfield(s, -2, (char*)(r + i * R_STRIDE)); }
    ReleaseSRWLockShared(&g_prodLock);
    return 1;
}
static int l_resources(lua_State* s)
{
    unsigned char* r; int n = Resources(&r); lua_newtable(s);
    for (int i = 0; i < n; ++i) { lua_pushstring(s, (char*)(r + i * R_STRIDE)); lua_rawseti(s, -2, i + 1); }
    return 1;
}
// change_base_price{ resource = "plants" (or all), mul = 1.15, currency = "rub"|"usd" (or both) }
// permanent: the game's own base price changes (it is saved by the game and keeps drifting)
static int l_change_base_price_(lua_State* s);
static int l_change_base_price(lua_State* s) { RdFlush(); int r = l_change_base_price_(s); RdFlush(); return r; }
static int l_change_base_price_(lua_State* s)
{
    NeedGame(s); luaL_checktype(s, 1, LUA_TTABLE);
    lua_getfield(s, 1, "resource"); const char* res = lua_tostring(s, -1);
    lua_getfield(s, 1, "mul"); double mul = luaL_optnumber(s, -1, 1);
    lua_getfield(s, 1, "currency"); const char* cur = lua_tostring(s, -1);
    unsigned char* r; int n = Resources(&r), k = 0;
    for (int i = 0; i < n; ++i) {
        unsigned char* x = r + i * R_STRIDE; if (res && _stricmp(res, (char*)x)) continue;
        if (!cur || !_stricmp(cur, "usd")) *(float*)(x + 0x78) *= (float)mul;
        if (!cur || !_stricmp(cur, "rub")) *(float*)(x + 0x7C) *= (float)mul;
        ++k;
    }
    lua_pushinteger(s, k); return 1;
}
static void PushResearch(lua_State* s, unsigned char* r)
{
    lua_newtable(s);
    lua_pushstring(s, (char*)r); lua_setfield(s, -2, "name");
    lua_pushnumber(s, *(float*)(r + 0x120)); lua_setfield(s, -2, "progress");
    lua_pushinteger(s, *(int*)(r + 0x5C)); lua_setfield(s, -2, "cost");
    lua_pushinteger(s, *(int*)(r + 0x40)); lua_setfield(s, -2, "category");
    lua_pushinteger(s, *(int*)(r + 0x118)); lua_setfield(s, -2, "year");
    unsigned char* g = *(unsigned char**)(r + 0x128); PushB(s, IsBuilding(g) ? g : 0); lua_setfield(s, -2, "building");
}
static int l_research(lua_State* s)
{
    int n; unsigned char* b = ResearchList(&n); const char* nm = luaL_checkstring(s, 1);
    for (int i = 0; b && i < n; ++i) if (!strcmp((char*)(b + i * RS_STRIDE), nm)) { PushResearch(s, b + i * RS_STRIDE); return 1; }
    lua_pushnil(s); return 1;
}
// research_set(name, progress 0..1): sets the research progress directly (1 = done). true if found.
static int l_research_set_(lua_State* s);
static int l_research_set(lua_State* s) { RdFlush(); int r = l_research_set_(s); RdFlush(); return r; }
static int l_research_set_(lua_State* s)
{
    NeedGame(s);
    int n; unsigned char* b = ResearchList(&n); const char* nm = luaL_checkstring(s, 1);
    double v = luaL_checknumber(s, 2); if (v < 0) v = 0; if (v > 1) v = 1;
    for (int i = 0; b && i < n; ++i) if (!strcmp((char*)(b + i * RS_STRIDE), nm)) {
        float* pr = (float*)(b + i * RS_STRIDE + 0x120); float before_ = *pr;
        *pr = (float)v;
        // the research tick must not take this for progress of the game (otherwise research rules undo it)
        if (g_resLastN == n && i < 1024) g_resLast[i] = (float)v;
        if (before_ < 1.0f && v >= 1.0 && g_nDone < 64) g_doneQ[g_nDone++] = i;
        lua_pushboolean(s, 1); return 1; }
    lua_pushboolean(s, 0); return 1;
}
static int l_research_list(lua_State* s)
{
    int n; unsigned char* b = ResearchList(&n); lua_newtable(s);
    for (int i = 0; b && i < n; ++i) { PushResearch(s, b + i * RS_STRIDE); lua_rawseti(s, -2, i + 1); }
    return 1;
}
static int l_loans(lua_State* s)
{
    unsigned char* w = World(); unsigned char** v = (unsigned char**)(w + W_LOANS); lua_newtable(s);
    if (!rd(v, 16) || !v[0] || v[1] < v[0] || v[1] - v[0] > 0x28 * 1000 || !rd(v[0], v[1] - v[0])) return 1;
    int k = 0;
    for (unsigned char* p = v[0]; p < v[1]; p += 0x28) {
        lua_newtable(s);
        lua_pushnumber(s, *(float*)(p + 0x00)); lua_setfield(s, -2, "interest");
        lua_pushnumber(s, *(float*)(p + 0x04)); lua_setfield(s, -2, "penalty_interest");
        lua_pushstring(s, *(int*)(p + 0x08) == 1 ? "usd" : "rub"); lua_setfield(s, -2, "currency");
        lua_pushinteger(s, *(int*)(p + 0x10)); lua_setfield(s, -2, "days_left");
        lua_pushnumber(s, *(float*)(p + 0x14)); lua_setfield(s, -2, "debt");
        lua_pushnumber(s, *(float*)(p + 0x1C)); lua_setfield(s, -2, "amount");
        lua_pushinteger(s, *(int*)(p + 0x20)); lua_setfield(s, -2, "duration");
        lua_pushnumber(s, *(float*)(p + 0x24)); lua_setfield(s, -2, "paid");
        lua_rawseti(s, -2, ++k);
    }
    return 1;
}

// ---------------------------------------------------------------- Lua: actions
static int l_notify_(lua_State* s);
static int l_notify(lua_State* s) { RdFlush(); int r = l_notify_(s); RdFlush(); return r; }
static int l_notify_(lua_State* s)
{
    NeedGame(s);
    lua_pushboolean(s, Notify(luaL_checkstring(s, 1), luaL_optstring(s, 2, ""), luaL_optstring(s, 3, 0)));
    return 1;
}
// book{ usd = -100000, rub = 0, category = "vehicle_import" }
static int l_book_(lua_State* s);
static int l_book(lua_State* s) { RdFlush(); int r = l_book_(s); RdFlush(); return r; }
static int l_book_(lua_State* s)
{
    NeedGame(s); luaL_checktype(s, 1, LUA_TTABLE);
    lua_getfield(s, 1, "usd"); double usd = lua_tonumber(s, -1);
    lua_getfield(s, 1, "rub"); double rub = lua_tonumber(s, -1);
    lua_getfield(s, 1, "category"); const char* cat = lua_tostring(s, -1);
    unsigned char* w = World();
    *(double*)(w + W_USD) += usd; *(double*)(w + W_RUB) += rub;
    int off = cat ? FinOffset(cat) : -1;
    if (cat && off < 0) LOG("book: unknown category \"%s\" - money booked without statistics", cat);
    if (off >= 0) {   // import rows count spending as positive, export rows count income as positive
        float sg = strstr(cat, "export") ? 1.0f : -1.0f;
        *(float*)(w + W_FIN + off) += sg * (float)usd; *(float*)(w + W_FIN + off + 4) += sg * (float)rub;
    }
    lua_pushboolean(s, 1); return 1;
}
static int l_log(lua_State* s) { LOG("%s", luaL_checkstring(s, 1)); return 0; }
// debug_counts() -> how often each hook ran since the game started
// debug_set_day(day): tests only - sets the day of the year (1..365), e.g. 365 -> change of year on the next day
// debug_mem(b, offset, n) -> hex of the bytes from b+offset (tests only)
static int l_debug_mem(lua_State* s)
{
    unsigned char* b = ToB(s, 1); int off = (int)luaL_checkinteger(s, 2); int n = (int)luaL_optinteger(s, 3, 16);
    if (n < 1) n = 1; if (n > 256) n = 256;
    char out[3 * 256 + 1]; out[0] = 0;
    if (!b || !rd(b + off, n)) { lua_pushnil(s); return 1; }
    for (int i = 0; i < n; i++) sprintf(out + 3 * i, "%02x ", b[off + i]);
    lua_pushstring(s, out); return 1;
}
// debug_type_mem(b, offset, n) -> hex bytes from building type+offset; debug_type_f(b, offset) -> float, debug_type_i(b, offset) -> int32
static int l_debug_type_mem(lua_State* s)
{
    unsigned char* t = TypeOf(ToB(s, 1)); int off = (int)luaL_checkinteger(s, 2); int n = (int)luaL_optinteger(s, 3, 16);
    if (n < 1) n = 1; if (n > 256) n = 256;
    char out[3 * 256 + 1]; out[0] = 0;
    if (!t || off < 0 || !rd(t + off, n)) { lua_pushnil(s); return 1; }
    for (int i = 0; i < n; i++) sprintf(out + 3 * i, "%02x ", t[off + i]);
    lua_pushstring(s, out); return 1;
}
static int l_debug_type_f(lua_State* s) { unsigned char* t = TypeOf(ToB(s, 1)); int off = (int)luaL_checkinteger(s, 2); if (!t || off < 0 || !rd(t + off, 4)) { lua_pushnil(s); return 1; } lua_pushnumber(s, *(float*)(t + off)); return 1; }
static int l_debug_type_i(lua_State* s) { unsigned char* t = TypeOf(ToB(s, 1)); int off = (int)luaL_checkinteger(s, 2); if (!t || off < 0 || !rd(t + off, 4)) { lua_pushnil(s); return 1; } lua_pushinteger(s, *(int*)(t + off)); return 1; }
static int l_debug_type_b(lua_State* s) { unsigned char* t = TypeOf(ToB(s, 1)); int off = (int)luaL_checkinteger(s, 2); if (!t || off < 0 || !rd(t + off, 1)) { lua_pushnil(s); return 1; } lua_pushinteger(s, t[off]); return 1; }
// debug_dump_vtype(office, idx, file) -> type pointer as a number; writes 0xC000 bytes of the vehicle type of the idx-th vehicle
// (office+0xC70) to plugins\lua\console\<file> (to find the fields of the vehicle types)
static int l_debug_dump_vtype(lua_State* s)
{
    unsigned char* o = ToB(s, 1); int idx = (int)luaL_checkinteger(s, 2); const char* fn = luaL_checkstring(s, 3); if (!FileNameOk(fn)) return luaL_error(s, "file name: only letters, digits, _ - and .");
    unsigned char** vb = (unsigned char**)(o + 0xC70);
    if (!rd(vb, 16) || !vb[0] || vb[1] <= vb[0] || idx < 0 || idx >= (int)((vb[1] - vb[0]) / 8)) { lua_pushnil(s); return 1; }
    unsigned char* v = ((unsigned char**)vb[0])[idx];
    if (!rd(v + 0x1748, 8)) { lua_pushnil(s); return 1; }
    unsigned char* vt = *(unsigned char**)(v + 0x1748);
    size_t n = 0xC000; while (n > 0x1000 && !rd(vt, n)) n -= 0x400;
    if (!rd(vt, n)) { lua_pushnil(s); return 1; }
    char path[MAX_PATH]; snprintf(path, sizeof path, "%s\\%s", g_console, fn);
    FILE* f = fopen(path, "wb"); if (!f) { lua_pushnil(s); return 1; }
    fwrite(vt, 1, n, f); fclose(f);
    lua_pushinteger(s, (lua_Integer)n); return 1;
}
static int l_debug_set_day_(lua_State* s);
static int l_debug_set_day(lua_State* s) { RdFlush(); int r = l_debug_set_day_(s); RdFlush(); return r; }
static int l_debug_set_day_(lua_State* s)
{
    NeedGame(s);
    int d = (int)luaL_checkinteger(s, 1); if (d < 1) d = 1; if (d > 365) d = 365;
    *(int*)(World() + W_DAY) = d - 1; return 0;   // 0..364 inside the game
}
// debug_people(b): persons in the building (vector +0xBC0): { edu, age, job = building or nil, p66 = raw pointer as a number }
static int l_debug_people(lua_State* s)
{
    unsigned char* b = ToB(s, 1);
    unsigned char** v = (unsigned char**)(b + B_WORKERS); lua_newtable(s);
    if (!rd(v, 16) || !v[0] || v[1] < v[0] || v[1] - v[0] > 8 * 20000 || !rd(v[0], v[1] - v[0])) return 1;
    int n = (int)((v[1] - v[0]) / 8);
    for (int i = 0; i < n; ++i) {
        unsigned char* p = ((unsigned char**)v[0])[i]; if (!p) continue;
        lua_newtable(s);
        lua_pushnumber(s, *(float*)(p + 0xA8)); lua_setfield(s, -2, "edu");
        lua_pushnumber(s, *(float*)(p + 0xD4)); lua_setfield(s, -2, "age");
        lua_pushinteger(s, *(int*)(p + 0x94)); lua_setfield(s, -2, "p94");
        unsigned char* j = *(unsigned char**)(p + 0x80); PushB(s, IsBuilding(j) ? j : 0); lua_setfield(s, -2, "job");
        lua_pushboolean(s, j != 0); lua_setfield(s, -2, "hasjob");
        unsigned char* h = *(unsigned char**)(p + 0x658); PushB(s, IsBuilding(h) ? h : 0); lua_setfield(s, -2, "b658");
        unsigned char* c = *(unsigned char**)(p + 0xC8); lua_pushboolean(s, c != 0); lua_setfield(s, -2, "c8");
        if (lua_toboolean(s, 2)) { int k = 0; lua_newtable(s);                       // offsets at which the person points to this building
          for (int o = 0; o + 8 <= 0x1000; o += 8) if (rd(p + o, 8) && *(unsigned char**)(p + o) == b) { lua_pushinteger(s, o); lua_rawseti(s, -2, ++k); }
          lua_setfield(s, -2, "self"); }
        lua_rawseti(s, -2, i + 1);
    }
    return 1;
}
// debug_set_education(b, value[, only_adults_from_age]): tests only - sets the education of all persons in the building's vector
static int l_debug_set_education_(lua_State* s);
static int l_debug_set_education(lua_State* s) { RdFlush(); int r = l_debug_set_education_(s); RdFlush(); return r; }
static int l_debug_set_education_(lua_State* s)
{
    NeedGame(s);
    unsigned char* b = ToB(s, 1); float v = (float)luaL_checknumber(s, 2); float minAge = (float)luaL_optnumber(s, 3, -1);
    unsigned char** vec = (unsigned char**)(b + B_WORKERS); int k = 0;
    if (!rd(vec, 16) || !vec[0] || vec[1] < vec[0] || vec[1] - vec[0] > 8 * 20000) { lua_pushinteger(s, 0); return 1; }
    int n = (int)((vec[1] - vec[0]) / 8);
    for (int i = 0; i < n; ++i) { unsigned char* p = ((unsigned char**)vec[0])[i];
        if (p && *(float*)(p + 0xD4) >= minAge) { *(float*)(p + 0xA8) = v; ++k; } }
    lua_pushinteger(s, k); return 1;
}
// ---------------------------------------------------------------- uneducated citizens may work
// In a citizen's decision (0x866360) education 0 normally goes to the school search (0x869C40) instead of the job search (0x86639C).
// A stub lets adults from min_age with education 0 into the job search while it is switched on.
#define RVA_UNEDU 0x866360
static volatile struct { unsigned char on, pad[3]; float minAge; } g_unedu = { 0, {0,0,0}, 16.0f };
static int g_uneduPatched;
static int UneduPatch(void)
{
    if (g_uneduPatched) return 1;
    static const unsigned char sig[] = { 0xF3,0x41,0x0F,0x2C,0x85,0xA8,0,0,0, 0x85,0xC0, 0x75,0x2F, 0x40,0x84,0xF6, 0x75,0xD1 };
    unsigned char* site = g_exe + RVA_UNEDU;
    if (!H->readablePtr(site, sizeof sig) || memcmp(site, sig, sizeof sig)) { LOG("uneducated_work: signature does not match - no patch"); return 0; }
    unsigned char* st = H->allocNear(site, 128); if (!st) { LOG("uneducated_work: allocNear failed"); return 0; }
    unsigned char c[96]; int k = 0;
    #define B(x) c[k++] = (unsigned char)(x)
    #define ABSJ(tgt) do { B(0xFF); B(0x25); B(0); B(0); B(0); B(0); unsigned long long _t = (unsigned long long)(tgt); memcpy(c + k, &_t, 8); k += 8; } while (0)
    B(0xF3); B(0x41); B(0x0F); B(0x2C); B(0x85); B(0xA8); B(0); B(0); B(0);   // cvttss2si eax, [r13+0xA8]
    B(0x85); B(0xC0);                                                         // test eax, eax
    B(0x75); B(60);                                                           // jne to_job (73)
    B(0x48); B(0xB8); { unsigned long long a = (unsigned long long)(uintptr_t)&g_unedu; memcpy(c + k, &a, 8); k += 8; }  // mov rax, &g_unedu
    B(0x80); B(0x38); B(0x00);                                                // cmp byte [rax], 0
    B(0x74); B(12);                                                           // je school (40)
    B(0x8B); B(0x40); B(0x04);                                                // mov eax, [rax+4]  (min_age, float bits)
    B(0x41); B(0x3B); B(0x85); B(0xD4); B(0); B(0); B(0);                     // cmp eax, [r13+0xD4] (Alter)
    B(0x7E); B(33);                                                           // jle to_job (73)
    B(0x40); B(0x84); B(0xF6);                                                // school: test sil, sil
    B(0x74); B(14);                                                           // je -> 0x866372
    ABSJ(g_exe + 0x866343);
    ABSJ(g_exe + 0x866372);
    ABSJ(g_exe + 0x86639C);                                                   // to_job
    #undef B
    #undef ABSJ
    if (k != 87) { LOG("uneducated_work: Stub-Laenge %d falsch", k); return 0; }
    DWORD old;
    if (!VirtualProtect(st, k, PAGE_EXECUTE_READWRITE, &old)) return 0;
    memcpy(st, c, k); FlushInstructionCache(GetCurrentProcess(), st, k);
    if (!VirtualProtect(site, sizeof sig, PAGE_EXECUTE_READWRITE, &old)) return 0;
    for (int i = 5; i < (int)sizeof sig; ++i) site[i] = 0x90;
    int rel = (int)(st - (site + 5)); site[1] = (unsigned char)rel; site[2] = (unsigned char)(rel >> 8); site[3] = (unsigned char)(rel >> 16); site[4] = (unsigned char)(rel >> 24);
    site[0] = 0xE9;
    VirtualProtect(site, sizeof sig, old, &old); FlushInstructionCache(GetCurrentProcess(), site, sizeof sig);
    g_uneduPatched = 1; LOG("uneducated_work: Patch an %p, Stub %p", site, st);
    return 1;
}
// uneducated_work(on [, min_age = 16]) -> true when active
static int l_uneducated_work(lua_State* s)
{
    int on = lua_toboolean(s, 1); float age = (float)luaL_optnumber(s, 2, 16);
    if (age < 0) age = 0;
    g_unedu.minAge = age;
    if (on && !UneduPatch()) { lua_pushboolean(s, 0); return 1; }
    g_unedu.on = (unsigned char)(on ? 1 : 0);
    lua_pushboolean(s, g_unedu.on); return 1;
}
// consumed(b) -> { good = tonnes } since the world was loaded, from the factory step of this building
static int l_consumed(lua_State* s)
{
    unsigned char* b = ToB(s, 1); lua_newtable(s);
    AcquireSRWLockShared(&g_prodLock);
    unsigned h = (unsigned)(((uintptr_t)b >> 4) * 2654435761u) & (CONS_N - 1);
    for (int k = 0; k < CONS_N; ++k, h = (h + 1) & (CONS_N - 1)) {
        ConsEnt* e = &g_cons[h]; if (!e->b) break; if (e->b != b) continue;
        for (int i = 0; i < 8 && e->rec[i]; ++i) { lua_pushnumber(s, e->sum[i]); lua_setfield(s, -2, (const char*)e->rec[i]); }
        break;
    }
    ReleaseSRWLockShared(&g_prodLock);
    return 1;
}
// debug_person_floats(b, off, n [, write_index, value]): means of n floats from person+off over the persons in the building;
// optional: sets float[write_index] = value for all persons (tests only)
static int l_debug_person_floats(lua_State* s)
{
    unsigned char* b = ToB(s, 1); int off = (int)luaL_checkinteger(s, 2), n = (int)luaL_checkinteger(s, 3);
    int wi = (int)luaL_optinteger(s, 4, -1); float wv = (float)luaL_optnumber(s, 5, 0);
    if (n < 1 || n > 64 || off < 0 || off > 0x1000) return luaL_error(s, "bad range");
    unsigned char** v = (unsigned char**)(b + B_WORKERS); double sum[64] = {0}; int c = 0;
    if (rd(v, 16) && v[0] && v[1] >= v[0] && v[1] - v[0] <= 8 * 20000) {
        int np = (int)((v[1] - v[0]) / 8);
        for (int i = 0; i < np; ++i) { unsigned char* p = ((unsigned char**)v[0])[i]; if (!p || !rd(p + off, 4 * n)) continue;
            for (int k = 0; k < n; ++k) sum[k] += *(float*)(p + off + 4 * k);
            if (wi >= 0 && wi < n) *(float*)(p + off + 4 * wi) = wv;
            ++c; }
    }
    lua_newtable(s);
    for (int k = 0; k < n; ++k) { lua_pushnumber(s, c ? sum[k] / c : 0); lua_rawseti(s, -2, k + 1); }
    lua_pushinteger(s, c); lua_setfield(s, -2, "n");
    return 1;
}
// citizens_status_add(index, delta [, min=0, max]) -> number of citizens
// change the supply level of all residents (person+0xD8 + 4*index). Index: 0 happiness, 1 food, 2 health,
// 3 loyalty, 4 alcohol, 5 culture, 6 sport, 7 religion, 8 clothes, 9 electronics (level 0..3)
static int l_citizens_status_add_(lua_State* s);
static int l_citizens_status_add(lua_State* s) { RdFlush(); int r = l_citizens_status_add_(s); RdFlush(); return r; }
static int l_citizens_status_add_(lua_State* s)
{
    NeedGame(s);
    int idx = (int)luaL_checkinteger(s, 1); float d = (float)luaL_checknumber(s, 2);
    float mn = (float)luaL_optnumber(s, 3, 0), mx = (float)luaL_optnumber(s, 4, idx == 9 ? 3 : 1);
    if (idx < 0 || idx > 15) return luaL_error(s, "index 0..15");
    unsigned char** v; int nb = Buildings(&v), k = 0;
    for (int i = 0; i < nb; ++i) {
        unsigned char* b = v[i]; unsigned char* t = TypeOf(b);
        if (!t || *(int*)(t + T_KIND) != 2) continue;
        unsigned char** pv = (unsigned char**)(b + B_WORKERS);
        if (!rd(pv, 16) || !pv[0] || pv[1] < pv[0] || pv[1] - pv[0] > 8 * 20000) continue;
        int np = (int)((pv[1] - pv[0]) / 8);
        for (int j = 0; j < np; ++j) { unsigned char* p = ((unsigned char**)pv[0])[j]; if (!p || !rd(p + 0xD8 + 4 * idx, 4)) continue;
            float* f = (float*)(p + 0xD8 + 4 * idx); float x = *f + d; if (x < mn) x = mn; if (x > mx) x = mx; *f = x; ++k; }
    }
    lua_pushinteger(s, k); return 1;
}
// debug_stats(offset, skip) -> raw data of a list in the daily record: "good f8 f12 i8 i12" per entry (tests only, 0.5.4)
static int l_debug_stats(lua_State* s)
{
    int off = (int)luaL_checkinteger(s, 1), skip = (int)luaL_optinteger(s, 2, 1);
    unsigned char* w = World(); unsigned char** hv = (unsigned char**)(w + 0x117C8);
    int nh = (rd(hv, 16) && hv[0] && hv[1] >= hv[0]) ? (int)((hv[1] - hv[0]) / 0x400) : 0;
    unsigned char* rec = skip <= 0 ? w + 0x113C8 : (skip <= nh ? hv[0] + (size_t)(nh - skip) * 0x400 : 0);
    lua_newtable(s); int n = 0;
    if (!rec || !rd(rec + off, 24)) return 1;
    unsigned char** v = (unsigned char**)(rec + off);
    char z[200]; snprintf(z, sizeof z, "vec %p %p %p (%lld Byte)", (void*)v[0], (void*)v[1], (void*)v[2], (long long)(v[1] - v[0]));
    lua_pushstring(s, z); lua_rawseti(s, -2, ++n);
    if (!v[0] || v[1] < v[0] || v[1] - v[0] > 16 * 512 || !rd(v[0], v[1] - v[0])) return 1;
    for (unsigned char* e = v[0]; e < v[1]; e += 16) {
        unsigned char* res = *(unsigned char**)e; char nm[40] = "?"; if (rd(res, 32)) lstrcpynA(nm, (char*)res, sizeof nm);
        snprintf(z, sizeof z, "%s %.3f %.3f %d %d", nm, *(float*)(e + 8), *(float*)(e + 12), *(int*)(e + 8), *(int*)(e + 12));
        lua_pushstring(s, z); lua_rawseti(s, -2, ++n);
    }
    return 1;
}
// citizens_status_avg(index) -> mean, count over all residents (person+0xD8+4*index), 0.5.3
static int l_citizens_status_avg(lua_State* s)
{
    int idx = (int)luaL_checkinteger(s, 1); if (idx < 0 || idx > 15) return luaL_error(s, "index 0..15");
    unsigned char** v; int nb = Buildings(&v), k = 0; double sum = 0;
    for (int i = 0; i < nb; ++i) {
        unsigned char* b = v[i]; unsigned char* t = TypeOf(b);
        if (!t || *(int*)(t + T_KIND) != 2) continue;
        unsigned char** pv = (unsigned char**)(b + B_WORKERS);
        if (!rd(pv, 16) || !pv[0] || pv[1] < pv[0] || pv[1] - pv[0] > 8 * 20000 || !rd(pv[0], pv[1] - pv[0])) continue;
        int np = (int)((pv[1] - pv[0]) / 8);
        for (int j = 0; j < np; ++j) { unsigned char* p = ((unsigned char**)pv[0])[j]; if (!p || !rd(p + 0xD8 + 4 * idx, 4)) continue; sum += *(float*)(p + 0xD8 + 4 * idx); ++k; }
    }
    lua_pushnumber(s, k ? sum / k : 0); lua_pushinteger(s, k); return 2;
}
// game_text(id) -> text of the game in the current language (without replacements from ui.replace_text), 0.5.3
static int l_game_text(lua_State* s)
{
    int id = (int)luaL_checkinteger(s, 1);
    if (!g_lang || !g_origGS) { lua_pushnil(s); return 1; }
    wchar_t* w = TitleOf(id); if (!w) w = g_origGS(g_lang, id);
    if (!w) { lua_pushnil(s); return 1; }
    char u[1024]; u[0] = 0; WideCharToMultiByte(CP_UTF8, 0, w, -1, u, sizeof u, 0, 0); u[sizeof u - 1] = 0;
    lua_pushstring(s, u); return 1;
}
// debug_research_raw(name) -> hex of the first RS_STRIDE bytes (tests only)
// building_types("pattern") -> names of all loaded building types that contain the pattern (0.5.3); several patterns with |
static int l_building_types(lua_State* s)
{
    const char* m = luaL_optstring(s, 1, "");
    unsigned char* tb = *(unsigned char**)(g_exe + 0xA30AF0u); unsigned char* te = *(unsigned char**)(g_exe + 0xA30AF0u + 8);
    lua_newtable(s); int i = 0;
    if (!tb || te <= tb || (te - tb) % 0xE98) return 1;
    for (unsigned char* t = tb; t < te; t += 0xE98) {
        if (!rd(t, 0x100)) continue;
        char nm[257]; memcpy(nm, t, 256); nm[256] = 0;
        int fits = !*m; for (const char* q = m; *q && !fits; ) { char w[128]; size_t l = strcspn(q, "|"); if (l && l < sizeof w) { memcpy(w, q, l); w[l] = 0; fits = strstr(nm, w) != 0; } q += l; if (*q) ++q; }
        if (nm[0] && fits) { lua_pushstring(s, nm); lua_rawseti(s, -2, ++i); }
    }
    return 1;
}
// debug_menu("pattern") -> entries of the build menu whose building type contains the pattern: "group/entry main|var type" (0.5.3)
// Menu: groups exe+0xA2B888 (0xB0), group+0x50 entries (0x30), entry+0 tool shown, +8 variants, tool+0x48 type
static int l_debug_menu(lua_State* s)
{
    const char* m = luaL_optstring(s, 1, "");
    unsigned char* gb = *(unsigned char**)(g_exe + 0xA2B888u); unsigned char* ge = *(unsigned char**)(g_exe + 0xA2B888u + 8);
    lua_newtable(s); int n = 0;
    if (!gb || ge <= gb || (ge - gb) % 0xB0 || !rd(gb, (size_t)(ge - gb))) return 1;
    int gi = 0;
    for (unsigned char* g = gb; g < ge; g += 0xB0, ++gi) {
        unsigned char** iv = (unsigned char**)(g + 0x50);
        if (!iv[0] || iv[1] <= iv[0] || (iv[1] - iv[0]) % 0x30 || !rd(iv[0], (size_t)(iv[1] - iv[0]))) continue;
        int ii = 0;
        for (unsigned char* it = iv[0]; it < iv[1]; it += 0x30, ++ii) {
            unsigned char* tools[65]; int nt = 0;
            tools[nt++] = *(unsigned char**)it;
            unsigned char** v = (unsigned char**)(it + 8);
            if (v[0] && v[1] > v[0] && (v[1] - v[0]) <= 64 * 8 && rd(v[0], (size_t)(v[1] - v[0])))
                for (unsigned char** p = (unsigned char**)v[0]; p < (unsigned char**)v[1] && nt < 65; ++p) tools[nt++] = *p;
            for (int k = 0; k < nt; ++k) {
                unsigned char* d = tools[k]; unsigned char* t = (d && rd(d + 0x48, 8)) ? *(unsigned char**)(d + 0x48) : 0;
                if (!t || !rd(t, 64)) continue;
                char nm[65]; memcpy(nm, t, 64); nm[64] = 0;
                if (!strstr(nm, m)) continue;
                char z[160]; snprintf(z, sizeof z, "%d/%d %s %s", gi, ii, k == 0 ? "haupt" : "var", nm);
                lua_pushstring(s, z); lua_rawseti(s, -2, ++n);
            }
        }
    }
    return 1;
}
static int l_debug_research_raw(lua_State* s)
{
    int n; unsigned char* b = ResearchList(&n); const char* nm = luaL_checkstring(s, 1);
    for (int i = 0; b && i < n; ++i) if (!strcmp((char*)(b + i * RS_STRIDE), nm)) {
        static char hex[RS_STRIDE * 2 + 1]; unsigned char* r = b + i * RS_STRIDE;
        for (int k = 0; k < RS_STRIDE; ++k) snprintf(hex + 2 * k, 3, "%02x", r[k]);
        lua_pushstring(s, hex); return 1; }
    lua_pushnil(s); return 1;
}
static int l_debug_counts(lua_State* s)
{
    static const char* k[8] = { "tick", "factory_step", "productivity", "price_pass", "customs", "status_text", "customs_skipped", "economy" };
    lua_newtable(s); for (int i = 0; i < 8; ++i) { lua_pushinteger(s, (lua_Integer)g_cnt[i]); lua_setfield(s, -2, k[i]); }
    lua_pushinteger(s, (lua_Integer)g_massCapped); lua_setfield(s, -2, "mass_capped");
    return 1;
}
// mass_cap(on): mass cap on/off (default on) - tonnes out <= tonnes in
static int l_mass_cap(lua_State* s)
{
    if (!lua_isnone(s, 1)) g_massCap = lua_toboolean(s, 1);
    if (lua_isnumber(s, 2)) { double l = lua_tonumber(s, 2); g_massLimit = (l > 0.05 && l < 1.0) ? l : 1.0; }
    lua_pushboolean(s, g_massCap); lua_pushnumber(s, g_massLimit); return 2;
}
// debug_price_pass() -> runs the game's price pass now (through the rules), for testing
static int l_debug_price_pass(lua_State* s) { NeedGame(s); LeaveCriticalSection(&g_L); PriceDetour(World()); PriceFinalDetour(World()); EnterCriticalSection(&g_L); return 0; }

// ---------------------------------------------------------------- Lua: rules
static float OptNum(lua_State* s, int t, const char* k, float d) { lua_getfield(s, t, k); float v = lua_isnumber(s, -1) ? (float)lua_tonumber(s, -1) : d; lua_pop(s, 1); return v; }
static void OptStr(lua_State* s, int t, const char* k, char* out, int n) { lua_getfield(s, t, k); const char* v = lua_tostring(s, -1); out[0] = 0; if (v) { strncpy(out, v, n - 1); out[n - 1] = 0; } lua_pop(s, 1); }
static int MakeRule(lua_State* s, int t, int forceId, int save)
{
    char tg[32]; OptStr(s, t, "target", tg, sizeof tg);
    int z = -1; for (int i = 0; i < Z_N; ++i) if (!_stricmp(tg, kTarget[i])) z = i;
    if (z < 0) return luaL_error(s, "rule: unknown target \"%s\"", tg);
    int k = -1; for (int i = 0; i < MAXRULES; ++i) if (!g_rules[i].used) { k = i; break; }
    if (k < 0) return luaL_error(s, "rule: too many rules (%d)", MAXRULES);
    Rule* r = &g_rules[k]; memset(r, 0, sizeof *r);
    r->target = z; r->used = 1; r->save = save;
    OptStr(s, t, "resource", r->res, sizeof r->res); OptStr(s, t, "type", r->type, sizeof r->type);
    OptStr(s, t, "building", r->name, sizeof r->name); OptStr(s, t, "source", r->source, sizeof r->source);
    OptStr(s, t, "research", r->research, sizeof r->research); OptStr(s, t, "text", r->text, sizeof r->text);
    OptStr(s, t, "area", r->area, sizeof r->area); OptStr(s, t, "tag", r->tag, sizeof r->tag); r->tagBit = TagBit(r->tag, 1);
    r->kind = (int)OptNum(s, t, "kind", -1); r->category = (int)OptNum(s, t, "category", -1);
    r->eduBelow = OptNum(s, t, "education_below", -1); r->eduMin = OptNum(s, t, "education_min", -1);
    char cur[8]; OptStr(s, t, "currency", cur, sizeof cur); r->currency = !_stricmp(cur, "usd") ? 1 : !_stricmp(cur, "rub") ? 2 : 0;   // 1 = +0x58/+0x78 (dollars), 2 = +0x5C/+0x7C (roubles)
    char bd[8]; OptStr(s, t, "border", bd, sizeof bd); r->border = !_stricmp(bd, "west") ? 3 : !_stricmp(bd, "east") ? 4 : 0;
    lua_getfield(s, t, "set"); if (lua_isnumber(s, -1)) { r->hasSet = 1; r->set = (float)lua_tonumber(s, -1); } lua_pop(s, 1);
    r->mul = OptNum(s, t, "mul", 1); r->add = OptNum(s, t, "add", 0);
    float days = OptNum(s, t, "days", 0); r->until = days > 0 ? Today() + (days < 1 ? 1 : (int)days) - 1 : (int)OptNum(s, t, "until", 0);
    if (z == Z_STATUS && !r->text[0]) { r->used = 0; return luaL_error(s, "rule: status_text needs text"); }
    r->id = forceId > 0 ? forceId : g_nextId++;
    if (r->id >= g_nextId) g_nextId = r->id + 1;
    Invalidate();
    return r->id;
}
// saved with the game: save = true, or by default every rule with a duration (days)
static int l_rule(lua_State* s)
{
    luaL_checktype(s, 1, LUA_TTABLE);
    lua_getfield(s, 1, "save"); int sp = lua_isnil(s, -1) ? -1 : lua_toboolean(s, -1); lua_pop(s, 1);
    lua_getfield(s, 1, "days"); int timed = lua_isnumber(s, -1) && lua_tonumber(s, -1) > 0; lua_pop(s, 1);
    lua_pushinteger(s, MakeRule(s, 1, 0, sp >= 0 ? sp : timed)); return 1;
}
static int l_remove(lua_State* s)
{
    int id = (int)luaL_checkinteger(s, 1), hit = 0;
    for (int i = 0; i < MAXRULES; ++i) if (g_rules[i].used && g_rules[i].id == id) { g_rules[i].used = 0; hit = 1; }
    if (hit) Invalidate(); lua_pushboolean(s, hit); return 1;
}
static void PushRule(lua_State* s, Rule* r)
{
    lua_newtable(s);
#define SFIELD(c, k, v) if (c) { lua_pushstring(s, v); lua_setfield(s, -2, k); }
#define NFIELD(c, k, v) if (c) { lua_pushnumber(s, v); lua_setfield(s, -2, k); }
    lua_pushinteger(s, r->id); lua_setfield(s, -2, "id");
    lua_pushstring(s, kTarget[r->target]); lua_setfield(s, -2, "target");
    SFIELD(r->res[0], "resource", r->res) SFIELD(r->type[0], "type", r->type) SFIELD(r->name[0], "building", r->name)
    SFIELD(r->source[0], "source", r->source) SFIELD(r->tag[0], "tag", r->tag) SFIELD(r->area[0], "area", r->area) SFIELD(r->research[0], "research", r->research) SFIELD(r->text[0], "text", r->text)
    SFIELD(r->currency, "currency", r->currency == 1 ? "usd" : "rub") SFIELD(r->border, "border", r->border == 3 ? "west" : "east")
    NFIELD(r->kind >= 0, "kind", r->kind) NFIELD(r->category >= 0, "category", r->category)
    NFIELD(r->eduBelow >= 0, "education_below", r->eduBelow) NFIELD(r->eduMin >= 0, "education_min", r->eduMin)
    NFIELD(r->hasSet, "set", r->set) NFIELD(r->mul != 1, "mul", r->mul) NFIELD(r->add != 0, "add", r->add) NFIELD(r->until, "until", r->until)
    lua_pushboolean(s, r->save); lua_setfield(s, -2, "save");
}
static int l_rules(lua_State* s)
{
    lua_newtable(s); int k = 0;
    for (int i = 0; i < MAXRULES; ++i) if (g_rules[i].used) { PushRule(s, &g_rules[i]); lua_rawseti(s, -2, ++k); }
    return 1;
}
static int l_factors(lua_State* s)   // what the rules do to this building right now
{
    unsigned char* b = ToB(s, 1); Cache* c = GetCache(b); lua_newtable(s);
    if (!c) return 1;
    lua_pushnumber(s, c->pSet ? c->pVal : c->pMul); lua_setfield(s, -2, c->pSet ? "productivity_set" : "productivity_mul");
    if (c->pAdd) { lua_pushnumber(s, c->pAdd); lua_setfield(s, -2, "productivity_add"); }
    // 0.15.1: education the rules were chosen by, and the factor on productivity by source
    if (c->nw > 0) { lua_pushnumber(s, c->edu); lua_setfield(s, -2, "education"); }
    lua_newtable(s); unsigned char* t = TypeOf(b);
    for (int r = 0; t && r < MAXRULES; ++r) { Rule* x = &g_rules[r];
        if (!x->used || x->target != Z_PRODUCTIVITY || x->hasSet || x->mul == 1 || !RuleMatches(x, b, t, c->edu, c->nw > 0)) continue;
        const char* q = x->source[0] ? x->source : "?"; lua_getfield(s, -1, q); double m = lua_isnumber(s, -1) ? lua_tonumber(s, -1) : 1; lua_pop(s, 1);
        lua_pushnumber(s, m * x->mul); lua_setfield(s, -2, q); }
    lua_setfield(s, -2, "sources");
    // 0.17.0: every factor of every rule that acts on the building: { target, source, mul, resource }
    lua_newtable(s); int nd = 0;
    for (int r = 0; t && r < MAXRULES; ++r) { Rule* x = &g_rules[r];
        if (!x->used || !BuildingRule(x->target) || x->hasSet || x->mul == 1 || !RuleMatches(x, b, t, c->edu, c->nw > 0)) continue;
        int io = x->target == Z_OUTPUT || x->target == Z_INPUT; if (io && x->res[0]) { unsigned char* rec = Resource(x->res); if (!rec || !ListHas(t, x->target == Z_OUTPUT ? T_PROD : T_CONS, rec)) continue; }
        lua_newtable(s); lua_pushstring(s, kTarget[x->target]); lua_setfield(s, -2, "target"); lua_pushstring(s, x->source); lua_setfield(s, -2, "source"); lua_pushnumber(s, x->mul); lua_setfield(s, -2, "mul");
        if (io && x->res[0]) { lua_pushstring(s, x->res); lua_setfield(s, -2, "resource"); } lua_rawseti(s, -2, ++nd); }
    lua_setfield(s, -2, "details");
    lua_pushboolean(s, c->stop); lua_setfield(s, -2, "stopped");
    lua_pushboolean(s, c->customsClosed); lua_setfield(s, -2, "customs_closed");
    lua_pushnumber(s, c->machMul); lua_setfield(s, -2, "machine_wear_mul");
    lua_pushnumber(s, c->wearMul); lua_setfield(s, -2, "building_wear_mul");
    lua_pushnumber(s, c->lqSet ? c->lqVal : c->lqMul); lua_setfield(s, -2, c->lqSet ? "living_quality_set" : "living_quality_mul");
    if (c->status) { lua_pushstring(s, g_rules[c->status - 1].text); lua_setfield(s, -2, "status_text"); }
    for (int i = 0; i < c->nOut; ++i) { char k[64]; snprintf(k, sizeof k, "output_%s", (char*)c->out[i].rec); lua_pushnumber(s, c->out[i].hasSet ? c->out[i].set : c->out[i].mul); lua_setfield(s, -2, k); }
    for (int i = 0; i < c->nIn; ++i) { char k[64]; snprintf(k, sizeof k, "input_%s", (char*)c->in[i].rec); lua_pushnumber(s, c->in[i].hasSet ? c->in[i].set : c->in[i].mul); lua_setfield(s, -2, k); }
    return 1;
}

// ---------------------------------------------------------------- Lua: events
static const char* kEvents[] = { "day", "month", "year", "load", "research_done", "building_built", "construction_started", "building_window", "game_event", "weather", "day_length" };
static int AddEvent(lua_State* s, const char* name)
{
    luaL_checktype(s, 1, LUA_TFUNCTION);
    lua_getfield(s, LUA_REGISTRYINDEX, "events"); lua_getfield(s, -1, name);
    lua_pushvalue(s, 1); lua_rawseti(s, -2, (lua_Integer)lua_rawlen(s, -2) + 1);
    return 0;
}
static int l_on_day(lua_State* s) { return AddEvent(s, "day"); }
static int l_on_month(lua_State* s) { return AddEvent(s, "month"); }
static int l_on_day_length(lua_State* s) { return AddEvent(s, "day_length"); }      // 0.14.3
static int l_on_year(lua_State* s) { return AddEvent(s, "year"); }
static int l_on_load(lua_State* s) { return AddEvent(s, "load"); }
static int l_on_research_done(lua_State* s) { return AddEvent(s, "research_done"); }
static int l_on_building_built(lua_State* s) { return AddEvent(s, "building_built"); }
static int l_on_construction_started(lua_State* s) { return AddEvent(s, "construction_started"); }
static int l_on_building_window(lua_State* s) { return AddEvent(s, "building_window"); }
// pushes the argument (if any) once per handler via the callback
typedef void (*PushArg)(void* u);
static void Fire(const char* name, PushArg push, void* u)
{
    lua_getfield(L, LUA_REGISTRYINDEX, "events"); lua_getfield(L, -1, name);
    int n = (int)lua_rawlen(L, -1);
    for (int i = 1; i <= n; ++i) {
        lua_rawgeti(L, -1, i); int na = 0;
        char w[48]; snprintf(w, sizeof w, "on_%s", name);
        char what[80]; { lua_Debug ar; lua_pushvalue(L, -1); if (lua_getinfo(L, ">S", &ar)) snprintf(what, sizeof what, "on_%s %s:%d", name, ar.short_src, ar.linedefined); else snprintf(what, sizeof what, "on_%s", name); }
        if (push) { push(u); na = 1; }
        double t0 = QpcMs();
        Call(L, na, 0, w);
        if (strcmp(name, "building_window")) TimeNote(what, QpcMs() - t0);
    }
    lua_pop(L, 2);
}
static void PushResearchArg(void* u) { PushResearch(L, (unsigned char*)u); }
static void PushBuildingArg(void* u) { PushB(L, (unsigned char*)u); }

// ---------------------------------------------------------------- saving and loading of data (Ser: sandbox.c)
static void NeedSave(const char* dir); static void NeedFileRead(const char* dir);      // needs.c
static int SaveTo(const char* dir)                          // 0 = nothing written, an older file is still there
{
    char p[MAX_PATH * 2], tmp[MAX_PATH * 2]; snprintf(p, sizeof p, "%s\\lua.save.lua", dir); snprintf(tmp, sizeof tmp, "%s\\lua.save.tmp", dir);
    SerOut o; memset(&o, 0, sizeof o); FILE* f = o.f = fopen(tmp, "wb"); if (!f) { LOG("could not write %s", tmp); return 0; }
    fputs("-- WRSR Lua: data of this save (written automatically)\nreturn {\n", f);
    fputs("data=", f); lua_getglobal(L, "data"); Ser(L, -1, &o, 0); lua_pop(L, 1); fputs(",\n", f);
    fputs("building_data=", f); lua_getglobal(L, "building_data"); Ser(L, -1, &o, 0); lua_pop(L, 1); fputs(",\n", f);
    fputs("rules={\n", f);
    for (int i = 0; i < MAXRULES; ++i) if (g_rules[i].used && g_rules[i].save) { PushRule(L, &g_rules[i]); Ser(L, -1, &o, 0); lua_pop(L, 1); fputs(",\n", f); }
    fputs("},\n}\n", f); int bad = ferror(f); if (fclose(f)) bad = 1;
    if (o.back) LOG("data: %d reference(s) from a table back to itself or to a table around it - saved as nil", o.back);
    NeedSave(dir);
    if (o.n > SER_MAX) { DeleteFileA(tmp); LOG("data and building_data are larger than %d MB - NOT saved: %s", (int)(SER_MAX >> 20), p); return 0; }
    if (bad || !MoveFileExA(tmp, p, MOVEFILE_REPLACE_EXISTING)) { DeleteFileA(tmp); LOG("could not write %s", p); return 0; }
    LOG("saved: %s", p); return 1;
}
// 0.9.1: the game is saved before the first tick after loading (still paused): the Lua state still belongs to the world before.
// The files of the loaded save are copied as they are; from = NULL: new world without data, old files in the target folder go away.
static void SaveCarry(const char* from, const char* to, int quiet)
{
    static const char* const kFile[] = { "lua.save.lua", "needs.bin", "happiness.bin" };
    char a[MAX_PATH * 2], b[MAX_PATH * 2];
    if (from && GetFullPathNameA(from, sizeof a, a, NULL) && GetFullPathNameA(to, sizeof b, b, NULL) && !_stricmp(a, b)) { if (!quiet) LOG("saved before the first tick: %s keeps its data", to); return; }
    for (int i = 0; i < 3; ++i) {
        snprintf(b, sizeof b, "%s\\%s", to, kFile[i]); if (from) snprintf(a, sizeof a, "%s\\%s", from, kFile[i]);
        if (!from || GetFileAttributesA(a) == INVALID_FILE_ATTRIBUTES) DeleteFileA(b);
        else if (!CopyFileA(a, b, FALSE)) LOG("could not copy %s to %s", a, b); }
    if (quiet) return;
    if (from) LOG("saved before the first tick: data copied from %s to %s", from, to); else LOG("saved before the first tick of a new world: %s has no data", to);
}
static char g_loadDir[MAX_PATH * 2];                        // save that has been loaded (its workers.bin was read), until the first tick of its world
static int LoadTableC(lua_State* s)   // protected: the saved table is argument 1
{
    lua_getfield(s, 1, "data"); if (lua_istable(s, -1)) lua_setglobal(s, "data"); else lua_pop(s, 1);
    lua_getfield(s, 1, "building_data"); if (lua_istable(s, -1)) lua_setglobal(s, "building_data"); else lua_pop(s, 1);
    lua_getfield(s, 1, "rules");
    if (lua_istable(s, -1)) { int n = (int)lua_rawlen(s, -1), rules = lua_gettop(s);
        for (int i = 1; i <= n; ++i) {
            lua_rawgeti(s, rules, i); int top = lua_gettop(s);
            if (lua_istable(s, top)) { lua_getfield(s, top, "id"); int id = (int)lua_tointeger(s, -1); lua_pop(s, 1); MakeRule(s, top, id, 1); }
            lua_settop(s, rules); } }
    return 0;
}
static void LoadFrom(const char* dir)
{
    NeedFileRead(dir);
    char p[MAX_PATH * 2]; snprintf(p, sizeof p, "%s\\lua.save.lua", dir);
    if (GetFileAttributesA(p) == INVALID_FILE_ATTRIBUTES) { LOG("no lua.save.lua in %s - fresh data", dir); return; }
    if (luaL_loadfilex(L, p, "t") != LUA_OK || CountedCall(L, 0, 1, 200000000) != LUA_OK) { LOG("error loading %s: %s - copy kept as lua.save.bad.lua", p, lua_tostring(L, -1)); lua_pop(L, 1);
        char q[MAX_PATH * 2]; snprintf(q, sizeof q, "%s\\lua.save.bad.lua", dir); CopyFileA(p, q, FALSE); return; }
    if (lua_istable(L, -1)) {
        lua_pushcfunction(L, LoadTableC); lua_insert(L, -2);
        if (lua_pcall(L, 1, 0, 0) != LUA_OK) { LOG("error restoring %s: %s", p, lua_tostring(L, -1)); lua_pop(L, 1); }
    } else lua_pop(L, 1);
    LOG("loaded: %s", p);
}

// ---------------------------------------------------------------- state lifecycle
// 0.5.13: insert definitions from plugins/lua/research/*.lua into the text of research.ini. The game opens the file in one place
// (exe+0x310A60); there it gets the merged version plugins/lua/research/_merged.ini. The originals are never changed.
#include "research_add_lua.h"
static char* g_resText;                                    // text the game got last (for $WR_UNLOCK_BUILDING), otherwise 0
static struct { char name[48], picture_[48]; } g_resPic[256]; static int g_nResPic;
static char* ReadAll(const char* p)
{
    HANDLE f = CreateFileA(p, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL); if (f == INVALID_HANDLE_VALUE) return 0;
    DWORD n = GetFileSize(f, NULL), r = 0; char* t = n && n < (8u << 20) ? (char*)malloc(n + 1) : 0;
    if (t && ReadFile(f, t, n, &r, NULL) && r == n) t[r] = 0; else { free(t); t = 0; }
    CloseHandle(f); return t;
}
#include "mods_find.c"
// 0.9.2: a mod may bring a whole research.ini of its own: mods\\<mod>\\media_soviet\\research\\research.ini (the first one counts)
static int ModResearchIni(char* out, size_t n)
{
    static char m[64][MAX_PATH]; int k = ModList(m, 64);
    for (int i = 0; i < k; ++i) { snprintf(out, n, "%s\\mods\\%s\\media_soviet\\research\\research.ini", ModBase(m[i]), m[i]); if (GetFileAttributesA(out) != INVALID_FILE_ATTRIBUTES) return 1; }
    return 0;
}
static char* ReadResearchIni(void)
{
    char p[MAX_PATH * 2]; char* t = ModResearchIni(p, sizeof p) ? ReadAll(p) : 0;
    if (!t && H->structSize >= offsetof(TsmHost, vfsRoot) + sizeof(void*) && H->vfsRoot && H->vfsRoot[0]) { snprintf(p, sizeof p, "%s\\media_soviet\\research\\research.ini", H->vfsRoot); t = ReadAll(p); }
    if (!t) { char e[MAX_PATH]; GetModuleFileNameA((HMODULE)H->exeModule, e, sizeof e); char* s = strrchr(e, '\\'); if (s) *s = 0; snprintf(p, sizeof p, "%s\\media_soviet\\research\\research.ini", e); t = ReadAll(p); }
    return t;
}
static int FindInto(const char* rel, char names[][MAX_PATH], int n, int max)      // rel\*.lua, names relative to g_dir
{
    char pat[MAX_PATH * 2]; LuaPath(pat, sizeof pat - 8, rel); strcat(pat, "\\*.lua"); int a = n;
    WIN32_FIND_DATAA fd; HANDLE h = FindFirstFileA(pat, &fd);
    if (h != INVALID_HANDLE_VALUE) { do { if (n < max && !(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) { snprintf(names[n], MAX_PATH, "%s\\%s", rel, fd.cFileName); ++n; } } while (FindNextFileA(h, &fd)); FindClose(h); }
    qsort(names[a], n - a, MAX_PATH, (int(*)(const void*, const void*))_stricmp); return n;
}
static int ResearchFiles(char names[][MAX_PATH], int max)     // research\*.lua and mods\<mod>\research\*.lua
{
    int n = FindInto("research", names, 0, max); static char m[64][MAX_PATH]; int k = ModList(m, 64); char rel[MAX_PATH];
    for (int i = 0; i < k; ++i) { snprintf(rel, sizeof rel, "mods\\%s\\research", m[i]); n = FindInto(rel, names, n, max); }
    return n;
}
// __mod_load("mods\\x\\main.lua", environment) -> function or nil, error
static int l_mod_load(lua_State* s)
{
    const char* rel = luaL_checkstring(s, 1); char p[MAX_PATH * 2]; if (strstr(rel, "..")) return luaL_error(s, "bad path");
    LuaPath(p, sizeof p, rel);
    if (luaL_loadfilex(s, p, "t") != LUA_OK) { lua_pushnil(s); lua_insert(s, -2); return 2; }
    lua_pushvalue(s, 2); if (!lua_setupvalue(s, -2, 1)) lua_pop(s, 1);
    return 1;
}
static struct { int vk, isDown; } g_keys[48]; static int g_nKeys;
static int l_key_watch(lua_State* s)
{
    int vk = (int)luaL_checkinteger(s, 1); for (int i = 0; i < g_nKeys; ++i) if (g_keys[i].vk == vk) return 0;
    if (g_nKeys == 48) return luaL_error(s, "too many keys"); GetAsyncKeyState(vk); g_keys[g_nKeys].vk = vk; g_keys[g_nKeys++].isDown = 0; return 0;
}
static void KeyPoll(void)
{
    if (!g_nKeys || !L) return; DWORD pid = 0; GetWindowThreadProcessId(GetForegroundWindow(), &pid); int foreground_v = pid == GetCurrentProcessId();
    for (int i = 0; i < g_nKeys; ++i) {
        SHORT z = GetAsyncKeyState(g_keys[i].vk); int isDown = (z & 0x8000) != 0, fresh_v = (isDown && !g_keys[i].isDown) || (!isDown && !g_keys[i].isDown && (z & 1));
        g_keys[i].isDown = isDown; if (!fresh_v || !foreground_v) continue;
        lua_getglobal(L, "__key_pressed"); if (!lua_isfunction(L, -1)) { lua_pop(L, 1); return; }
        lua_pushinteger(L, g_keys[i].vk); Call(L, 1, 0, "on_key");
    }
}
#include "mods_lua.h"
static void Prelude(const unsigned char* t, size_t n, const char* name)
{
    char c[40]; snprintf(c, sizeof c, "=%s", name);
    if (luaL_loadbufferx(L, (const char*)t, n, c, "t") != LUA_OK) { LOG("%s: %s", name, lua_tostring(L, -1)); lua_pop(L, 1); } else Call(L, 0, 0, name);
}
static int DefRun(lua_State* s, const char* was, int nr)     // function is on top; nr return values
{
    int r = CountedCall(s, 0, nr, 20000000);
    if (r != LUA_OK) { const char* e = lua_tostring(s, -1); LOG("%s: %s", was, e ? e : "error"); lua_pop(s, 1); return 0; }
    return 1;
}
// 1 = the merged file is at out
static int ResearchMerge(char* out, size_t nout)
{
    static char names[128][MAX_PATH]; free(g_resText); g_resText = 0; g_nResPic = 0;
    int n = ResearchFiles(names, 128); if (!n) return 0;
    char* before_ = ReadResearchIni(); if (!before_) { LOG("research/: research.ini not readable - nothing added"); return 0; }
    lua_State* s = luaL_newstate(); int ok = 0; if (!s) { free(before_); return 0; }
    luaL_requiref(s, "_G", luaopen_base, 1); luaL_requiref(s, "table", luaopen_table, 1); luaL_requiref(s, "string", luaopen_string, 1);
    luaL_requiref(s, "math", luaopen_math, 1); luaL_requiref(s, "utf8", luaopen_utf8, 1); lua_settop(s, 0);
    Harden(s);
    lua_pushcfunction(s, l_log); lua_setglobal(s, "log"); lua_pushcfunction(s, l_log); lua_setglobal(s, "print");
    lua_pushboolean(s, 0); lua_setglobal(s, "WR_LIVE"); lua_pushstring(s, VERSION); lua_setglobal(s, "WRSR_LUA_VERSION");
    if (luaL_loadbufferx(s, (const char*)kResearchAdd, sizeof kResearchAdd, "=research_add", "t") == LUA_OK && DefRun(s, "research_add", 0)) {
        for (int i = 0; i < n; ++i) {
            char p[MAX_PATH * 2]; LuaPath(p, sizeof p, names[i]);
            if (luaL_loadfilex(s, p, "t") != LUA_OK) { LOG("%s: %s", names[i], lua_tostring(s, -1)); lua_pop(s, 1); continue; }
            DefRun(s, names[i], 0); lua_settop(s, 0);
        }
        lua_getglobal(s, "__research_merge"); lua_pushstring(s, before_);
        if (CountedCall(s, 1, 3, 200000000) != LUA_OK) LOG("research/: %s", lua_tostring(s, -1));
        else {
            for (int i = 1; lua_rawgeti(s, 2, i) == LUA_TSTRING; ++i) { LOG("research: %s", lua_tostring(s, -1)); lua_pop(s, 1); } lua_settop(s, 3);
            lua_pushnil(s);
            while (lua_next(s, 3)) { const char* a = lua_tostring(s, -2), *b = lua_tostring(s, -1);
                if (a && b && g_nResPic < 256 && strlen(a) < 48 && strlen(b) < 48) { strcpy(g_resPic[g_nResPic].name, a); strcpy(g_resPic[g_nResPic++].picture_, b); } lua_pop(s, 1); }
            size_t l = 0; const char* fresh_v = lua_isstring(s, 1) ? lua_tolstring(s, 1, &l) : 0;
            if (fresh_v) {
                snprintf(out, nout, "%s\\research", g_dir); CreateDirectoryA(out, NULL);                 // missing in a fresh installation
                snprintf(out, nout, "%s\\research\\_merged.ini", g_dir); DWORD w = 0;
                HANDLE f = CreateFileA(out, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
                if (f != INVALID_HANDLE_VALUE) { ok = WriteFile(f, fresh_v, (DWORD)l, &w, NULL) && w == l; CloseHandle(f); }
                if (ok) { g_resText = (char*)malloc(l + 1); if (g_resText) memcpy(g_resText, fresh_v, l + 1); } else LOG("research/: could not write %s", out);
            }
        }
    }
    lua_close(s); free(before_); return ok;
}
static int EndsPath(const char* p, const char* e)           // compare the end of a path, / and \ are the same
{
    size_t a = strlen(p), b = strlen(e); if (a < b) return 0; p += a - b;
    for (; *e; ++p, ++e) { char x = *p == '\\' ? '/' : *p, y = *e; if (x >= 'A' && x <= 'Z') x += 32; if (x != y) return 0; } return 1;
}
// redirect a path: research.ini -> merged version, missing picture of a new research -> picture of another one
static const char* ResRedirect(const char* p, const char* m, char* buf, size_t n)
{
    if (!p || !m || m[0] != 'r') return p;
    size_t l = strlen(p); if (l < 13 || l > n - 64) return p;
    if (EndsPath(p, "research/research.ini")) { if (ResearchMerge(buf, n)) return buf; if (!ModResearchIni(buf, n)) return p; LOG("research.ini of a mod is used: %s", buf); return buf; }
    if (!g_nResPic || _stricmp(p + l - 4, ".png")) return p;
    const char* s = p + l; while (s > p && s[-1] != '/' && s[-1] != '\\') --s;
    if (s - p < 9 || _strnicmp(s - 9, "research", 8)) return p;
    for (int i = 0; i < g_nResPic; ++i) { size_t k = strlen(g_resPic[i].name);
        if ((size_t)(p + l - 4 - s) == k && !strncmp(s, g_resPic[i].name, k)) { snprintf(buf, n, "%.*s%s.png", (int)(s - p), p, g_resPic[i].picture_); return buf; } }
    return p;
}
#include "resadd.c"
#include "layout_lua.h"
static int UiLayoutOk(void);      // ui.c
// run files with resource_add / research_add once more after loading, files of mods in the environment of their mod
static void RunDefs(char names[][MAX_PATH], int n, const char* was)
{
    for (int i = 0; i < n; ++i) {
        char p[MAX_PATH * 2]; LuaPath(p, sizeof p, names[i]);
        if (luaL_loadfilex(L, p, "t") != LUA_OK) { lua_pop(L, 1); continue; }      // the error is already in the log from the first pass
        if (!strncmp(names[i], "mods\\", 5)) {
            char m[64]; snprintf(m, sizeof m, "%.*s", (int)strcspn(names[i] + 5, "\\"), names[i] + 5);
            lua_getglobal(L, "__mod_env"); lua_pushstring(L, m);
            if (lua_pcall(L, 1, 1, 0) == LUA_OK) { if (!lua_setupvalue(L, -2, 1)) lua_pop(L, 1); } else lua_pop(L, 1);
        }
        if (Call(L, 0, 0, names[i])) LOG("%s loaded: %s", was, names[i]);
    }
}
static void RunScripts(void)
{
    lua_pushboolean(L, 1); lua_setglobal(L, "WR_LIVE");      // 0.5.13: research_add
    Prelude(kResearchAdd, sizeof kResearchAdd, "research_add");
    g_nKeys = 0; char key[16] = "F8"; { char ip[MAX_PATH * 2]; snprintf(ip, sizeof ip, "%s\\lua.ini", H->pluginDir); if (!GetPrivateProfileStringA("lua", "settings_key", "", key, sizeof key, ip)) H->configString("lua.ini", "lua", "settings_key", key, sizeof key, "F8"); }      // 0.6.0
    lua_pushstring(L, key); lua_setglobal(L, "SETTINGS_KEY");
    lua_pushcfunction(L, l_mod_load); lua_setglobal(L, "__mod_load"); lua_pushcfunction(L, l_key_watch); lua_setglobal(L, "__key_watch");
    Prelude(kMods, sizeof kMods, "mods");
    if (UiLayoutOk()) Prelude(kLayout, sizeof kLayout, "layout");                                             // 0.8.0
    lua_pushcfunction(L, l_resource_caption); lua_setglobal(L, "__resource_caption");                                // 0.7.1
    Prelude(kResourceAdd, sizeof kResourceAdd, "resource_add"); ModDirs();
    {   static char wn[64][MAX_PATH]; RunDefs(wn, GoodsFiles(wn, 64), "resource"); }                                 // goods first so that scripts can use them
    char pat[MAX_PATH]; snprintf(pat, sizeof pat, "%s\\*.lua", g_dir);
    WIN32_FIND_DATAA fd; HANDLE h = FindFirstFileA(pat, &fd);
    static char names[128][MAX_PATH]; int n = 0;
    if (h != INVALID_HANDLE_VALUE) { do { if (n < 128) strcpy(names[n++], fd.cFileName); } while (FindNextFileA(h, &fd)); FindClose(h); }
    qsort(names, n, MAX_PATH, (int(*)(const void*, const void*))_stricmp);
    for (int i = 0; i < n; ++i) {
        char p[MAX_PATH * 2]; LuaPath(p, sizeof p, names[i]);
        if (luaL_loadfilex(L, p, "t") != LUA_OK) { LOG("error in %s: %s", names[i], lua_tostring(L, -1)); lua_pop(L, 1); continue; }
        if (Call(L, 0, 0, names[i])) LOG("script loaded: %s", names[i]);
    }
    g_modReport = 1; n = ModList(names, 64); g_modReport = 0;
    for (int i = 0; i < n; ++i) { lua_getglobal(L, "__mod_run"); lua_pushstring(L, names[i]); char w[64]; snprintf(w, sizeof w, "mod %s", names[i]); if (Call(L, 1, 0, w)) LOG("mod loaded: %s", names[i]); }
    RunDefs(names, ResearchFiles(names, 128), "research");
}
#include "ui.c"
// ---------------------------------------------------------------- 0.5.5: medical researches of the game that do nothing or almost nothing
// lua.ini [lua]: fix_health_research = 1 (0 = off), first_aid_loss = 50 (% of the health loss while waiting),
// vitamins_pollution = 77 (% of the pollution at home that still acts with vitamins)
// 1. exe+0x315120 sets the same flag (world+0x11800) for hearth_attack_prevention as for stroke_prevention; exe+0x87BE00
//    also reads +0x117FF (n x 1.15). Only the offset of the write is corrected.
// 2. There the game looks for "fist_aid", but the research is called "first_aid": text corrected (16 bytes of room) -> flag +0x1180F.
//    The game never reads it; the stub at exe+0x874C0D uses it to reduce the health loss while waiting for the ambulance.
// 3. Vitamins (world+0x117FD): the stub at exe+0x4FC6BF reduces the pollution per home (+0x11B0, recalculated daily);
//    so they act on illness, health loss and life expectancy.
#define RVA_HEARTFLAG 0x3155D8u
#define RVA_FISTAID1  0x8F3B28u
#define RVA_FISTAID2  0x8F3B38u
#define RVA_WAITLOSS  0x874C0Du
#define RVA_HOMEPOLL  0x4FC6BFu
static int MedPoke(unsigned char* at, const void* data, int n)
{
    DWORD old; if (!VirtualProtect(at, n, PAGE_EXECUTE_READWRITE, &old)) return 0;
    memcpy(at, data, n); VirtualProtect(at, n, old, &old); FlushInstructionCache(GetCurrentProcess(), at, n); return 1;
}
// replace an 8-byte instruction at site by a jump into a near stub; c/k = stub without the jump back
static int MedStub(unsigned char* site, unsigned char* st, unsigned char* c, int k)
{
    c[k++] = 0xE9; int back = (int)((site + 8) - (st + k + 4)); memcpy(c + k, &back, 4); k += 4;
    if (!MedPoke(st, c, k)) return 0;
    unsigned char j[8] = { 0xE9, 0, 0, 0, 0, 0x90, 0x90, 0x90 }; int rel = (int)(st - (site + 5)); memcpy(j + 1, &rel, 4);
    return MedPoke(site, j, 8);
}
static float MedPct(const char* key, int def) { int v = LuaIni("lua", key, def); if (v < 0) v = 0; if (v > 100) v = 100; return v / 100.0f; }
static void MedInstall(void)
{
    if (!LuaIni("lua", "fix_health_research", 1)) { LOG("health research fixes off (lua.ini)"); return; }
    static const unsigned char hs[7] = { 0xC6,0x87,0x00,0x18,0x01,0x00,0x01 }, hn[7] = { 0xC6,0x87,0xFF,0x17,0x01,0x00,0x01 };
    unsigned char* a = g_exe + RVA_HEARTFLAG; int heart = 0, aid = 0, vit = 0;
    if (H->readablePtr(a, 7) && !memcmp(a, hs, 7)) heart = MedPoke(a, hn, 7);

    unsigned char* f1 = g_exe + RVA_FISTAID1, *f2 = g_exe + RVA_FISTAID2, *w = g_exe + RVA_WAITLOSS;
    static const char fs[16] = "fist_aid", fn[16] = "first_aid";
    // mulss xmm1, dword [rip+..] (0,07) ; davor divss xmm1, xmm8
    static const unsigned char ws[13] = { 0xF3,0x41,0x0F,0x5E,0xC8, 0xF3,0x0F,0x59,0x0D,0xA7,0xC5,0x0D,0x00 };
    if (H->readablePtr(f1, 16) && H->readablePtr(f2, 16) && H->readablePtr(w - 5, 13) && !memcmp(f1, fs, 16) && !memcmp(f2, fs, 16) && !memcmp(w - 5, ws, 13)) {
        unsigned char* st = (unsigned char*)H->allocNear(w, 64);
        if (st) {
            unsigned char c[64]; int k = 0;                     // constants: st+0 = 0.07; st+4 = share; code from st+8
            float v[2] = { *(float*)(g_exe + 0x9511BC), MedPct("first_aid_loss", 50) };
            static const unsigned char body[26] = {
                0xF3,0x0F,0x59,0x0D, 0,0,0,0,                   // mulss xmm1, [rip+0,07]
                0x41,0x80,0xBE, 0x0F,0x18,0x01,0x00, 0x00,      // cmp byte [r14+0x1180F], 0
                0x74,0x08,                                      // je +8
                0xF3,0x0F,0x59,0x0D, 0,0,0,0 };                 // mulss xmm1, [rip+share]
            memcpy(c, body, 26); k = 26;
            int d1 = -8 - 8, d2 = -8 - 26 + 4; memcpy(c + 4, &d1, 4); memcpy(c + 22, &d2, 4);
            if (MedPoke(st, v, 8) && MedStub(w, st + 8, c, k)) aid = MedPoke(f1, fn, 16) && MedPoke(f2, fn, 16);
        }
    }
    unsigned char* p = g_exe + RVA_HOMEPOLL;
    static const unsigned char ps[15] = { 0xF3,0x0F,0x11,0x96,0xB4,0x11,0x00,0x00, 0x48,0x8B,0x87,0xC0,0x1B,0x01,0x00 };   // movss [rsi+0x11B4],xmm2; mov rax,[rdi+0x11BC0]
    if (H->readablePtr(p, 15) && !memcmp(p, ps, 15)) {
        unsigned char* st = (unsigned char*)H->allocNear(p, 64);
        if (st) {
            unsigned char c[64]; int k = 0; float v[2] = { MedPct("vitamins_pollution", 77), 0 };
            static const unsigned char body[41] = {
                0x80,0xBF, 0xFD,0x17,0x01,0x00, 0x00,           // cmp byte [rdi+0x117FD], 0
                0x74,0x18,                                      // je +24
                0xF3,0x0F,0x10,0x86, 0xB0,0x11,0x00,0x00,       // movss xmm0, [rsi+0x11B0]
                0xF3,0x0F,0x59,0x05, 0,0,0,0,                   // mulss xmm0, [rip+share]
                0xF3,0x0F,0x11,0x86, 0xB0,0x11,0x00,0x00,       // movss [rsi+0x11B0], xmm0
                0xF3,0x0F,0x11,0x96, 0xB4,0x11,0x00,0x00 };     // movss [rsi+0x11B4], xmm2 (Original)
            memcpy(c, body, 41); k = 41; int d = -8 - 25; memcpy(c + 21, &d, 4);
            vit = MedPoke(st, v, 8) && MedStub(p, st + 8, c, k);
        }
    }
    LOG("health research: heart attack prevention %s, first aid %s, vitamins %s", heart ? "fixed" : "NOT patched", aid ? "active" : "NOT patched", vit ? "active" : "NOT patched");
}
// ---------------------------------------------------------------- 0.5.6: game_value(name [, value]) - single quantities the game calculates with
// Does not touch values of citizens: only factors/additions in formulas the game calculates itself. NewState sets everything back to neutral.
enum { GV_SICK, GV_EPID, GV_HEAL, GV_POLICE, GV_CRIME, GV_TOUR, GV_MONU, GV_RADIO, GV_SPORTH, GV_SPORTP, GV_PRICE, GV_QUAKE,
    GV_CWEAR, GV_EWEAR, GV_UFOOD, GV_UMEAT, GV_UCLOTH, GV_UELEC, GV_UALCO, GV_HOMEEL, GV_HOMEWA, GV_BUILDEL, GV_HEATING, GV_VWEAR, GV_FUEL, GV_AGING, GV_BIRTH, GV_LIFE, GV_ESCAPE, GV_SITE, GV_RAIN, GV_SNOW, GV_TEMP, GV_N };
static struct { const char* name; float def, lo, hi, val; int ok; } g_gv[GV_N] = {
    {"sickness", 1, 0.05f, 20, 1, 0},          // frequency of random illnesses (exe+0x87D33A)
    {"epidemics", 1, 0, 20, 1, 0},             // frequency of new epidemics (exe+0x4A9E0D, 1/1000 per day), 0 = none (events.c)
    {"hospital_healing", 1, 0, 20, 1, 0},      // healing of the seriously ill in hospital (exe+0x197970, 0.25 per day)
    {"police_speed", 1, 0.05f, 20, 1, 0},      // speed of investigations (exe+0x27106F)
    {"crime", 1, 0, 1, 1, 0},                  // share of attempts that are rolled at all (exe+0x870FB0)
    {"tourists", 1, 0, 10, 1, 0},              // tourists per arrival at customs (exe+0x19DDB0)
    {"monument_loyalty", 0, -50, 50, 0, 0},    // points on the loyalty limit of monuments (exe+0x14DDC6)
    {"broadcast_loyalty", 0, -50, 50, 0, 0},   // points on the limit of radio/TV (exe+0x4E887B)
    {"sport_health", 1, 0, 10, 1, 0},          // health gained by sport (daily plan exe+0x878270)
    {"sport_penalty", 1, 0, 10, 1, 0},         // penalties for missed sport
    {"price_events", 1, 0, 20, 1, 0},          // frequency of price jumps (exe+0x4A9E35, 1/200 per day), 0 = none
    {"earthquakes", 1, 0, 20, 1, 0},           // frequency of earthquakes (exe+0x4A9E55, 1/1200 per day), 0 = none
    {"clothes_wear", 1, 0, 20, 1, 0}, {"electronics_wear", 1, 0, 20, 1, 0},                              // from here on: values.c
    {"food_use", 1, 0.01f, 20, 1, 0}, {"meat_use", 1, 0.01f, 20, 1, 0}, {"clothes_use", 1, 0.01f, 20, 1, 0}, {"electronics_use", 1, 0.01f, 20, 1, 0}, {"alcohol_use", 1, 0.01f, 20, 1, 0},
    {"home_electricity", 1, 0.01f, 20, 1, 0}, {"home_water", 1, 0.01f, 20, 1, 0}, {"building_electricity", 1, 0.01f, 20, 1, 0}, {"heating", 1, 0.05f, 20, 1, 0},
    {"vehicle_wear", 1, 0, 20, 1, 0}, {"fuel_use", 1, 0, 20, 1, 0},
    {"aging", 1, 0, 20, 1, 0}, {"birth_rate", 1, 0, 20, 1, 0}, {"life_expectancy", 1, 0.5f, 5, 1, 0}, {"escape", 1, 0, 20, 1, 0},
    {"construction_speed", 1, 0.05f, 20, 1, 0},
    {"rain", 1, 0, 20, 1, 0}, {"snow", 1, 0, 20, 1, 0}, {"temperature", 0, -60, 60, 0, 0},              // weather.c, read there when the game rolls
};
static float* g_near;      // near variables: 0 illness factor of n, 1 healing per day, 2 units per day / speed, 3 monument +, 4 broadcast +
typedef unsigned long long (*t_Crime)(void* w, unsigned char* p, float x);
typedef int (*t_Tour)(void* w, unsigned char* b, float* a, float* c);
typedef void (*t_Plan)(void* w, unsigned char* p);
static t_Crime g_origCrime; static t_Tour g_origTour; static t_Plan g_origPlan;
static float GvRnd(void) { static unsigned s; if (!s) s = GetTickCount() | 1; s ^= s << 13; s ^= s >> 17; s ^= s << 5; return (s >> 8) / 16777216.0f; }
static unsigned long long CrimeDetour(void* w, unsigned char* p, float x)
{
    float f = g_gv[GV_CRIME].val; if (f < 1 && GvRnd() >= f) return 0;
    return g_origCrime(w, p, x);
}
static int TourDetour(void* w, unsigned char* b, float* a, float* c)
{
    int n = g_origTour(w, b, a, c); float f = g_gv[GV_TOUR].val;
    if (n <= 0 || f == 1) return n;
    float x = n * f; int k = (int)x; if (GvRnd() < x - k) ++k; return k;
}
#include "needs.c"
#include "water.c"
static int GvSig(unsigned rva, const void* s, int n); static int GvJump(unsigned rva, unsigned char* st, unsigned char* c, int k, int len); static int GvDisp(unsigned rvaDisp, float* v);
#include "values.c"
#include "titles.c"
static void PlanDetour(void* w, unsigned char* p)
{
    int hf = HappyFor(p); HSave hs; if (hf) HappyKeep(&hs, p);           // 0.9.0
    UseSave us; UseKeep(&us, p); g_origPlan(w, p); UseBack(&us, p); if (hf) HappyBack(&hs); NeedPlan((unsigned char*)w, p);
    float h = g_gv[GV_SPORTH].val, s = g_gv[GV_SPORTP].val;
    if ((h == 1 && s == 1) || !p || *(int*)(p + 0x71C) || *(int*)(p + 0x748)) return;
    int n = *(int*)(p + 0x110); if (n > 5) n = 5;
    for (int i = 0; i < n; ++i) {
        unsigned char* e = p + 0x80 * i; if (*(int*)(e + 0x120) != 6) continue;
        for (int k = 0; k < 5; ++k) {
            if (*(int*)(e + 0x130 + 4 * k) == 2 && *(float*)(e + 0x150 + 4 * k) > 0) *(float*)(e + 0x150 + 4 * k) *= h;
            *(float*)(e + 0x184 + 4 * k) *= s;
        }
    }
}
static void GvPush(int i)
{
    if (!g_gv[i].ok) return; float v = g_gv[i].val; if (i >= GV_CWEAR) { UsePush(i); return; }
    if (i == GV_SICK) g_near[0] = 1 / v;
    else if (i == GV_HEAL) g_near[1] = 0.25f * v;
    else if (i == GV_POLICE) g_near[2] = 60 / v;
    else if (i == GV_MONU) g_near[3] = v / 100;
    else if (i == GV_RADIO) g_near[4] = v / 100;
    else if ((i == GV_EPID || i == GV_PRICE || i == GV_QUAKE) && v > 0) {      // 1 : n per day; 0 is handled in EvRollDetour
        unsigned at = i == GV_EPID ? 0x4A9E0E : i == GV_PRICE ? 0x4A9E36 : 0x4A9E56; float day = i == GV_EPID ? 1000 : i == GV_PRICE ? 200 : 1200;
        int n = (int)(day / v + 0.5f); if (n < 1) n = 1; if (*(int*)(g_exe + at) != n) MedPoke(g_exe + at, &n, 4); }
}
static void GvReset(void) { for (int i = 0; i < GV_N; ++i) if (g_gv[i].val != g_gv[i].def) { g_gv[i].val = g_gv[i].def; GvPush(i); } }
static int GvSig(unsigned rva, const void* s, int n) { return H->readablePtr(g_exe + rva, n) && !memcmp(g_exe + rva, s, n); }
// jump to stub st; len = displaced bytes (>= 5)
static int GvJump(unsigned rva, unsigned char* st, unsigned char* c, int k, int len)
{
    unsigned char* site = g_exe + rva; int d;
    c[k++] = 0xE9; d = (int)((site + len) - (st + k + 4)); memcpy(c + k, &d, 4); k += 4;
    if (!MedPoke(st, c, k)) return 0;
    unsigned char j[16]; memset(j, 0x90, sizeof j); j[0] = 0xE9; d = (int)(st - (site + 5)); memcpy(j + 1, &d, 4);
    return MedPoke(site, j, len);
}
static int GvDisp(unsigned rvaDisp, float* v) { int d = (int)((unsigned char*)v - (g_exe + rvaDisp + 4)); return MedPoke(g_exe + rvaDisp, &d, 4); }
#include "events.c"
#include "weather.c"
#include "calendar.c"
#include "areas.c"
#include "lines_lua.c"
#include "kits.c"
#include "containers.c"
#include "ghosts.c"
// 0.13.4: a bug of the game. Technical services keep the buildings they serve in a list (+0xF90), and each of these knows its offices (+0xDA8). When such an
// office is demolished, exe+0x181190 empties its own list with exe+0x17ACB0, but that function does not touch +0xDA8 (only 0x1948E0 does). The buildings keep a
// pointer to memory that is free, and the next office that looks for work there reads it (exe+0x1B8320): crash some time later. The call for each
// building of the list goes through here now.
static void OfficeGone(void* w, unsigned char* office, unsigned char* served)
{
    if (served && office) ((void (*)(void*, void*))(g_exe + 0x111350))(office, served + 0xDA8);            // takes a pointer out of a list, nothing if it is not in it
    ((void (*)(void*, void*, void*))(g_exe + 0x17ACB0))(w, office, served);
}
static void OfficeInstall(void)
{
    static const unsigned char s[17] = { 0x4C,0x8B,0x87,0x90,0x0F,0x00,0x00, 0x4D,0x8B,0x04,0xD8, 0x48,0x8B,0xD7, 0x48,0x8B,0xCE }, er[1] = { 0xE8 };
    unsigned char* st = GvSig(0x181430, s, 17) && GvSig(0x181441, er, 1) ? (unsigned char*)H->allocNear(g_exe + 0x181000, 32) : 0, c[12] = { 0x48,0xB8 }; int d; DWORD old; void* fn = (void*)OfficeGone;
    memcpy(&d, g_exe + 0x181442, 4); if (!st || 0x181446 + d != 0x17ACB0 || !VirtualProtect(st, 32, PAGE_EXECUTE_READWRITE, &old)) { LOG("demolished technical services: not fixed"); return; }
    memcpy(c + 2, &fn, 8); c[10] = 0xFF; c[11] = 0xE0; memcpy(st, c, 12); FlushInstructionCache(GetCurrentProcess(), st, 12);      // mov rax, OfficeGone; jmp rax
    d = (int)(st - (g_exe + 0x181446)); LOG("demolished technical services: %s", MedPoke(g_exe + 0x181442, &d, 4) ? "fixed" : "not fixed");
}
static void GvInstall(void)
{
    static const unsigned char sSick[15] = { 0xFF,0x15,0xA8,0x5D,0x03,0x00, 0x99, 0xF7,0xFB, 0xF3,0x45,0x0F,0x10,0x8E,0xE0 };
    static const unsigned char sHeal[8] = { 0xF3,0x0F,0x10,0x3D,0x14,0x99,0x7B,0x00 };
    static const unsigned char sPol[8] = { 0xF3,0x0F,0x59,0x35,0xED,0x0F,0x6E,0x00 };
    static const unsigned char sMonu[7] = { 0x49,0x8B,0x87,0xC0,0x1B,0x01,0x00 };
    static const unsigned char sRadio[12] = { 0xF3,0x41,0x0F,0x10,0x82,0xE4,0x00,0x00,0x00, 0x0F,0x2F,0xC1 };
    static const unsigned char sCrime[17] = { 0x48,0x89,0x74,0x24,0x20,0x57,0x48,0x83,0xEC,0x50,0x83,0xBA,0x1C,0x07,0x00,0x00,0x00 };
    static const unsigned char sTour[14] = { 0x48,0x89,0x5C,0x24,0x18,0x56,0x41,0x56,0x41,0x57,0x48,0x83,0xEC,0x60 };
    static const unsigned char sPlan[20] = { 0x48,0x8B,0xC4,0x48,0x89,0x48,0x08,0x53,0x56,0x41,0x55,0x41,0x56,0x48,0x81,0xEC,0xF8,0x00,0x00,0x00 };
    unsigned char* m = (unsigned char*)H->allocNear(g_exe + 0x450000, 512); DWORD old;
    if (m && VirtualProtect(m, 512, PAGE_EXECUTE_READWRITE, &old)) {
        g_near = (float*)m; g_near[0] = 1; g_near[1] = 0.25f; g_near[2] = 60; g_near[3] = 0; g_near[4] = 0;
        unsigned char c[64]; int d;
        #define REL(at, tgt) do { d = (int)((unsigned char*)(tgt) - (st + (at) + 4)); memcpy(c + (at), &d, 4); } while (0)
        if (GvSig(0x87D33A, sSick, 15)) {
            unsigned char* st = m + 64; static const unsigned char b[25] = { 0x66,0x0F,0x6E,0xC3, 0x0F,0x5B,0xC0, 0xF3,0x0F,0x59,0x05,0,0,0,0, 0xF3,0x0F,0x2C,0xD8, 0xFF,0x15,0,0,0,0 };
            memcpy(c, b, 25); REL(11, &g_near[0]); REL(21, g_exe + 0x8B30E8); g_gv[GV_SICK].ok = GvJump(0x87D33A, st, c, 25, 6);
        }
        if (GvSig(0x14DDC6, sMonu, 7)) {
            unsigned char* st = m + 128; static const unsigned char b[8] = { 0xF3,0x0F,0x58,0x35,0,0,0,0 };   // addss xmm6, [addition]
            memcpy(c, b, 8); REL(4, &g_near[3]); memcpy(c + 8, sMonu, 7); g_gv[GV_MONU].ok = GvJump(0x14DDC6, st, c, 15, 7);
        }
        if (GvSig(0x4E887B, sRadio, 12)) {
            unsigned char* st = m + 192; static const unsigned char b[8] = { 0xF3,0x0F,0x58,0x0D,0,0,0,0 };   // addss xmm1, [addition]
            memcpy(c, b, 8); REL(4, &g_near[4]); memcpy(c + 8, sRadio, 9); g_gv[GV_RADIO].ok = GvJump(0x4E887B, st, c, 17, 9);
        }
        #undef REL
        if (GvSig(0x197970, sHeal, 8)) g_gv[GV_HEAL].ok = GvDisp(0x197974, &g_near[1]);
        if (GvSig(0x27106F, sPol, 8)) g_gv[GV_POLICE].ok = GvDisp(0x271073, &g_near[2]);
    }
    EvInstall(); WxInstall(); OfficeInstall(); AreasInstall();
    g_gv[GV_CRIME].ok = H->installInlineHook(g_exe + 0x870FB0, (void*)CrimeDetour, (void**)&g_origCrime, sCrime, sizeof sCrime, "lua crime roll") != 0;
    g_gv[GV_TOUR].ok = H->installInlineHook(g_exe + 0x19DDB0, (void*)TourDetour, (void**)&g_origTour, sTour, sizeof sTour, "lua tourist count") != 0;
    g_gv[GV_SPORTH].ok = g_gv[GV_SPORTP].ok = H->installInlineHook(g_exe + 0x878270, (void*)PlanDetour, (void**)&g_origPlan, sPlan, sizeof sPlan, "lua daily plan") != 0;
    UseInstall(); KitInstall(); CtInstall(); char t[512] = ""; int k = 0;
    for (int i = 0; i < GV_N; ++i) if (g_gv[i].ok) ++k; else { strcat(t, " "); strcat(t, g_gv[i].name); }
    LOG("game_value: %d of %d values available%s%s", k, GV_N, t[0] ? ", missing:" : "", t);
}
// ---------------------------------------------------------------- 0.5.7: two bugs of the game about cars (lua.ini [lua]: fix_car_loyalty = 1, fix_car_dealer = 1)
// 1. exe+0x87D530/53F/54E: loyalty target of car owners 0.085/0.08/0.075 by setting +0x5F0 (fallback next to it: 0.85).
//    The three load instructions now point to own values 0.85/0.80/0.75 (the game uses the constants elsewhere too).
// 2. exe+0x1E33D0: the car dealer compares every score with 10000 instead of the best one so far -> the last applicant wins.
//    The stub keeps the minimum in xmm6 and resets it for each car (ecx = 0).
static void CarInstall(void)
{
    static const unsigned char s0[8] = { 0xF3,0x0F,0x10,0x25,0xA4,0x3C,0x0D,0x00 }, s1[8] = { 0xF3,0x0F,0x10,0x25,0x89,0x3C,0x0D,0x00 }, s2[8] = { 0xF3,0x0F,0x10,0x25,0x76,0x3C,0x0D,0x00 };
    static const unsigned char sd[10] = { 0x41,0x0F,0x2F,0x34,0x91, 0x0F,0x47,0xC1, 0xFF,0xC1 };
    int wl = LuaIni("lua", "fix_car_loyalty", 1), wd = LuaIni("lua", "fix_car_dealer", 1), l = 0, d = 0; DWORD old;
    unsigned char* m = (wl || wd) ? (unsigned char*)H->allocNear(g_exe + 0x450000, 256) : 0;
    if (m && VirtualProtect(m, 256, PAGE_EXECUTE_READWRITE, &old)) {
        float* v = (float*)m; v[0] = 0.85f; v[1] = 0.80f; v[2] = 0.75f; v[3] = 10000.0f;
        if (wl && GvSig(0x87D530, s0, 8) && GvSig(0x87D53F, s1, 8) && GvSig(0x87D54E, s2, 8))
            l = GvDisp(0x87D534, &v[0]) && GvDisp(0x87D543, &v[1]) && GvDisp(0x87D552, &v[2]);
        if (wd && GvSig(0x1E33D0, sd, 10)) {
            unsigned char* st = m + 32, c[64]; int r;
            static const unsigned char b[27] = {
                0x85,0xC9,                              // test ecx, ecx
                0x75,0x08,                              // jne +8
                0xF3,0x0F,0x10,0x35, 0,0,0,0,           // movss xmm6, [10000]
                0x41,0x0F,0x2F,0x34,0x91,               // comiss xmm6, [r9+rdx*4]
                0x76,0x08,                              // jbe +8
                0x89,0xC8,                              // mov eax, ecx
                0xF3,0x41,0x0F,0x10,0x34,0x91 };        // movss xmm6, [r9+rdx*4]
            memcpy(c, b, 27); r = (int)((unsigned char*)&v[3] - (st + 12)); memcpy(c + 8, &r, 4);
            d = GvJump(0x1E33D0, st, c, 27, 8);
        }
    }
    LOG("car fixes: owner loyalty %s, dealer picks the best applicant %s", !wl ? "off (lua.ini)" : l ? "active" : "NOT patched", !wd ? "off (lua.ini)" : d ? "active" : "NOT patched");
}
// ---------------------------------------------------------------- 0.5.9: labs do research (lua.ini [lua]: lab_research = 3, 0 = off)
// University step exe+0x1969A0: progress = professors x staffing x $CITIZEN_ABLE_SERVE (type +0xA24) x share of research / ($COST x 60).
// Labs have 0 there (no students), so their research was always 0. For 0 the place now calculates with lab_research
// (3 like the universities of the game); the student places (+0xDDC) of such buildings stay 0.
static void LabInstall(void)
{
    static const unsigned char s0[8] = { 0x66,0x0F,0x6E,0x80,0x24,0x0A,0x00,0x00 }, s1[8] = { 0xF3,0x0F,0x11,0x8F,0xDC,0x0D,0x00,0x00 };
    int n = LuaIni("lua", "lab_research", 3), ok = 0; DWORD old;
    if (n <= 0) { LOG("lab research: off (lua.ini)"); return; }
    if (n > 100) n = 100;
    unsigned char* m = (unsigned char*)H->allocNear(g_exe + 0x196000, 256);
    if (m && VirtualProtect(m, 256, PAGE_EXECUTE_READWRITE, &old) && GvSig(0x196EA6, s0, 8) && GvSig(0x196EFC, s1, 8)) {
        unsigned char a[19] = {
            0x8B,0x80,0x24,0x0A,0x00,0x00,              // mov eax, [rax+0A24h]
            0x85,0xC0,                                  // test eax, eax
            0x75,0x05,                                  // jne +5
            0xB8, 0,0,0,0,                              // mov eax, n
            0x66,0x0F,0x6E,0xC0 };                      // movd xmm0, eax
        static const unsigned char b[34] = {
            0x48,0x8B,0x87,0x18,0x03,0x00,0x00,         // mov rax, [rdi+318h]
            0x83,0xB8,0x24,0x0A,0x00,0x00,0x00,         // cmp dword [rax+0A24h], 0
            0x75,0x03,                                  // jne +3
            0x0F,0x57,0xC9,                             // xorps xmm1, xmm1
            0xF3,0x0F,0x11,0x8F,0xDC,0x0D,0x00,0x00,    // movss [rdi+0DDCh], xmm1
            0x80,0xBF,0xBE,0x11,0x00,0x00,0x01 };       // cmp byte [rdi+11BEh], 1   (flags for the jne that follows)
        unsigned char c[64], d[64]; memcpy(a + 11, &n, 4); memcpy(c, a, 19); memcpy(d, b, 34);   // GvJump appends the jump back
        ok = GvJump(0x196EFC, m + 64, d, 34, 8) && GvJump(0x196EA6, m, c, 19, 8);   // first places, then research
    }
    LOG("lab research: %s (factor %d per professor)", ok ? "active" : "NOT patched", n);
}

// ---------------------------------------------------------------- 0.5.11: tie researches to a building
// Building type by pattern: "3856890137/" = type name starts like this, "/my_lab" = ends like this (whatever number the workshop item has), several with |
static int TypeFits(const char* n, const char* pat)
{
    size_t ln = strlen(n);
    while (*pat) { size_t l = strcspn(pat, "|"); if (l && (*pat == '/' ? ln >= l && !strncmp(n + ln - l, pat, l) : !strncmp(n, pat, l))) return 1; pat += l; if (*pat) ++pat; }
    return 0;
}
// research_only("wr_", "/my_lab"): researches whose name starts like this are only offered in buildings (kind 27) whose type name fits that -
// there from all fields; these buildings offer nothing else. Hook at exe+0x315A50(world, building): fills the list
// "Available research" world +0x11830 (vector of pointers). Conditions as in the original: +0x11C unlocked, +0x120 < 1, +0x128 free, +0x118 year.
#define RVA_AVAILRES 0x315A50u
typedef void (*t_Avail)(unsigned char* w, unsigned char* b);
static t_Avail g_origAvail; static struct { char pre[48], typeEnd[256]; } g_ronly[128]; static int g_nRonly;      // 0.5.13: a name with ! at the end = exactly this name
static struct { char name[64]; int n; char needs_[6][64]; } g_rreq[256]; static int g_nRreq;   // 0.5.13: research_requires
static int RonlyRes(const char* n)
{
    for (int i = 0; i < g_nRonly; ++i) {
        const char* p = g_ronly[i].pre; size_t l = strlen(p);
        if (p[l - 1] == '!' ? (!strncmp(n, p, l - 1) && !n[l - 1]) : !strncmp(n, p, l)) return i;
    }
    return -1;
}
static int RreqMissing(unsigned char* w, const char* n)                                  // is a requirement missing?
{
    unsigned char** r = (unsigned char**)(w + 0x11818);
    for (int i = 0; i < g_nRreq; ++i) if (!strcmp(g_rreq[i].name, n))
        for (int k = 0; k < g_rreq[i].n; ++k) for (unsigned char* q = r[0]; q + 0x138 <= r[1]; q += 0x138)
            if (!strcmp((char*)q, g_rreq[i].needs_[k]) && *(float*)(q + 0x120) < 1.0f) return 1;
    return 0;
}
static void AvailDetour(unsigned char* w, unsigned char* b)
{
    g_origAvail(w, b);
    unsigned char* t = b ? TypeOf(b) : 0; if ((!g_nRonly && !g_nRreq) || !t || Kind(t) != 27) return;
    const char* n = TName(t); int ownRooms = 0;
    for (int i = 0; i < g_nRonly; ++i) if (TypeFits(n, g_ronly[i].typeEnd)) ownRooms = 1;
    unsigned char*** v = (unsigned char***)(w + 0x11830); unsigned char** r = (unsigned char**)(w + 0x11818);
    if (!ownRooms) {                                                                    // other buildings: take out the tied researches
        unsigned char** z = v[0]; for (unsigned char** q = v[0]; q < v[1]; ++q) if (RonlyRes((char*)*q) < 0 && !RreqMissing(w, (char*)*q)) *z++ = *q;
        v[1] = z; return;
    }
    v[1] = v[0]; int curYear = *(int*)(w + 0x5BC);
    for (unsigned char* q = r[0]; q + 0x138 <= r[1]; q += 0x138) {
        int i = RonlyRes((char*)q); if (i < 0 || !TypeFits(n, g_ronly[i].typeEnd)) continue;
        if (!q[0x11C] || *(float*)(q + 0x120) >= 1.0f || *(void**)(q + 0x128) || (*(int*)(q + 0x118) >= 1 && *(int*)(q + 0x118) > curYear) || RreqMissing(w, (char*)q)) continue;
        if (v[1] == v[2]) ((void (*)(void*))(g_exe + 0x41E0))(v);                   // room as in the original (grows by one entry)
        if (v[1] == v[2]) break;
        *v[1]++ = q;
    }
}
static void AvailInstall(void)
{
    static const unsigned char s[15] = { 0x40,0x53, 0x55, 0x56, 0x48,0x83,0xEC,0x30, 0x48,0x8D,0x99,0x30,0x18,0x01,0x00 };
    if (!H->installInlineHook(g_exe + RVA_AVAILRES, (void*)AvailDetour, (void**)&g_origAvail, s, sizeof s, "lua research place")) { g_origAvail = 0; LOG("research list not hooked - research_only inactive"); }
}
static int l_research_only(lua_State* s)
{
    const char* a = luaL_checkstring(s, 1), *b = luaL_checkstring(s, 2);
    if (!g_origAvail || !a[0] || !b[0] || !strcmp(a, "!") || strlen(a) > 47 || strlen(b) > 255 || g_nRonly == 128) { lua_pushboolean(s, 0); return 1; }
    for (int i = 0; i < g_nRonly; ++i) if (!strcmp(g_ronly[i].pre, a) && !strcmp(g_ronly[i].typeEnd, b)) { lua_pushboolean(s, 1); return 1; }
    strcpy(g_ronly[g_nRonly].pre, a); strcpy(g_ronly[g_nRonly].typeEnd, b); ++g_nRonly; lua_pushboolean(s, 1); return 1;
}

// research_calendar("wr_") - 0.14.3: researches whose name starts like this progress by the calendar, also when a plugin stretches it
static int l_research_calendar(lua_State* s)
{
    const char* a = luaL_checkstring(s, 1); int ok = 1;
    if (!a[0] || strlen(a) > 47) ok = 0;
    else { int i = 0; while (i < g_nRcal && strcmp(g_rcal[i], a)) ++i; if (i == g_nRcal) { if (i == 16) ok = 0; else strcpy(g_rcal[g_nRcal++], a); } }
    lua_pushboolean(s, ok); return 1;
}

// research_requires("wr_a5", { "wr_a4", "steel_production" }) - 0.5.13: selectable only when all the researches named are done
static int l_research_requires(lua_State* s)
{
    const char* n = luaL_checkstring(s, 1); luaL_checktype(s, 2, LUA_TTABLE); int k = (int)lua_rawlen(s, 2);
    if (!g_origAvail || strlen(n) > 63 || k > 6) { lua_pushboolean(s, 0); return 1; }
    int i = 0; while (i < g_nRreq && strcmp(g_rreq[i].name, n)) ++i;
    if (i == 256) { lua_pushboolean(s, 0); return 1; }
    g_rreq[i].n = 0; strcpy(g_rreq[i].name, n);
    for (int j = 1; j <= k; ++j) { lua_rawgeti(s, 2, j); const char* v = lua_tostring(s, -1); if (v && strlen(v) < 64) strcpy(g_rreq[i].needs_[g_rreq[i].n++], v); lua_pop(s, 1); }
    if (i == g_nRreq) ++g_nRreq;
    lua_pushboolean(s, 1); return 1;
}
// research_material("wr_tx1", { fabric = 37.5, mcomponents = 37.5 }) - 0.5.12: total amount of the research, booked continuously; an empty table lifts it
static int l_research_material(lua_State* s)
{
    const char* n = luaL_checkstring(s, 1); luaL_checktype(s, 2, LUA_TTABLE); if (strlen(n) > 63) { lua_pushboolean(s, 0); return 1; }
    ResMat m; memset(&m, 0, sizeof m); strcpy(m.name, n); m.missing_ = -1; int ok = 1;
    lua_pushnil(s);
    while (lua_next(s, 2)) {
        unsigned char* rec = lua_type(s, -2) == LUA_TSTRING ? Resource(lua_tostring(s, -2)) : 0; double t = lua_tonumber(s, -1);
        if (!rec || m.n == 6) ok = 0; else if (t > 0) { m.rec[m.n] = rec; m.t[m.n++] = (float)t; }
        lua_pop(s, 1);
    }
    ResMat* z = ResMatOf(n); if (!z) { if (g_nrmat == 256) { lua_pushboolean(s, 0); return 1; } z = &g_rmat[g_nrmat]; *z = m; ++g_nrmat; } else *z = m;
    lua_pushboolean(s, ok); return 1;
}
// research_material_state("wr_tx1") -> missing good or nil, wanted and reached progress (sums since loading)
static int l_research_material_state(lua_State* s)
{
    ResMat* m = ResMatOf(luaL_checkstring(s, 1)); if (!m) return 0;
    int f = m->missing_; if (f >= 0 && f < m->n) lua_pushstring(s, (char*)m->rec[f]); else lua_pushnil(s);
    lua_pushnumber(s, m->will); lua_pushnumber(s, m->gotten); return 3;
}

// ---------------------------------------------------------------- 0.5.8: the game's storage display in windows that have none in the original
// show_storage("/my_lab" [, false]): buildings of kind 27 (university, labs) whose type name fits (TypeFits) show their storages with
// the same function as factories (exe+0x73CDB0). Inserted before the common end of the windows exe+0x72AC60 (power, water, ...);
// conditions and call as in the factory window exe+0x7DBA70..0x7DBCF5.
#define RVA_WINFOOT  0x72AC60u
#define RVA_STORDRAW 0x73CDB0u
typedef void (*t_WinFoot)(unsigned char* w, unsigned char* wnd, float* x, float* y);
typedef void (*t_StorDraw)(unsigned char* w, unsigned char* wnd, unsigned char* st, float* x, float* y, int a6, char a7, float a8, unsigned a9,
                           int a10, unsigned idx, float a12, float a13, float a14, char a15, char a16);
typedef int (*t_StorName)(int cls, int kind);
typedef void (*t_PrintL)(void* fm, void* font, float x, float y, unsigned col, const wchar_t* fmt, ...);
typedef const wchar_t* (*t_GetStr)(void* lang, int id);
static t_WinFoot g_origWinFoot; static t_PrintL g_printL; static t_GetStr g_getStr;
static char g_showStor[8][256]; static int g_nShowStor;
static void WinFootDetour(unsigned char* w, unsigned char* wnd, float* x, float* y)
{
    unsigned char* b = g_nShowStor && wnd ? *(unsigned char**)(wnd + 0x240) : 0;
    if (b && *(int*)(wnd + 0x248) == 0 && !UnderConstruction(b)) {
        unsigned char* t = TypeOf(b); const char* n = t ? TName(t) : ""; int an = 0;
        if (t && Kind(t) == 27) for (int i = 0; i < g_nShowStor; ++i) if (TypeFits(n, g_showStor[i])) an = 1;
        unsigned char** sv = (unsigned char**)(b + B_STORAGES);
        if (an && rd(sv, 16) && sv[0] && sv[1] > sv[0] && sv[1] - sv[0] <= ST_STRIDE * 64) {
            float dpi = *(float*)(g_exe + 0x9DC08C); void* font = *(void**)(g_exe + 0x9DF338), *fm = g_exe + 0x9E0FC0, *lang = g_exe + 0x9E15A0;
            t_StorName name = (t_StorName)(g_exe + 0x2BDAE0); float xs = *x; unsigned idx = 0;
            for (unsigned char* st = sv[0]; st < sv[1]; st += ST_STRIDE, ++idx) {
                int cls = *(int*)(st + ST_CLASS), kind = *(int*)(st + 0x88);
                if (cls == 9 || cls == 14 || (unsigned)(kind - 5) <= 1) continue;
                if (!w[9] && (idx == *(unsigned*)(t + 0xA48) || idx == *(unsigned*)(t + 0xA4C))) continue;
                if (!*(int*)(w + 0x5DC) && (unsigned)(cls - 15) <= 1) continue;
                *x = xs;
                const wchar_t* s = g_getStr(lang, name(cls, kind));
                if (st[0x84]) g_printL(fm, font, *x, *y, 0xFF990000, L"%ls (%ls):", s, g_getStr(lang, 0x7DF));
                else if (st[0x85]) g_printL(fm, font, *x, *y, 0xFF990000, L"%ls (%ls):", s, g_getStr(lang, 0x7E0));
                else g_printL(fm, font, *x, *y, 0xFF990000, L"%ls:", s);
                *y += dpi * *(float*)(g_exe + 0x951FF8);
                ((t_StorDraw)(g_exe + RVA_STORDRAW))(w, wnd, st, x, y, 0, 1, 0, 0xFFFFFFFFu, *(int*)(b + 0x9E8), idx, 0, 0, 0, st[0x84] == 0, 0);
            }
            *x = xs;
            static int reported; if (!reported) { reported = 1; LOG("show_storage: %s, %u storages, drawn by the game", n, idx); }
        }
    }
    g_origWinFoot(w, wnd, x, y);
}
static void StorageWinInstall(void)
{
    static const unsigned char s[14] = { 0x48,0x89,0x5C,0x24,0x10, 0x48,0x89,0x6C,0x24,0x18, 0x56, 0x57, 0x41,0x56 };
    HMODULE e = (HMODULE)H->engineModule;
    g_printL = (t_PrintL)GetProcAddress(e, "?PrintLeftUnicode@C3D_FONTMANAGER@@QEAAXPEAVC3D_FONT@@MMKPEB_WZZ");
    g_getStr = (t_GetStr)GetProcAddress(e, "?GetString@C3D_LANGUAGE@@QEAAPEA_WH@Z");
    if (!g_printL || !g_getStr || !H->installInlineHook(g_exe + RVA_WINFOOT, (void*)WinFootDetour, (void**)&g_origWinFoot, s, sizeof s, "lua window storages"))
        LOG("window footer not hooked - show_storage inactive");
}
// show_storage(start_of_type_name [, on]) -> true if the display is possible
static int l_show_storage(lua_State* s)
{
    const char* p = luaL_checkstring(s, 1); int an = lua_isnoneornil(s, 2) || lua_toboolean(s, 2);
    if (!g_origWinFoot || !p[0] || strlen(p) > 255) { lua_pushboolean(s, 0); return 1; }
    int i = 0; while (i < g_nShowStor && strcmp(g_showStor[i], p)) ++i;
    if (an && i == g_nShowStor) { if (i == 8) { lua_pushboolean(s, 0); return 1; } strcpy(g_showStor[g_nShowStor++], p); }
    if (!an && i < g_nShowStor) { memmove(g_showStor[i], g_showStor[i + 1], (g_nShowStor - i - 1) * sizeof g_showStor[0]); --g_nShowStor; }
    lua_pushboolean(s, 1); return 1;
}
// ---------------------------------------------------------------- 0.5.8: lines at the top of the factory window, below the status text next to the picture
// Call at exe+0x7D9884 (PrintLeftUnicode of the status text, r14 = building). First the efficiency from the section
// "Building maintenance" (exe+0x1C3070, only with maintenance and machines), then the lines from window_status(b, text [, colour]).
// lua.ini [lua]: top_efficiency = 1 adds the efficiency of the machines (default 0)
#define RVA_STATUSPRINT 0x7D9884u
typedef float (*t_BVal)(void* w, unsigned char* b);
static struct { unsigned char* b; unsigned col; wchar_t txt[96]; } g_top[64];
static int g_nTop, g_topEff; static SRWLOCK g_topLock = SRWLOCK_INIT; /* Lua writes_v im Rechen-Thread, gezeichnet wird im anderen */ static unsigned char** g_topB;      // near variable: r14 at the call
static void StatusPrintDetour(void* fm, void* font, float x, float y, unsigned col, wchar_t* txt)
{
    g_printL(fm, font, x, y, col, txt);                               // as in the original (there the text is the format at the same time)
    unsigned char* b = *g_topB; if (!b || !txt) return;
    float row_ = 20.0f * *(float*)(g_exe + 0x9DC08C); int n = 1, fresh_v = 0, len = 0;
    for (; txt[len] && len < 2000; ++len) ;
    int tail = len; while (tail > 0 && (txt[tail - 1] == L'\n' || txt[tail - 1] == L' ')) --tail;      // an error text ends with a line break
    for (int i = 0; i < tail; ++i) if (txt[i] == L'\n') ++n;
    unsigned char* w = World(), *t = TypeOf(b);
    if (g_topEff && t && *(int*)(w + 0x5E4) > 0 && b[0xEB2] && t[0xA01] && *(float*)(t + 0xA08) > 0) {
        float e = ((t_BVal)(g_exe + 0x1C3070))(w, b);
        if (e >= 0) { g_printL(fm, font, x, y + row_ * (n + fresh_v), e < 0.75f ? 0xFF990000 : 0xFF505050, L"%ls: %.0f%%", g_getStr(g_exe + 0x9E15A0, 4146), (double)(e * 100)); ++fresh_v; }
    }
    AcquireSRWLockShared(&g_topLock);
    for (int i = 0; i < g_nTop; ++i) if (g_top[i].b == b) { g_printL(fm, font, x, y + row_ * (n + fresh_v), g_top[i].col, L"%ls", g_top[i].txt); ++fresh_v; }
    ReleaseSRWLockShared(&g_topLock);
    // error messages are in a buffer of the caller, afterwards the game measures their height: count the room for our lines
    if (fresh_v && col == 0xFF990000 && len < 200) { for (int i = 0; i < fresh_v && i < 4; ++i) { txt[len++] = L'\n'; txt[len++] = L' '; } txt[len] = 0; }
}
static void StatusTopInstall(void)
{
    static const unsigned char s[13] = { 0xFF,0x15,0x96,0x80,0x0D,0x00, 0x41,0x83,0xBE,0xEC,0x0D,0x00,0x00 };
    g_topEff = LuaIni("lua", "top_efficiency", 0) != 0; DWORD old;
    unsigned char* m = g_printL && g_getStr && GvSig(RVA_STATUSPRINT, s, 13) ? (unsigned char*)H->allocNear(g_exe + RVA_STATUSPRINT, 64) : 0;
    if (!m || !VirtualProtect(m, 64, PAGE_EXECUTE_READWRITE, &old)) { LOG("status text of the factory window not hooked - window_status inactive"); return; }
    unsigned char c[21] = { 0x4C,0x89,0x35,0,0,0,0, 0xFF,0x25,0,0,0,0 }; int d = (int)(m - (m + 16 + 7));   // mov [m], r14; jmp [rip+0]
    memcpy(c + 3, &d, 4); void* f = (void*)StatusPrintDetour; memcpy(c + 13, &f, 8);
    memset(m, 0, 16);
    unsigned char j[6] = { 0xE8,0,0,0,0,0x90 }; d = (int)((m + 16) - (g_exe + RVA_STATUSPRINT + 5)); memcpy(j + 1, &d, 4);
    if (!MedPoke(m + 16, c, 21)) return;
    g_topB = (unsigned char**)m;
    if (!MedPoke(g_exe + RVA_STATUSPRINT, j, 6)) { g_topB = 0; LOG("status text of the factory window not patched"); }
}
// window_status(b, text [, "#RRGGBB"]) -> true; text nil = remove the line. One line per building, next to its picture
static int l_window_status(lua_State* s)
{
    unsigned char* b = ToB(s, 1); int i = 0;
    if (!g_topB) { lua_pushboolean(s, 0); return 1; }
    int undo_ = lua_isnoneornil(s, 2); const char* t = undo_ ? 0 : luaL_checkstring(s, 2), *f = luaL_optstring(s, 3, "#505050");
    AcquireSRWLockExclusive(&g_topLock);
    while (i < g_nTop && g_top[i].b != b) ++i;
    if (undo_) { if (i < g_nTop) g_top[i] = g_top[--g_nTop]; ReleaseSRWLockExclusive(&g_topLock); lua_pushboolean(s, 1); return 1; }
    if (i == g_nTop) { if (g_nTop == 64) { memmove(g_top, g_top + 1, 63 * sizeof g_top[0]); i = 63; } else ++g_nTop; }
    g_top[i].b = b; g_top[i].col = 0xFF000000u | (unsigned)strtoul(f[0] == '#' ? f + 1 : f, 0, 16);
    if (!MultiByteToWideChar(CP_UTF8, 0, t, -1, g_top[i].txt, 96)) g_top[i].txt[95] = 0;
    ReleaseSRWLockExclusive(&g_topLock);
    lua_pushboolean(s, 1); return 1;
}
// 0.5.8: list of goods (exe+0x803460) with a swapped 5th parameter, see FactoryWinDetour in part_a.c
static void FactoryWinInstall(void)
{
    static const unsigned char si[14] = { 0x48,0x8B,0xC4, 0x48,0x89,0x58,0x20, 0x55, 0x56, 0x57, 0x41,0x54, 0x41,0x55 };
    unsigned char* m = (unsigned char*)H->allocNear(g_exe + RVA_ITEMLIST, 128); DWORD old;
    if (!m || !VirtualProtect(m, 128, PAGE_EXECUTE_READWRITE, &old)) { LOG("factory window: no memory - original amounts shown"); return; }
    memset(m, 0, 40);                                    // [0..3] = Zeigertausch, [4] = Trampolin
    unsigned char* st = m + 48, c[64]; int k = 0;
    #define R4(tgt) do { int d_ = (int)((m + 8 * (tgt)) - (st + k + 4)); memcpy(c + k, &d_, 4); k += 4; } while (0)
    static const unsigned char a1[5] = { 0x48,0x8B,0x44,0x24,0x28 };           // mov rax, [rsp+0x28]
    memcpy(c + k, a1, 5); k += 5;
    for (int i = 0; i < 2; ++i) {
        c[k++] = 0x48; c[k++] = 0x3B; c[k++] = 0x05; R4(2 * i);                 // cmp rax, [old]
        c[k++] = 0x75; c[k++] = 12;                                            // jne +12
        c[k++] = 0x48; c[k++] = 0x8B; c[k++] = 0x05; R4(2 * i + 1);             // mov rax, [new]
        c[k++] = 0x48; c[k++] = 0x89; c[k++] = 0x44; c[k++] = 0x24; c[k++] = 0x28;   // mov [rsp+0x28], rax
    }
    c[k++] = 0xFF; c[k++] = 0x25; R4(4);                                        // jmp [Trampolin]
    #undef R4
    if (!MedPoke(st, c, k)) return;
    if (!H->installInlineHook(g_exe + RVA_ITEMLIST, st, (void**)&g_origItemList, si, sizeof si, "lua item list")) { LOG("factory window: item list not hooked - original amounts shown"); return; }
    *(void**)(m + 32) = g_origItemList;
    if (!H->installInlineHook(g_exe + RVA_FACTORYWIN, (void*)FactoryWinDetour, (void**)&g_origFactoryWin, kProdSig, sizeof kProdSig, "lua factory window")) { LOG("factory window not hooked - original amounts shown"); return; }
    static const unsigned char sw[21] = { 0x40,0x56, 0x41,0x55, 0x41,0x56, 0x41,0x57, 0x48,0x83,0xEC,0x58, 0x4D,0x8B,0xF1, 0x4D,0x8B,0xF8, 0x4C,0x8B,0xEA };
    if (!H->installInlineHook(g_exe + 0x193D10, (void*)PlanWarnDetour, (void**)&g_origPlanWarn, sw, sizeof sw, "lua factory warnings")) LOG("factory window: warnings not hooked");
    ((unsigned long long*)m)[0] = ((unsigned long long*)m)[2] = 1;   // off: not a valid pointer (0 would occur as a parameter)
    g_listSwap = (unsigned char**)m;
}
// game_value(name) -> value; game_value(name, value) sets it; nil if the place in the game was not found. game_value() -> table of all values
static int l_game_value(lua_State* s)
{
    if (lua_gettop(s) == 0) { lua_newtable(s); for (int i = 0; i < GV_N; ++i) if (g_gv[i].ok) { lua_pushnumber(s, g_gv[i].val); lua_setfield(s, -2, g_gv[i].name); } return 1; }
    const char* n = luaL_checkstring(s, 1);
    for (int i = 0; i < GV_N; ++i) if (!strcmp(n, g_gv[i].name)) {
        if (!g_gv[i].ok) { lua_pushnil(s); return 1; }
        if (!lua_isnoneornil(s, 2)) {
            float v = (float)luaL_checknumber(s, 2); if (!(v >= g_gv[i].lo)) v = g_gv[i].lo; if (v > g_gv[i].hi) v = g_gv[i].hi;
            if (v != g_gv[i].val) { g_gv[i].val = v; GvPush(i); }
        }
        lua_pushnumber(s, g_gv[i].val); return 1;
    }
    return luaL_error(s, "game_value: unknown name '%s'", n);
}
static const luaL_Reg kFuncs[] = {
    {"print", l_print}, {"log", l_log},
    {"buildings", l_buildings}, {"building", l_building}, {"take", l_take}, {"research_only", l_research_only}, {"areas", l_areas}, {"hide_city_stats", l_hide_city_stats}, {"construction_kit", l_construction_kit}, {"construction_kits", l_construction_kits}, {"container_supply", l_container_supply}, {"container_supplies", l_container_supplies}, {"container_offers", l_container_offers}, {"container_offices", l_container_offices}, {"container_orders", l_container_orders}, {"container_facility", l_container_facility}, {"calendar_stretch", l_calendar_stretch}, {"research_calendar", l_research_calendar}, {"research_requires", l_research_requires}, {"research_material", l_research_material}, {"research_material_state", l_research_material_state}, {"take_connected", l_take_connected}, {"customs_only", l_customs_only}, {"service_register", l_service_register}, {"profile_start", l_profile_start}, {"profile_stop", l_profile_stop}, {"stats", l_stats}, {"timings", l_timings}, {"building_tag", l_building_tag}, {"tag_count", l_tag_count}, {"tag_prune", l_tag_prune}, {"service_job", l_service_job}, {"service_state", l_service_state}, {"service_running", l_service_running}, {"service_debug", l_service_debug}, {"customs_stats", l_customs_stats}, {"put", l_put},
    {"resource", l_resource}, {"resources", l_resources}, {"produced", l_produced}, {"change_base_price", l_change_base_price},
    {"research", l_research}, {"research_list", l_research_list}, {"research_set", l_research_set}, {"loans", l_loans},
    {"notify", l_notify}, {"book", l_book}, {"debug_counts", l_debug_counts}, {"debug_research_raw", l_debug_research_raw}, {"citizens_status_add", l_citizens_status_add}, {"debug_person_floats", l_debug_person_floats}, {"consumed", l_consumed}, {"mass_cap", l_mass_cap}, {"uneducated_work", l_uneducated_work}, {"debug_set_education", l_debug_set_education}, {"debug_people", l_debug_people}, {"debug_set_day", l_debug_set_day}, {"debug_mem", l_debug_mem}, {"debug_dump_vtype", l_debug_dump_vtype}, {"debug_type_mem", l_debug_type_mem}, {"debug_type_f", l_debug_type_f}, {"debug_type_i", l_debug_type_i}, {"debug_type_b", l_debug_type_b}, {"debug_price_pass", l_debug_price_pass},
    {"building_types", l_building_types}, {"water_supply", l_water_supply}, {"water_supply_info", l_water_supply_info}, {"cesspit", l_cesspit}, {"citizens_status_avg", l_citizens_status_avg}, {"game_text", l_game_text}, {"building_title", l_building_title}, {"vehicle_title", l_vehicle_title}, {"debug_menu", l_debug_menu}, {"debug_stats", l_debug_stats}, {"game_value", l_game_value}, {"on_game_event", l_on_game_event}, {"game_event_start", l_game_event_start}, {"game_event_stop", l_game_event_stop}, {"game_events", l_game_events}, {"weather", l_weather}, {"__weather_start", l_weather_start}, {"__weather_until", l_weather_until}, {"weather_stop", l_weather_stop}, {"road_snow", l_road_snow}, {"on_weather", l_on_weather}, {"vehicle_types", l_vehicle_types}, {"vehicle_set", l_vehicle_set}, {"need_add", l_need_add}, {"need_set", l_need_set}, {"need_info", l_need_info}, {"need_list", l_need_list}, {"happiness_model", l_happiness_model}, {"happiness_info", l_happiness_info}, {"debug_supply", l_debug_supply}, {"__layout_dirty", l_layout_dirty}, {"__window_names", l_window_names}, {"debug_need_shop", l_debug_need_shop}, {"debug_need_people", l_debug_need_people}, {"show_storage", l_show_storage}, {"window_status", l_window_status}, {"rule", l_rule}, {"remove", l_remove}, {"rules", l_rules}, {"factors", l_factors}, {"factory_lines", l_factory_lines}, {"line_shares", l_line_shares}, {"line_info", l_line_info},
    {"on_day", l_on_day}, {"on_month", l_on_month}, {"on_day_length", l_on_day_length}, {"on_year", l_on_year}, {"on_load", l_on_load},
    {"on_research_done", l_on_research_done}, {"on_building_built", l_on_building_built}, {"on_construction_started", l_on_construction_started}, {"on_building_window", l_on_building_window},
    {0, 0}
};
static void NewState(void)
{
    if (L) lua_close(L);
    memset(g_rules, 0, sizeof g_rules); g_nextId = 1; TagsClear(); Invalidate();
    g_resLastN = -1; g_nDone = 0; g_nNew = 0; g_nwear = 0;
    g_calLast = -1; g_calSum = g_dtSum = g_calPrev = 0; g_dayLenNew = g_dayKnown = 0; CalReset();
    g_nTop = 0; g_nShowStor = 0; g_nRonly = 0; g_nRcal = 0; g_nNoStats = 0; g_nKit = g_nKitUsed = 0; CtReset(); g_nTitle = 0; g_nrmat = 0; g_nRreq = 0;                // 0.5.8: scripts register again on loading
    LinesReset(); g_nOnly = 0; g_hpMeat = 0; g_hpTest = 0; g_hpFast = 1;
    g_hp.on = 0; g_hp.speed = 0; free(g_hpFile.d); g_hpFile.d = 0; g_hpFile.n = 0;   // 0.9.0
    WaterReset();
    g_nneed = 0; g_needHome = 0; NeedHomeReset(); free(g_needFile.d); g_needFile.d = 0; g_needFile.n = 0;   // 0.7.0: need_add registers again on loading
    WxReset(); GvReset(); VehReset();          // 0.5.6: game_value neutral; vehicle types as in the game
    g_unedu.on = 0;                 // scripts switch it on again on loading
    g_massCap = 1; g_massLimit = 1.0;
    L = luaL_newstate();
    // safe subset of the standard libraries: no io, os, debug, package
    luaL_requiref(L, "_G", luaopen_base, 1); luaL_requiref(L, "table", luaopen_table, 1);
    luaL_requiref(L, "string", luaopen_string, 1); luaL_requiref(L, "math", luaopen_math, 1);
    luaL_requiref(L, "utf8", luaopen_utf8, 1); luaL_requiref(L, "coroutine", luaopen_coroutine, 1);
    lua_settop(L, 0);
    Harden(L);
    for (const luaL_Reg* f = kFuncs; f->name; ++f) { lua_pushcfunction(L, f->func); lua_setglobal(L, f->name); }
    luaL_newmetatable(L, MT_B);
    lua_pushcfunction(L, b_index); lua_setfield(L, -2, "__index");
    lua_pushcfunction(L, b_tostring); lua_setfield(L, -2, "__tostring");
    lua_pushcfunction(L, b_eq); lua_setfield(L, -2, "__eq");
    lua_pushliteral(L, "building"); lua_setfield(L, -2, "__metatable");      // 0.9.1: scripts cannot reach the metatable
    lua_pop(L, 1);
    lua_newtable(L); lua_newtable(L); lua_pushcfunction(L, world_index); lua_setfield(L, -2, "__index"); lua_setmetatable(L, -2); lua_setglobal(L, "world");
    lua_newtable(L);
    for (int i = 0; i < (int)(sizeof kEvents / sizeof *kEvents); ++i) { lua_newtable(L); lua_setfield(L, -2, kEvents[i]); }
    lua_setfield(L, LUA_REGISTRYINDEX, "events");
    lua_newtable(L); lua_setglobal(L, "data");
    lua_newtable(L); lua_setglobal(L, "building_data");
    lua_pushstring(L, VERSION); lua_setglobal(L, "WRSR_LUA_VERSION");
    if (g_ui) g_ui->clearAll();         // own windows belong to the old state
    UiOpen(L);
}
// scripts changed: rebuild the state as on loading (data/building_data/saved rules stay)
static void ReloadState(void)
{
    char tmp[MAX_PATH]; snprintf(tmp, sizeof tmp, "%s\\_reload", g_dir); CreateDirectoryA(tmp, 0);
    if (!SaveTo(tmp)) { LOG("Lua not reloaded - the data could not be saved"); return; }
    NewState();
    LoadFrom(tmp);
    RunScripts();
    Fire("load", 0, 0);
    LOG("Lua reloaded");
}

// ---------------------------------------------------------------- save/load detection (stats.ini)
typedef FILE* (__cdecl* t_fopen)(const char*, const char*); static t_fopen o_fopen;
typedef errno_t (__cdecl* t_fopen_s)(FILE**, const char*, const char*); static t_fopen_s o_fopen_s;
// 0.9.1: compressed saves (.zip) go through media_soviet/terrain_reload: the game writes the files there and packs the folder,
// for loading it unpacks the zip there.
static int IsSavePath(const char* path) { return strstr(path, "save") || strstr(path, "terrain_reload"); }
static int SaveDirOf(const char* path, char* dir, size_t n)
{
    if (!path) return 0; size_t len = strlen(path);
    if (len < 10 || _stricmp(path + len - 9, "stats.ini")) return 0;
    if (!IsSavePath(path)) return 0;
    snprintf(dir, n, "%.*s", (int)(len - 10), path); return 1;
}
// 0.7.1: if a good used by the save is missing, the game crashes while reading the buildings; the loader only warns afterwards (stats.ini).
// So this happens here, when buildings.bin is opened: compare the save's list of goods (tesmioloader.save.ini) with the current one.
static void GoodsMissing(const char* path, size_t l)
{
    static DWORD seenAt; static char seenDir[MAX_PATH * 2]; char dir[MAX_PATH * 2], ini[MAX_PATH * 2], abs[MAX_PATH * 3], list[MAX_PATH * 2], buf[8192], z[8]; wchar_t missingNames[600] = L""; int n = 0;
    snprintf(dir, sizeof dir, "%.*s", (int)(l - 14), path); if (!strcmp(dir, seenDir) && GetTickCount() - seenAt < 10000) return; strcpy(seenDir, dir); seenAt = GetTickCount();   // opened twice per load
    snprintf(ini, sizeof ini, "%s\\tesmioloader.save.ini", dir); if (!GetFullPathNameA(ini, sizeof abs, abs, NULL) || GetFileAttributesA(abs) == INVALID_FILE_ATTRIBUTES) return;
    if (g_goodsOk) strcpy(list, g_goodsIni); else snprintf(list, sizeof list, "%s\\resources.ini", g_resDir[0] ? g_resDir : H->pluginDir);
    int an = GetModuleHandleA("resources.dll") != 0; DWORD r = GetPrivateProfileSectionA("resources", buf, sizeof buf, abs); if (!r || r >= sizeof buf - 2) return;
    for (char* p = buf; *p; p += strlen(p) + 1) {
        char w[64]; size_t k = strcspn(p, "="); while (k && p[k - 1] == ' ') --k; if (!k || k >= sizeof w || memchr(p, ',', k)) continue; memcpy(w, p, k); w[k] = 0;
        GetPrivateProfileStringA("list", w, "\x01", z, sizeof z, list); if (an && z[0] != 1) continue;
        LOG("save %s needs the resource '%s' - it is missing", dir, w); ++n;
        if (wcslen(missingNames) < 500) { wchar_t v[80]; MultiByteToWideChar(CP_UTF8, 0, w, -1, v, 80); wcscat(missingNames, L"    "); wcscat(missingNames, v); wcscat(missingNames, L"\n"); }
    }
    if (!n) return; wchar_t t[1600];
    int de = (GetUserDefaultUILanguage() & 0x3FF) == LANG_GERMAN;
    _snwprintf(t, 1599, de ? L"Diesem Spielstand fehlen Waren aus einer Mod:\n\n%ls\nSo stürzt das Spiel beim Laden ab. Bitte die Mod wieder einbauen (plugins\\lua\\mods oder plugins\\resources.ini) und neu starten.\n\nSpiel jetzt beenden?"
        : L"This save needs goods from a mod that is missing:\n\n%ls\nLoading it will crash the game. Please put the mod back (plugins\\lua\\mods or plugins\\resources.ini) and restart.\n\nQuit the game now?", missingNames); t[1599] = 0;
    if (MessageBoxW(NULL, t, L"Workers & Resources ++", MB_YESNO | MB_ICONWARNING | MB_SETFOREGROUND | MB_TOPMOST) == IDYES) TerminateProcess(GetCurrentProcess(), 0);
}
#define NSAMPLE 8
static unsigned char* g_sample[NSAMPLE]; static unsigned g_sampleKey[NSAMPLE];
static unsigned KeyHash(unsigned char* b) { char k[128]; Key(b, k, sizeof k); unsigned h = 2166136261u; for (char* p = k; *p; ++p) h = (h ^ (unsigned char)*p) * 16777619u; return h; }
static int SameWorld(void)                                  // does one of the buildings sampled in the last tick still exist?
{
    for (int i = 0; i < NSAMPLE; ++i) if (g_sample[i] && IsBuilding(g_sample[i]) && KeyHash(g_sample[i]) == g_sampleKey[i]) return 1;
    return 0;
}
static void NoteOpen(const char* path, const char* mode)
{
    { size_t k = path ? strlen(path) : 0; if (mode && mode[0] == 'r' && k > 15 && !_stricmp(path + k - 13, "buildings.bin") && IsSavePath(path)) GoodsMissing(path, k); }
    char dir[MAX_PATH * 2]; size_t l = path ? strlen(path) : 0;
    if (mode && mode[0] == 'r' && l > 12 && !_stricmp(path + l - 11, "workers.bin") && IsSavePath(path)) {   // a save is being loaded, not just looked at in the menu
        EnterCriticalSection(&g_L); snprintf(g_loadDir, sizeof g_loadDir, "%.*s", (int)(l - 12), path);
        if (strstr(path, "terrain_reload")) {               // the game empties this folder soon: keep our files
            snprintf(dir, sizeof dir, "%s\\_zip", g_dir); CreateDirectoryA(dir, 0); SaveCarry(g_loadDir, dir, 1); strcpy(g_loadDir, dir); }
        LeaveCriticalSection(&g_L); return; }
    if (mode && mode[0] == 'r' && l > 14 && !_stricmp(path + l - 13, "buildings.bin") && !IsSavePath(path)) {     // a map: new game, not the save whose loading was broken off
        EnterCriticalSection(&g_L); g_loadDir[0] = 0; LeaveCriticalSection(&g_L); return; }
    if (!mode || !SaveDirOf(path, dir, sizeof dir)) return;
    if (mode[0] != 'w') return;                             // reading stats.ini means nothing: the load menu does it for every save
    EnterCriticalSection(&g_L);
    if (g_loadDir[0]) SaveCarry(g_loadDir, dir, 0);            // loaded, but no tick yet
    else { RefreshSorted(); if (L && SameWorld()) SaveTo(dir); else SaveCarry(NULL, dir, 0); }
    LeaveCriticalSection(&g_L);
}
static FILE* ResOpen(t_fopen o, const char* p, const char* m)
{
    char b[MAX_PATH * 3]; const char* q = p; int picture_ = p && m && m[0] == 'r' && strlen(p) > 4 && !_stricmp(p + strlen(p) - 4, ".png");
    if (p && m && m[0] == 'r' && EndsPath(p, "research/research.ini")) return o(ResRedirect(p, m, b, sizeof b), m);      // before the mod folders: the file always exists
    if (m && m[0] == 'r' && (g_nModDir || g_nGoodsPic)) { FILE* f = o(p, m); if (f) return f; const char* q2 = ModFile(p, b, sizeof b); if (q2) return o(q2, m); }   // 0.7.1
    if (picture_) { FILE* f = o(p, m); if (f || !g_nResPic) return f; }                    // an own picture exists: that one counts
    q = ResRedirect(p, m, b, sizeof b); if (picture_ && q == p) return 0;
    return o(q, m);
}
static FILE* __cdecl h_fopen(const char* p, const char* m) { NoteOpen(p, m); return ResOpen(o_fopen, p, m); }
static errno_t __cdecl h_fopen_s(FILE** f, const char* p, const char* m) { NoteOpen(p, m); return o_fopen_s(f, p, m); }
// the engine DLL opens files through its own import table (loading from the main menu goes that way)
typedef FILE* (__cdecl* t_wfopen)(const wchar_t*, const wchar_t*);
static t_fopen o_efopen; static t_fopen_s o_efopen_s; static t_wfopen o_wfopen, o_ewfopen;
static void NoteOpenW(const wchar_t* p, const wchar_t* m)
{
    if (!p || !m) return; char a[MAX_PATH * 2], b[8];
    WideCharToMultiByte(CP_UTF8, 0, p, -1, a, sizeof a, 0, 0); WideCharToMultiByte(CP_UTF8, 0, m, -1, b, sizeof b, 0, 0);
    NoteOpen(a, b);
}
static FILE* __cdecl h_efopen(const char* p, const char* m) { NoteOpen(p, m); return ResOpen(o_efopen, p, m); }
static errno_t __cdecl h_efopen_s(FILE** f, const char* p, const char* m) { NoteOpen(p, m); return o_efopen_s(f, p, m); }
static FILE* __cdecl h_wfopen(const wchar_t* p, const wchar_t* m) { NoteOpenW(p, m); return o_wfopen(p, m); }
static FILE* __cdecl h_ewfopen(const wchar_t* p, const wchar_t* m) { NoteOpenW(p, m); return o_ewfopen(p, m); }

// ---------------------------------------------------------------- console
static void RunConsole(void)
{
    char in[MAX_PATH], out[MAX_PATH], tmp[MAX_PATH], work[MAX_PATH];
    snprintf(in, sizeof in, "%s\\command.lua", g_console); snprintf(work, sizeof work, "%s\\command.work", g_console);
    snprintf(out, sizeof out, "%s\\answer.txt", g_console); snprintf(tmp, sizeof tmp, "%s\\answer.tmp", g_console);
    if (GetFileAttributesA(in) == INVALID_FILE_ATTRIBUTES) return;
    DeleteFileA(work); if (!MoveFileA(in, work)) return;
    FILE* f = fopen(work, "rb"); if (!f) return;
    static char buf[1 << 16]; size_t n = fread(buf, 1, sizeof buf - 1, f); buf[n] = 0; fclose(f); DeleteFileA(work);
    char id[64] = ""; if (!strncmp(buf, "--id ", 5)) sscanf(buf + 5, "%63s", id);
    g_outCap = 4096; g_outLen = 0; g_out = (char*)malloc(g_outCap); g_out[0] = 0;
    if (!L) OutS("error: no game loaded yet\n");
    else {
        int top = lua_gettop(L);
        const char* code = buf; char* expr = 0;
        const char* first = buf; while (*first && strchr(" \t\r\n", *first)) ++first;
        if (!strncmp(first, "--id ", 5)) { first = strchr(first, '\n'); first = first ? first + 1 : ""; while (*first && strchr(" \t\r\n", *first)) ++first; }
        if (*first == '=') { expr = (char*)malloc(strlen(first) + 8); sprintf(expr, "return %s", first + 1); code = expr; }   // "= expr" like the Lua prompt
        if (luaL_loadbufferx(L, code, strlen(code), "=console", "t") != LUA_OK) { OutS("error: "); OutS(lua_tostring(L, -1)); OutS("\n"); lua_settop(L, top); }
        else if (Call(L, 0, LUA_MULTRET, "console")) {
            int nr = lua_gettop(L) - top;
            for (int i = 1; i <= nr; ++i) { size_t l; const char* t = luaL_tolstring(L, top + i, &l); Out(t, l); Out(i < nr ? "\t" : "\n", 1); lua_pop(L, 1); }
        }
        lua_settop(L, top); free(expr);
    }
    FILE* o = fopen(tmp, "wb");
    if (o) { fprintf(o, "--id %s\n%s--end %s\n", id, g_out, id); fclose(o); MoveFileExA(tmp, out, MOVEFILE_REPLACE_EXISTING); }
    free(g_out); g_out = 0;
}

// ---------------------------------------------------------------- world tick
static int g_lastDay = -1, g_lastMonth = -1, g_lastYear = -1;
static DWORD g_lastConsole;
static void Expire(void)
{
    int today = Today(), hit = 0;
    for (int i = 0; i < MAXRULES; ++i) if (g_rules[i].used && g_rules[i].until && today > g_rules[i].until) {
        LOG("rule %d (%s) expired", g_rules[i].id, g_rules[i].source); g_rules[i].used = 0; hit = 1; }
    if (hit) Invalidate();
}
static unsigned char* g_site[1024]; static unsigned char g_siteNew[1024]; static int g_nSite;   // construction sites waiting to finish
// 0.9.6: a building just placed has phase -1 (= finished) and progress 0 until the game works on it for the first time - while the game is paused
// that takes until it goes on. So a new building counts as finished only by its progress (exactly 1), and as a site once it has a phase.
static void SiteAdd(unsigned char* b, int fresh)
{
    for (int i = 0; i < g_nSite; ++i) if (g_site[i] == b) return;
    if (g_nSite < 1024) { g_site[g_nSite] = b; g_siteNew[g_nSite++] = (unsigned char)fresh; }
}
static void SiteDrop(int i) { --g_nSite; g_site[i] = g_site[g_nSite]; g_siteNew[i] = g_siteNew[g_nSite]; }
// 0.9.2: buildings that are finished at once (no $COST_) stay without power, heat and water until the save is loaded again: only the end of a construction
// (exe+0x1BA240) and loading enter a building into the lists of the substations around it. This does it for them; the functions skip what is in a list already.
static void LinkFinished(unsigned char* b)
{
    if (!rd(b + 0x5D0, 0x38) || *(void**)(b + 0x5D0) || *(float*)(b + 0x604) < 1) return;
    void* w = World(); typedef void (*F)(void*, void*, char); ((F)(g_exe + 0x1F7480))(w, b, 1); ((F)(g_exe + 0x4AE7F0))(w, b, 1); ((F)(g_exe + 0x1A8380))(w, b, 1);      // power, heat, water and sewage
}
// Runs in every frame while a world is loaded, also while the game is paused (then without time passing), never while it loads or saves.
static void TickDetour(void* world)
{
    if (g_hpFast > 1) *(float*)(g_exe + 0xA1EEF0) /= g_hpFast;                          // tests only: bigger time steps

    g_gameTid = GetCurrentThreadId();
    KitTick(); CtTick();
    g_origTick(world);
    svc_tick(world);
    InterlockedIncrement64(&g_cnt[0]);
    unsigned char* w = World();
    EnterCriticalSection(&g_L); int rdb = RdBegin();
    g_onGame = 1;
    RefreshSorted();
    // a different world: none of the sampled buildings exists any more
    int same = SameWorld();
    if (g_nsorted > 0 && (!L || !same || g_loadDir[0])) {
        ProducedReset();                    // new world: production counters start over
        NewState(); GhostLists();
        if (g_loadDir[0]) LoadFrom(g_loadDir);
        RunScripts();
        g_lastDay = *(int*)(w + W_DAY); g_lastYear = *(int*)(w + W_YEAR); g_lastMonth = MonthOf(g_lastDay);
        // 0.9.6: construction sites that are already in the save are tracked too (on_building_built when they are finished)
        g_nSite = 0;
        for (int i = 0; i < g_nsorted; ++i) { unsigned char* t = TypeOf(g_sorted[i]); if (t && TName(t)[0] && UnderConstruction(g_sorted[i])) SiteAdd(g_sorted[i], 0); }
        Fire("load", 0, 0);
        free(g_needFile.d); g_needFile.d = 0; g_needFile.n = 0; free(g_hpFile.d); g_hpFile.d = 0; g_hpFile.n = 0;      // later the positions no longer match
        g_loadDir[0] = 0; g_nNew = 0;
        LOG("Lua ready (%d buildings)", g_nsorted);
    }
    {   static DWORD lastSample;   // refreshed once a second, keys cost a GetPosition each
        if (GetTickCount() - lastSample > 1000 || !g_sample[0]) { lastSample = GetTickCount();
            for (int i = 0; i < NSAMPLE; ++i) { g_sample[i] = g_nsorted ? g_sorted[(long long)g_nsorted * i / NSAMPLE] : 0; g_sampleKey[i] = g_sample[i] ? KeyHash(g_sample[i]) : 0; } }
    }
    if (L && g_nsorted > 0) {
        WearTick(); NeedTick(); WaterTick(w); WxTick(w);
        CalendarTick(); if (g_dayLenNew) CalDecide(); if (g_dayLenNew) { g_dayLenNew = 0; LOG("calendar: a day is %.2f times as long as in the game", g_dayLen); Fire("day_length", 0, 0); }
        ResearchTick();
        if (g_nDone) { int nr; unsigned char* rl = ResearchList(&nr);
            for (int i = 0; i < g_nDone; ++i) if (rl && g_doneQ[i] < nr) Fire("research_done", PushResearchArg, rl + g_doneQ[i] * RS_STRIDE);
            g_nDone = 0; }
        // new objects: roads and other typeless pieces are skipped; a construction site fires
        // construction_started and, once it is finished, building_built
        if (g_nNew) {
            for (int i = 0; i < g_nNew; ++i) { unsigned char* nb = g_newB[i]; unsigned char* t = TypeOf(nb);
                if (IsBuilding(nb) && t && TName(t)[0]) SiteAdd(nb, 1); }
            g_nNew = 0; }
        for (int i = 0; i < g_nSite; ) { unsigned char* sb = g_site[i];
            if (!IsBuilding(sb) || !rd(sb + B_BUILTPART, 0x34)) { SiteDrop(i); continue; }
            int fresh = g_siteNew[i];
            if (*(float*)(sb + B_BUILTPART) >= 1.0f) { SiteDrop(i); if (fresh) LinkFinished(sb); Fire("building_built", PushBuildingArg, sb); continue; }
            if (fresh && *(int*)(sb + B_CONSTPHASE) != -1) { g_siteNew[i] = 0; Fire("construction_started", PushBuildingArg, sb); }
            ++i; }
        int day = *(int*)(w + W_DAY), year = *(int*)(w + W_YEAR), month = MonthOf(day);
        if (day != g_lastDay || year != g_lastYear) {
            { char w[80]; snprintf(w, sizeof w, "rule cache recompute during a day (%d buildings)", g_cacheN); if (g_cacheN) TimeNote("rule cache recompute per day", g_cacheMs); if (g_cacheMs >= g_slowMs) LOG("%s: %.1f ms", w, g_cacheMs); g_cacheMs = 0; g_cacheN = 0; }
            double t0 = QpcMs();
            Invalidate();                       // education etc. may have changed
            Expire();
            Fire("day", 0, 0);
            TimeNote("day change total (lua)", QpcMs() - t0);
            if (month != g_lastMonth || year != g_lastYear) Fire("month", 0, 0);
            if (year != g_lastYear) Fire("year", 0, 0);
            g_lastDay = day; g_lastMonth = month; g_lastYear = year;
        }
        if (GetTickCount() - g_lastConsole > 200) { g_lastConsole = GetTickCount(); RunConsole(); }
        UiPoll(); KeyPoll(); CheckReload();
    }
    g_onGame = 0; RdEnd(rdb);
    LeaveCriticalSection(&g_L);
}
// ---------------------------------------------------------------- research has been read (0.5.3)
// Hook at exe+0x310A60 (reads research.ini). Afterwards: tie the filter workshop to its research (scrubber.c, W&R++) and
// "$WR_UNLOCK_BUILDING <end of name>" from the research.ini in the VFS: the research of that block additionally unlocks all
// building types whose name ends like this (e.g. /my_lab). The game itself ignores the line.
extern int scr_research_on; extern const unsigned scr_rva_researchload;
extern const unsigned char* scr_research_sig(size_t* n);
extern void scrubber_research_loaded(void); extern int scr_research_unlock(const char* res, const char* suffix); extern int scr_research_free(const char* res, const char* suffix);
extern void scrubber_host(const TsmHost* h);
#include "plain.c"
static void (*g_origResLoad)(void);
static void WrUnlocks(void)
{
    char* t = g_resText ? _strdup(g_resText) : ReadResearchIni(); if (!t) { LOG("research.ini not readable - building unlocks off"); return; }
    char cur[64] = ""; int lines = 0;
    for (char* z = strtok(t, "\r\n"); z; z = strtok(NULL, "\r\n")) {
        while (*z == ' ' || *z == '\t') ++z;
        char a[64], b2[128];
        if (sscanf(z, "$RESEARCH %63s", a) == 1 && strncmp(z, "$RESEARCH_", 10)) lstrcpynA(cur, a, sizeof cur);
        else if (sscanf(z, "$WR_UNLOCK_BUILDING %127s", b2) == 1 && cur[0]) {
            int k = scr_research_unlock(cur, b2); ++lines;
            if (k < 0) LOG("research.ini: $WR_UNLOCK_BUILDING %s - research %s not found", b2, cur);
            else if (k == 0) LOG("research.ini: $WR_UNLOCK_BUILDING %s (%s) - nothing added (already listed, or no building type ends like that)", b2, cur);
        }
        else if (sscanf(z, "$WR_FREE_BUILDING %127s %63s", b2, a) == 2 && scr_research_free(a, b2) < 0) LOG("research_free: research %s not found", a);        // 0.19.2
    }
    free(t);
    if (lines) LOG("research.ini: %d building unlock line(s) applied", lines);
}
static void ResLoadDetour(void)
{
    g_origResLoad();
    scrubber_research_loaded();
    WrUnlocks();
}

// ---------------------------------------------------------------- block the old scrubber.dll (0.5.3)
// TesmioLoader loads plugins in alphabetical order with LoadLibraryExW (an import of tesmioloader.dll). lua comes before scrubber,
// so lua redirects this import: scrubber*.dll is not loaded, the loader writes "failed to load (5)".
static int IsScrubberName(const wchar_t* n)
{
    size_t l = wcslen(n);
    return l >= 12 && !_wcsnicmp(n, L"scrubber", 8) && !_wcsicmp(n + l - 4, L".dll");
}
typedef HMODULE (WINAPI *t_LoadLibExW)(LPCWSTR, HANDLE, DWORD);
static t_LoadLibExW g_origLoadLibEx;
static HMODULE WINAPI LoadLibExBlock(LPCWSTR path_, HANDLE f, DWORD fl)
{
    const wchar_t* n = path_;
    for (const wchar_t* c = path_; c && *c; ++c) if (*c == L'\\' || *c == L'/') n = c + 1;
    if (n && g_blockScrubber && IsScrubberName(n)) {
        LOG("Exhaust Filters: %ls is not needed, the Lua API controls the workshop", path_);
        SetLastError(ERROR_ACCESS_DENIED);
        return NULL;
    }
    HMODULE m = g_origLoadLibEx(path_, f, fl);
    if (m && n && !_wcsicmp(n, L"resources.dll")) GoodsHook(m, path_);
    return m;
}
static void HookLoader(const TsmHost* host)                 // LoadLibraryExW of the loader: block scrubber*.dll, redirect resources.dll
{
    HMODULE loader = NULL;
    if (GetModuleHandleA("resources.dll") && g_nGoodsFiles) LOG("resources: resources.dll was loaded before LuaApiWaR.dll - resource_add off");
    if (!GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCSTR)host->log, &loader) || !loader
        || !host->patchIat(loader, "KERNEL32.dll", "LoadLibraryExW", (void*)LoadLibExBlock, (void**)&g_origLoadLibEx, "lua plugin loading"))
        LOG("loader not hooked - scrubber.dll is NOT blocked (keep scrubber=0), resource_add off");
}

// ---------------------------------------------------------------- false warning on loading (0.7.0)
// tesmioloader 0.4.6 notes the own goods in the save (tesmioloader.save.ini) and compares them on loading. While going through the
// list it splits "name=value" and takes the value for the next name -> "resource "1": no longer in plugins\\resources.ini ... will most likely crash".
// lua gives it the sections as a plain list of names (without "=value"); wrong names already saved (with a comma) are dropped.
typedef DWORD (WINAPI* t_GPPS)(LPCSTR, LPSTR, DWORD, LPCSTR); static t_GPPS g_origGPPS;
static DWORD WINAPI SectionNames(LPCSTR sec, LPSTR out, DWORD n, LPCSTR file)
{
    if (IsGoodsIni(file)) file = g_goodsIni;                  // 0.7.1: goods from Lua count as well
    DWORD r = g_origGPPS(sec, out, n, file); if (!r || r >= n - 2) return r;
    char* w = out;
    for (char* p = out; *p; ) { size_t l = strlen(p); char* next = p + l + 1, *e = strchr(p, '='); if (e) *e = 0;
        for (e = p + strlen(p); e > p && (e[-1] == ' ' || e[-1] == '\t'); ) *--e = 0;
        if (*p && !strchr(p, ',')) { size_t k = strlen(p) + 1; memmove(w, p, k); w += k; } p = next; }
    *w = 0; if (w == out) out[1] = 0; return (DWORD)(w - out);
}
typedef DWORD (WINAPI* t_GPS)(LPCSTR, LPCSTR, LPCSTR, LPSTR, DWORD, LPCSTR); static t_GPS g_origGPS;
static DWORD WINAPI IniString(LPCSTR sec, LPCSTR key, LPCSTR def, LPSTR out, DWORD n, LPCSTR file) { return g_origGPS(sec, key, def, out, n, sec && !_stricmp(sec, "list") && IsGoodsIni(file) ? g_goodsIni : file); }
static void FixSaveWarning(const TsmHost* host)
{
    HMODULE m = NULL;
    if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCSTR)host->log, &m) && m)
        host->patchIat(m, "KERNEL32.dll", "GetPrivateProfileSectionA", (void*)SectionNames, (void**)&g_origGPPS, "lua save warning"),
        host->patchIat(m, "KERNEL32.dll", "GetPrivateProfileStringA", (void*)IniString, (void**)&g_origGPS, "lua save warning 2");
}

// ---------------------------------------------------------------- plugin entry
__declspec(dllexport) unsigned TsmPluginApiVersion(void) { return TSM_API_VERSION; }
__declspec(dllexport) int TsmPluginStart(void)
{
    g_ui = (const FensterApi*)H->consume(FENSTER_SERVICE, FENSTER_VERSION);
    g_uiv = FENSTER_VERSION;
    if (!g_ui) { g_ui = (const FensterApi*)H->consume(FENSTER_SERVICE, 6u); g_uiv = 6; }
    if (!g_ui) { g_ui = (const FensterApi*)H->consume(FENSTER_SERVICE, 5u); g_uiv = 5; }
    if (!g_ui) { g_ui = (const FensterApi*)H->consume(FENSTER_SERVICE, 4u); g_uiv = 4; }     // older window.dll
    if (!g_ui) { g_ui = (const FensterApi*)H->consume(FENSTER_SERVICE, 3u); g_uiv = 3; }
    if (g_ui && g_uiv >= 4) g_ui->needs(&kNeedsView);
    if (g_ui && g_uiv >= 6) g_ui->needReasons(nv_reason);
    if (g_ui && g_uiv >= 7) g_ui->needGoods(nv_good);
    if (g_ui && g_uiv < 5) LOG("ui: window.dll is older than 1.4 - windows of the game cannot be read or rearranged");
    GoodsCheck();
    if (g_ui) LOG("ui: window.dll found - ui.window{...} available"); else LOG("ui: window.dll not loaded - ui.* off");
    return 0;
}
__declspec(dllexport) int TsmPluginInit(const TsmHost* host, TsmPluginInfo* info)
{
    // host->pluginDir is the folder this DLL lies in - for a subscribed item the folder of the item, which belongs to Steam. Scripts, settings and everything
    // we write belong into <TesmioLoader>/plugins, so the copy of the host table that all parts use gets that folder.
    static TsmHost own; static char data[MAX_PATH]; memcpy(&own, host, host->structSize < sizeof own ? host->structSize : sizeof own);
    H = host; if (host->baseDir && strlen(host->baseDir) < MAX_PATH - 80) { snprintf(data, sizeof data, "%s\\plugins", host->baseDir); CreateDirectoryA(data, 0); if (IsDir(data)) own.pluginDir = data; }
    host = H = &own; g_exe = host->exeBase; info->name = "LuaApiWaR"; info->version = VERSION;
    if (GetModuleHandleA("lua.dll") && GetProcAddress(GetModuleHandleA("lua.dll"), "TsmPluginInit")) {     // name of this plugin up to 0.9
        LOG("the old lua.dll is still in the plugins folder and running - please delete it. LuaApiWaR.dll (%s) stays off", VERSION); return 1; }
    {   // several workshop items may bring this file - only the first one runs
        char n[64]; snprintf(n, sizeof n, "Local\\wrsr-lua-%lu", (unsigned long)GetCurrentProcessId());
        if (CreateMutexA(0, 0, n) && GetLastError() == ERROR_ALREADY_EXISTS) { LOG("another LuaApiWaR.dll is already running - this one (%s) stays off", VERSION); return 1; }
    }
    InitializeCriticalSection(&g_L); QueryPerformanceFrequency(&g_freq);
    g_limitMs = LuaIni("lua", "time_limit_ms", 200);
    snprintf(g_dir, sizeof g_dir, "%s\\lua", host->pluginDir); CreateDirectoryA(g_dir, 0);
    snprintf(g_console, sizeof g_console, "%s\\console", g_dir); CreateDirectoryA(g_console, 0);
    g_sorted = (unsigned char**)malloc(400000 * 8); g_prev = (unsigned char**)malloc(400000 * 8);
    g_cache = (Cache*)calloc(CACHE, sizeof(Cache)); g_wear = (WearEntry*)malloc(65536 * sizeof(WearEntry));
    g_getPos = (t_GetPos)GetProcAddress((HMODULE)host->engineModule, "?GetPosition@C3D_NODE@@QEAA?AVC3DVECTOR3@@XZ");
    if (!host->installInlineHook(g_exe + RVA_WORLDTICK, (void*)TickDetour, (void**)&g_origTick, kTickSig, sizeof kTickSig, "lua world tick"))
        { LOG("world tick (exe+0x%X) looks different: another game version than 1.2.0.9, or another plugin hooks it - lua stays off", RVA_WORLDTICK); return 1; }
    if (!host->installInlineHook(g_exe + RVA_PRODSTEP, (void*)ProdDetour, (void**)&g_origProd, kProdSig, sizeof kProdSig, "lua factory step"))
        LOG("factory step not hooked - targets production/output/input inactive");
    if (!host->installInlineHook(g_exe + RVA_EFFIC, (void*)EffDetour, (void**)&g_origEff, kEffSig, sizeof kEffSig, "lua productivity"))
        LOG("productivity not hooked - target productivity inactive");
    if (!host->installInlineHook(g_exe + RVA_LIVINGQ, (void*)LivingQDetour, (void**)&g_origLivingQ, kLivingQSig, sizeof kLivingQSig, "lua living quality"))
        LOG("living quality not hooked - target living_quality inactive");
    MedInstall();   // 0.5.5
    GvInstall();    // 0.5.6
    NeedInstall();  // 0.7.0
    WaterInstall(); // 0.9.2
    CarInstall();   // 0.5.7
    LabInstall();   // 0.5.9
    AvailInstall();   // 0.5.11
    StorageWinInstall();   // 0.5.8
    StatusTopInstall();    // 0.5.8 (after StorageWinInstall: uses g_printL/g_getStr)
    FactoryWinInstall();   // 0.5.8
    if (!host->installInlineHook(g_exe + RVA_PRICEPASS, (void*)PriceDetour, (void**)&g_origPrice, kPriceSig, sizeof kPriceSig, "lua price pass"))
        LOG("price pass not hooked (resources plugin active?) - targets base_price/price inactive");
    else if (!host->installInlineHook(g_exe + RVA_PRICEFINAL, (void*)PriceFinalDetour, (void**)&g_origPriceFinal, kPriceFinalSig, sizeof kPriceFinalSig, "lua price final"))
        LOG("final price step not hooked - target price inactive");
    if (!host->installInlineHook(g_exe + RVA_ECONOMY, (void*)EconDetour, (void**)&g_origEcon, kEconSig, sizeof kEconSig, "lua economy (inflation)"))
        LOG("economy tick not hooked - target inflation inactive");
    if (!host->installInlineHook(g_exe + RVA_CUSTOMS, (void*)CustDetour, (void**)&g_origCust, kCustSig, sizeof kCustSig, "lua customs"))
        LOG("customs tick not hooked (resources plugin active?) - target customs inactive");
    {   // memory for customs lists like the game itself (malloc/free of the CRT, through the imports of the exe)
        void** sm = host->findIatSlot(host->exeModule, "api-ms-win-crt-heap-l1-1-0.dll", "malloc");
        void** sf = host->findIatSlot(host->exeModule, "api-ms-win-crt-heap-l1-1-0.dll", "free");
        if (sm && sf) { g_malloc = (t_malloc)*sm; g_free = (t_free)*sf; } else LOG("malloc/free not found - customs_only can only remove");
    }
    if (!LoadBuyPatch()) LOG("truck purchase at customs not patched - customs_only does not stop trucks from buying");
    else LOG("customs_only: trucks skip blocked goods when buying at customs");
    {   unsigned char* st = PriceListStub();
        if (!st || !host->installInlineHook(g_exe + RVA_PRICELIST, st, &g_origPriceList, kPriceListSig, sizeof kPriceListSig, "lua customs price list"))
            LOG("customs price list not hooked - customs_only only acts on the storages");
    }
    {
        scrubber_host(host); ServicesStart();         // before our own GetString redirection, which has to lie outside
        size_t ns; const unsigned char* sig = scr_research_sig(&ns);
        if (!host->installInlineHook(g_exe + scr_rva_researchload, (void*)ResLoadDetour, (void**)&g_origResLoad, sig, ns, "lua research load"))
            LOG("research loader not hooked - no building unlocks from research.ini");
    }
    if (!host->patchIat(host->exeModule, "C3DDLL64.dll", "?GetString@C3D_LANGUAGE@@QEAAPEA_WH@Z", (void*)LuaGsStub, (void**)&g_origGS, "lua status text"))
        LOG("GetString not hooked - target status_text inactive");
    if (!host->patchIat(host->exeModule, "api-ms-win-crt-stdio-l1-1-0.dll", "fopen", (void*)h_fopen, (void**)&o_fopen, "lua save fopen"))
        LOG("fopen not hooked - saving with the game off");
    host->patchIat(host->exeModule, "api-ms-win-crt-stdio-l1-1-0.dll", "fopen_s", (void*)h_fopen_s, (void**)&o_fopen_s, "lua save fopen_s");
    host->patchIat(host->exeModule, "api-ms-win-crt-stdio-l1-1-0.dll", "_wfopen", (void*)h_wfopen, (void**)&o_wfopen, "lua save _wfopen");
    if (host->engineModule) {
        host->patchIat(host->engineModule, "api-ms-win-crt-stdio-l1-1-0.dll", "fopen", (void*)h_efopen, (void**)&o_efopen, "lua save engine fopen");
        host->patchIat(host->engineModule, "api-ms-win-crt-stdio-l1-1-0.dll", "fopen_s", (void*)h_efopen_s, (void**)&o_efopen_s, "lua save engine fopen_s");
        host->patchIat(host->engineModule, "api-ms-win-crt-stdio-l1-1-0.dll", "_wfopen", (void*)h_ewfopen, (void**)&o_ewfopen, "lua save engine _wfopen");
    }
    ModsInit(); FixSaveWarning(host); GoodsFind(); HookLoader(host);      // 0.7.1
    LOG("ready: scripts in %s, console %s\\command.lua", g_dir, g_console);
    return 0;
}
