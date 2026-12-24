// sandbox.c - limits for scripts (included by part_b.c and by tests/sandbox_test.c): time limit, no bytecode, nothing that runs
// where the time limit cannot reach it, file names for the console folder, writing tables for the save.
// Not covered: a single long call into the C library (string.rep, string.find with a nasty pattern) and memory use.

// ---------------------------------------------------------------- time limit
static LARGE_INTEGER g_t0, g_freq; static int g_limitMs = 200;
#define HOOK_STEP 10000
static lua_State* MainOf(lua_State* s) { lua_rawgeti(s, LUA_REGISTRYINDEX, LUA_RIDX_MAINTHREAD); lua_State* m = lua_tothread(s, -1); lua_pop(s, 1); return m ? m : s; }
static void TimeHook(lua_State* s, lua_Debug* ar)
{
    (void)ar; LARGE_INTEGER t; QueryPerformanceCounter(&t);
    if ((t.QuadPart - g_t0.QuadPart) * 1000 / g_freq.QuadPart <= g_limitMs) {
        if (lua_gethookcount(s) != HOOK_STEP) lua_sethook(s, TimeHook, LUA_MASKCOUNT, HOOK_STEP);     // coroutine left over from an aborted call
        return; }
    // 0.9.1: from now on after every instruction, in the main state too. Otherwise a pcall inside the script catches the error and goes on.
    lua_sethook(s, TimeHook, LUA_MASKCOUNT, 1); lua_sethook(MainOf(s), TimeHook, LUA_MASKCOUNT, 1);
    luaL_error(s, "time limit (%d ms) exceeded", g_limitMs);
}
static int g_callDepth;                                     // a call inside a call shares the time of the outer one
static int TimedCall(lua_State* s, int nargs, int nres)
{
    if (!g_callDepth) { QueryPerformanceCounter(&g_t0); lua_sethook(s, TimeHook, LUA_MASKCOUNT, HOOK_STEP); }
    ++g_callDepth; int r = lua_pcall(s, nargs, nres, 0); --g_callDepth;
    if (!g_callDepth) { lua_sethook(s, 0, 0, 0); lua_sethook(MainOf(s), 0, 0, 0); }
    return r;
}
// for files that run while the game starts or loads: limit by instructions, not by time
static void DefHook(lua_State* s, lua_Debug* d) { (void)d; lua_sethook(s, DefHook, LUA_MASKCOUNT, 1); luaL_error(s, "script takes too long"); }
static int CountedCall(lua_State* s, int nargs, int nres, int instructions)
{
    lua_sethook(s, DefHook, LUA_MASKCOUNT, instructions); int r = lua_pcall(s, nargs, nres, 0); lua_sethook(s, 0, 0, 0); return r;
}

// ---------------------------------------------------------------- base library
static int l_load(lua_State* s)                             // load, but only text: manipulated bytecode can overwrite memory
{
    if (lua_gettop(s) > 4) lua_settop(s, 4);
    if (lua_gettop(s) < 3) lua_settop(s, 3);
    lua_pushliteral(s, "t"); lua_replace(s, 3);
    int n = lua_gettop(s); lua_pushvalue(s, lua_upvalueindex(1)); lua_insert(s, 1);
    lua_call(s, n, LUA_MULTRET); return lua_gettop(s);
}
static int l_setmetatable(lua_State* s)                     // no __gc: Lua runs finalizers without hooks, so without time limit
{
    if (lua_istable(s, 2)) { lua_pushliteral(s, "__gc"); if (lua_rawget(s, 2) != LUA_TNIL) return luaL_error(s, "setmetatable: __gc is not available"); lua_pop(s, 1); }
    int n = lua_gettop(s); lua_pushvalue(s, lua_upvalueindex(1)); lua_insert(s, 1); lua_call(s, n, 1); return 1;
}
static void Harden(lua_State* s)                            // after opening the libraries, in every state that runs scripts
{
    lua_pushnil(s); lua_setglobal(s, "dofile"); lua_pushnil(s); lua_setglobal(s, "loadfile");
    lua_getglobal(s, "load"); lua_pushcclosure(s, l_load, 1); lua_setglobal(s, "load");
    lua_getglobal(s, "setmetatable"); lua_pushcclosure(s, l_setmetatable, 1); lua_setglobal(s, "setmetatable");
    if (lua_getglobal(s, "string") == LUA_TTABLE) { lua_pushnil(s); lua_setfield(s, -2, "dump"); } lua_pop(s, 1);
    // xpcall runs its message handler inside the error, without hooks; here it runs after the error
    static const char kXpcall[] = "local pcall = pcall\nlocal function done(h, ok, ...) if ok then return true, ... end local _, m = pcall(h, (...)) return false, m end\n"
        "function xpcall(f, h, ...) return done(h, pcall(f, ...)) end";
    if (luaL_loadbufferx(s, kXpcall, sizeof kXpcall - 1, "=xpcall", "t") != LUA_OK || lua_pcall(s, 0, 0, 0) != LUA_OK) { lua_pushnil(s); lua_setglobal(s, "xpcall"); lua_settop(s, 0); }
}

// name of a file in the console folder: letters, digits, _ - and . (no path, no "..")
static int FileNameOk(const char* n)
{
    size_t l = strlen(n); if (l < 1 || l > 64 || n[0] == '.' || strstr(n, "..")) return 0;
    for (; *n; ++n) if (!((*n >= 'a' && *n <= 'z') || (*n >= 'A' && *n <= 'Z') || (*n >= '0' && *n <= '9') || *n == '_' || *n == '-' || *n == '.')) return 0;
    return 1;
}

// ---------------------------------------------------------------- serialisation (data)
#define SER_DEPTH 20
#define SER_MAX   (64ll << 20)
typedef struct { FILE* f; long long n; int back; const void* path[SER_DEPTH + 2]; } SerOut;       // n = bytes so far, back = references back to a table being written
static void SerS(SerOut* o, const char* t) { size_t l = strlen(t); fwrite(t, 1, l, o->f); o->n += l; }
static void Ser(lua_State* s, int idx, SerOut* o, int depth)
{
    idx = lua_absindex(s, idx); char b[64];
    switch (lua_type(s, idx)) {
    case LUA_TNUMBER:
        if (lua_isinteger(s, idx)) { snprintf(b, sizeof b, "%lld", (long long)lua_tointeger(s, idx)); SerS(o, lua_tointeger(s, idx) == LUA_MININTEGER ? "math.mininteger" : b); }
        else { double v = lua_tonumber(s, idx); snprintf(b, sizeof b, "%.17g", v); SerS(o, v != v ? "(0/0)" : v > 1.7e308 ? "1e999" : v < -1.7e308 ? "-1e999" : b); }
        break;
    case LUA_TBOOLEAN: SerS(o, lua_toboolean(s, idx) ? "true" : "false"); break;
    case LUA_TSTRING: { size_t l; const char* v = lua_tolstring(s, idx, &l); fputc('"', o->f); o->n += l + 2;
        for (size_t i = 0; i < l; ++i) { unsigned char c = v[i]; if (c == '"' || c == '\\') { fprintf(o->f, "\\%c", c); ++o->n; } else if (c < 32) { fprintf(o->f, "\\%03d", c); o->n += 3; } else fputc(c, o->f); }
        fputc('"', o->f); break; }
    case LUA_TTABLE: {
        const void* me = lua_topointer(s, idx); int back = 0;
        for (int i = 0; i < depth && i <= SER_DEPTH; ++i) if (o->path[i] == me) back = 1;
        if (back) { ++o->back; SerS(o, "nil"); break; }
        if (depth > SER_DEPTH || !lua_checkstack(s, 8)) { SerS(o, "nil"); break; }
        o->path[depth] = me; SerS(o, "{");
        lua_pushnil(s);
        while (lua_next(s, idx)) {
            if (o->n > SER_MAX) { lua_pop(s, 2); break; }                                          // the caller sees n > SER_MAX and drops the file
            int kt = lua_type(s, -2), vt = lua_type(s, -1);
            if ((kt == LUA_TSTRING || kt == LUA_TNUMBER) && (vt == LUA_TNUMBER || vt == LUA_TSTRING || vt == LUA_TBOOLEAN || vt == LUA_TTABLE)) {
                SerS(o, "["); Ser(s, -2, o, depth + 1); SerS(o, "]="); Ser(s, -1, o, depth + 1); SerS(o, ",");
            }
            lua_pop(s, 1);
        }
        o->path[depth] = 0; SerS(o, "}"); break; }
    default: SerS(o, "nil");
    }
}
