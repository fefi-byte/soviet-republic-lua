// tests/sandbox_test.c - checks src/sandbox.c outside the game (Linux). Run: tests/run.sh
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "../src/lua/lua.h"
#include "../src/lua/lualib.h"
#include "../src/lua/lauxlib.h"
typedef struct { long long QuadPart; } LARGE_INTEGER;
static void QueryPerformanceCounter(LARGE_INTEGER* t) { struct timespec s; clock_gettime(CLOCK_MONOTONIC, &s); t->QuadPart = s.tv_sec * 1000000000ll + s.tv_nsec; }
#include "../src/sandbox.c"
static int bad;
static double Ms(void) { LARGE_INTEGER t; QueryPerformanceCounter(&t); return t.QuadPart / 1e6; }
static void Check(int ok, const char* what, const char* more) { printf("%s  %s%s%s\n", ok ? "ok  " : "FAIL", what, more ? " - " : "", more ? more : ""); if (!ok) bad = 1; fflush(stdout); }
static lua_State* State(void)
{
    lua_State* s = luaL_newstate(); luaL_requiref(s, "_G", luaopen_base, 1); luaL_requiref(s, "table", luaopen_table, 1); luaL_requiref(s, "string", luaopen_string, 1);
    luaL_requiref(s, "math", luaopen_math, 1); luaL_requiref(s, "utf8", luaopen_utf8, 1); luaL_requiref(s, "coroutine", luaopen_coroutine, 1); lua_settop(s, 0); Harden(s); return s;
}
static void Aborts(const char* name, const char* code)        // must end with the time limit, and the next call must work normally
{
    lua_State* s = State(); double t = Ms(); int r = luaL_loadstring(s, code) || TimedCall(s, 0, 0); t = Ms() - t; char m[300]; const char* e = r ? lua_tostring(s, -1) : "no error"; snprintf(m, sizeof m, "%.0f ms, %s", t, e ? e : "?");
    Check(r && t < 400, name, m); lua_settop(s, 0);
    r = luaL_loadstring(s, "local n = 0 for i = 1, 1000000 do n = n + 1 end return n") || TimedCall(s, 0, 1); if (r || lua_tointeger(s, -1) != 1000000) Check(0, "  next call", lua_tostring(s, -1));
    lua_settop(s, 0); r = luaL_loadstring(s, "while true do pcall(function() while true do end end) end") || CountedCall(s, 0, 0, 1000000); Check(r, "  same with the instruction limit", 0); lua_close(s);
}
static void Runs(const char* name, const char* code)
{
    lua_State* s = State(); int r = luaL_loadstring(s, code) || TimedCall(s, 0, 0); Check(!r, name, r ? lua_tostring(s, -1) : 0); lua_close(s);
}
static long long Save(const char* code, const char* check, int* back)     // write data, read it back, run check
{
    lua_State* s = State(); if (luaL_dostring(s, code)) { Check(0, "data", lua_tostring(s, -1)); return -1; }
    SerOut o; memset(&o, 0, sizeof o); o.f = tmpfile(); fputs("return ", o.f); lua_getglobal(s, "data"); Ser(s, -1, &o, 0); lua_settop(s, 0); if (back) *back = o.back;
    if (o.n <= SER_MAX) { long n = ftell(o.f); if (n != o.n + 7) Check(0, "bytes counted wrongly", 0); rewind(o.f); char* b = malloc(n + 1); b[fread(b, 1, n, o.f)] = 0;
        if (luaL_loadbufferx(s, b, n, "save", "t") || lua_pcall(s, 0, 1, 0)) Check(0, "reading back", lua_tostring(s, -1)); else { lua_setglobal(s, "data"); if (luaL_dostring(s, check)) Check(0, "content", lua_tostring(s, -1)); } free(b); }
    fclose(o.f); lua_close(s); return o.n;
}
int main(void)
{
    g_freq.QuadPart = 1000000000; int back; long long n; char m[80];
    Aborts("endless loop", "while true do end");
    Aborts("pcall around it", "while true do pcall(function() while true do end end) end");
    Aborts("pcall that calls itself", "local function f() while true do pcall(f) end end f()");
    Aborts("coroutines", "while true do local c = coroutine.create(function() while true do pcall(function() while true do end end) end end) coroutine.resume(c) end");
    Aborts("coroutine in a coroutine", "coroutine.wrap(function() while true do pcall(coroutine.wrap(function() while true do end end)) end end)()");
    Aborts("xpcall handler", "xpcall(function() while true do end end, function() while true do end end) while true do end");
    Aborts("__close", "while true do pcall(function() local x <close> = setmetatable({}, { __close = function() while true do end end }) end) end");
    Aborts("coroutine kept over an aborted call", "c = coroutine.create(function() while true do pcall(function() while true do end end) coroutine.yield() end end) coroutine.resume(c) while true do end");
    Runs("__gc refused", "assert(not pcall(setmetatable, {}, { __gc = function() end }))");
    Runs("setmetatable as before", "local t = setmetatable({}, { __index = { a = 1 } }) assert(t.a == 1 and getmetatable(setmetatable(t, nil)) == nil) assert(not pcall(setmetatable, {})) local p = setmetatable({}, { __metatable = 1 }) assert(not pcall(setmetatable, p, {}))");
    Runs("xpcall as before", "local ok, a, b = xpcall(function(x, y) return x + y, 5 end, print, 1, 2) assert(ok and a == 3 and b == 5) local ok2, m, z = xpcall(function() error('x', 0) end, function(e) return e .. '!', 7 end) assert(not ok2 and m == 'x!' and z == nil)\n"
        "local c = coroutine.wrap(function() return xpcall(function() return coroutine.yield(1) + 1 end, print) end) assert(c() == 1) local o, v = c(5) assert(o and v == 6)");
    Runs("load: text", "assert(load('return 1 + 1')() == 2) assert(load('return x', 'n', 't', { x = 3 })() == 3) assert(load('return x', 'n', nil, {})() == nil) local f, e = load('=') assert(not f and e) local i = 0 assert(load(function() i = i + 1 return ({ 'return ', '4' })[i] end)() == 4)");
    Runs("load: no bytecode", "assert(string.dump == nil and ('').dump == nil) local f, e = load('\\27Lua') assert(not f and e:find('binary')) f, e = load('\\27Lua', 'x', 'b') assert(not f and e:find('binary')) f, e = load('\\27Lua', 'x', 'bt', {}) assert(not f)");
    n = Save("local a = {} data = { a = a } a.b = a a.c = a a.d = a a.v = 1", "assert(data.a.v == 1 and data.a.b == nil)", &back); snprintf(m, sizeof m, "%lld bytes, %d dropped", n, back); Check(n > 0 && n < 200 && back == 3, "references back", m);
    n = Save("data = { x = {} } data.x.up = data data.x.list = { data.x }", "assert(data.x and data.x.up == nil and #data.x.list == 0)", &back); Check(n > 0 && back == 2, "references back over levels", 0);
    n = Save("local z = { 1 } data = { a = z, b = z }", "assert(data.a[1] == 1 and data.b[1] == 1)", &back); Check(back == 0, "the same table twice next to each other stays", 0);
    n = Save("data = {} local t = data for i = 1, 60 do t.t = { i = i } t = t.t end", "local n, t = 0, data while t.t do t = t.t n = n + 1 end assert(n >= 19)", 0); Check(n > 0, "deep nesting", 0);
    double t = Ms(); n = Save("data = { 'x' } for i = 1, 19 do local x = {} for k = 1, 8 do x[k] = data end data = x end", "", 0); t = Ms() - t; snprintf(m, sizeof m, "stopped at %lld MB after %.0f ms", n >> 20, t); Check(n > SER_MAX && n < SER_MAX + (1 << 20), "huge data", m);
    n = Save("data = { a = 1.5, b = -3, c = 'x\"\\\\\\n\\0\\200ä', d = true, e = math.mininteger, f = math.maxinteger, g = 0/0, h = 1/0, i = -1/0, [7] = 'x', [1.5] = false, [1/0] = 1, f2 = print }",
        "local d = data assert(d.a == 1.5 and d.b == -3 and d.c == 'x\"\\\\\\n\\0\\200ä' and d.d == true and d.e == math.mininteger and math.type(d.e) == 'integer' and d.f == math.maxinteger and d.g ~= d.g and d.h == 1/0 and d.i == -1/0 and d[7] == 'x' and d[1.5] == false and d[1/0] == 1 and d.f2 == nil)", 0); Check(n > 0, "all kinds of values", 0);
    Check(FileNameOk("vt_1.bin") && FileNameOk("profile.txt") && !FileNameOk("..\\x") && !FileNameOk("a\\b") && !FileNameOk("a/b") && !FileNameOk("c:x") && !FileNameOk("..") && !FileNameOk("a..b") && !FileNameOk(""), "file names", 0);
    puts(bad ? "FAILED" : "all passed"); return bad;
}
