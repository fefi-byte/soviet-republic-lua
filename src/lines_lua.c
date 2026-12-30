// lines_lua.c - several production lines in one factory: Lua side (included by part_b.c, core in lines.c)
// factory_lines{ type = "my_factory", lines = { food = { output = { food = 4 }, input = { plants = 16 } }, ... } } -> true
// The goods must be in the building.ini ($PRODUCTION, $CONSUMPTION, storages), the amounts there do not count any more: tonnes per day with everyone on this line.
static int LineGoods(lua_State* s, int t, const char* field, LnGood* g, const char* line)
{
    int n = 0; lua_getfield(s, t, field); if (lua_isnil(s, -1)) { lua_pop(s, 1); return 0; }
    if (!lua_istable(s, -1)) luaL_error(s, "factory_lines: %s of line '%s' must be a table { good = tonnes per day }", field, line);
    lua_pushnil(s);
    while (lua_next(s, -2)) {
        if (lua_type(s, -2) != LUA_TSTRING || !lua_isnumber(s, -1)) luaL_error(s, "factory_lines: %s of line '%s' must be { good = tonnes per day }", field, line);
        const char* r = lua_tostring(s, -2); double v = lua_tonumber(s, -1); if (!Resource(r)) luaL_error(s, "factory_lines: unknown good '%s' in line '%s'", r, line);
        if (n == LN_GOODS) luaL_error(s, "factory_lines: more than %d goods in %s of line '%s'", LN_GOODS, field, line); if (!(v > 0 && v < 1e6)) luaL_error(s, "factory_lines: %s of line '%s' needs a positive amount", r, line);
        lstrcpynA(g[n].res, r, sizeof g[n].res); g[n++].t = (float)v; lua_pop(s, 1); }
    lua_pop(s, 1); return n;
}
static int LineCmp(const void* a, const void* b) { return strcmp(((const Line*)a)->name, ((const Line*)b)->name); }
static int l_factory_lines(lua_State* s)
{
    luaL_checktype(s, 1, LUA_TTABLE); lua_getfield(s, 1, "type"); const char* ty = lua_tostring(s, -1); if (!ty || !*ty || strlen(ty) >= 64) return luaL_error(s, "factory_lines: type is missing");
    lua_getfield(s, 1, "lines"); int t = lua_gettop(s); if (!lua_istable(s, t)) return luaL_error(s, "factory_lines: lines is missing");
    static LineSet n; memset(&n, 0, sizeof n); strcpy(n.type, ty); lua_pushnil(s);
    while (lua_next(s, t)) {
        if (lua_type(s, -2) != LUA_TSTRING || !lua_istable(s, -1)) return luaL_error(s, "factory_lines: lines must be { name = { output = {...}, input = {...} } }");
        const char* nm = lua_tostring(s, -2); if (n.n == LN_LINES) return luaL_error(s, "factory_lines: at most %d lines", LN_LINES); if (strlen(nm) >= 32) return luaL_error(s, "factory_lines: name '%s' is too long", nm);
        Line* l = &n.l[n.n++]; strcpy(l->name, nm); int v = lua_gettop(s); l->nO = LineGoods(s, v, "output", l->o, nm); l->nI = LineGoods(s, v, "input", l->i, nm); if (!l->nO) return luaL_error(s, "factory_lines: line '%s' has no output", nm);
        lua_pop(s, 1); }
    if (!n.n) return luaL_error(s, "factory_lines: no lines"); qsort(n.l, n.n, sizeof(Line), LineCmp);
    int k = 0; while (k < g_nLnSet && strcmp(g_lnSet[k].type, ty)) ++k; if (k == LN_SETS) return luaL_error(s, "factory_lines: at most %d types of factories", LN_SETS);
    if (k < g_nLnSet) { for (int i = 0; i < g_nLnB; ++i) { if (g_lnB[i].s != &g_lnSet[k]) continue;              // called again, for example after a research: the shares stay with the names
        LineB* x = &g_lnB[i]; float w[LN_LINES] = { 0 }; for (int a = 0; a < n.n; ++a) for (int b = 0; b < x->s->n; ++b) if (!strcmp(n.l[a].name, x->s->l[b].name)) w[a] = x->share[b];
        int m = x->s->n; x->s->n = n.n; memset(x->rate, 0, sizeof x->rate); LineShares(x, w); x->s->n = m; } }
    else ++g_nLnSet;
    g_lnSet[k] = n; lua_pushboolean(s, 1); return 1;
}
static LineB* LineNew(unsigned char* b)                     // entry of a building, made when it is asked for the first time
{
    unsigned char* t = TypeOf(b); LineSet* m = LinesOf(t); if (!m) return 0; LineB* x = LineBOf(b, m); if (x) return x;
    int k = 0; while (k < g_nLnB && g_lnB[k].b && IsBuilding(g_lnB[k].b) && LinesOf(TypeOf(g_lnB[k].b)) == g_lnB[k].s) ++k; if (k == LN_BUILD) return 0;       // a free place or that of a demolished one
    x = &g_lnB[k]; memset(x, 0, sizeof *x); x->b = b; x->s = m; x->now = -1; if (k == g_nLnB) ++g_nLnB; return x;
}
// line_shares(b, { food = 0.6, clothes = 0.2 }) distributes the workers (more than 1 in total is scaled down); line_shares(b) -> the table as it is now
static int l_line_shares_(lua_State* s)
{
    unsigned char* b = ToB(s, 1); LineB* x = LineNew(b); if (!x) { lua_pushnil(s); return 1; }
    if (!lua_isnoneornil(s, 2)) { luaL_checktype(s, 2, LUA_TTABLE); float w[LN_LINES] = { 0 };
        lua_pushnil(s); while (lua_next(s, 2)) { const char* nm = lua_type(s, -2) == LUA_TSTRING ? lua_tostring(s, -2) : "?"; int i = 0; while (i < x->s->n && strcmp(x->s->l[i].name, nm)) ++i;
            if (i == x->s->n) return luaL_error(s, "line_shares: this factory has no line '%s'", nm); w[i] = (float)luaL_checknumber(s, -1); lua_pop(s, 1); }
        LineShares(x, w); }
    lua_newtable(s); for (int i = 0; i < x->s->n; ++i) if (x->share[i] > 0) { lua_pushnumber(s, x->share[i]); lua_setfield(s, -2, x->s->l[i].name); }
    return 1;
}
static int l_line_shares(lua_State* s) { RdFlush(); int r = l_line_shares_(s); RdFlush(); return r; }
// line_info(b) -> { food = { share, rate, state = "runs" | "missing" | "full" | "off" | "idle", good, output = { food = t per day }, input = {...} }, ... }
typedef struct { unsigned char* rec; double have, room; int import, seen; } LnStock;
static int LnStockFn(unsigned char* p, unsigned char* st, void* u)
{
    LnStock* a = (LnStock*)u; if (*(unsigned char**)p != a->rec) return 0; int imp = st[ST_IMPORT] && !st[ST_EXPORT]; if (imp != a->import) return 0;
    a->seen = 1; a->have += *(float*)(p + 8); a->room += *(float*)(st + ST_CAP) - StorageUsed(st); return 0;
}
static int l_line_info_(lua_State* s)
{
    unsigned char* b = ToB(s, 1); LineB* x = LineNew(b); if (!x) { lua_pushnil(s); return 1; } lua_newtable(s);
    for (int i = 0; i < x->s->n; ++i) { Line* l = &x->s->l[i]; const char* st = x->share[i] <= 0 ? "off" : x->rate[i] > 0.005f ? "runs" : "idle", *good = 0;
        if (x->share[i] > 0) { for (int k = 0; k < l->nI && !good; ++k) { LnStock a = { Resource(l->i[k].res), 0, 0, 1, 0 }; ForSlots(b, LnStockFn, &a); if (a.seen && a.have < 0.0005) good = l->i[k].res, st = "missing"; }
            for (int k = 0; k < l->nO && !good; ++k) { LnStock a = { Resource(l->o[k].res), 0, 0, 0, 0 }; ForSlots(b, LnStockFn, &a); if (a.seen && a.room < 0.0005) good = l->o[k].res, st = "full"; } }
        lua_newtable(s); lua_pushnumber(s, x->share[i]); lua_setfield(s, -2, "share"); lua_pushnumber(s, x->rate[i]); lua_setfield(s, -2, "rate"); lua_pushstring(s, st); lua_setfield(s, -2, "state"); if (good) { lua_pushstring(s, good); lua_setfield(s, -2, "good"); }
        for (int o = 0; o < 2; ++o) { lua_newtable(s); const LnGood* g = o ? l->o : l->i; for (int k = 0; k < (o ? l->nO : l->nI); ++k) { lua_pushnumber(s, g[k].t * x->share[i] * x->rate[i]); lua_setfield(s, -2, g[k].res); } lua_setfield(s, -2, o ? "output" : "input"); }
        lua_setfield(s, -2, l->name); }
    return 1;
}
static int l_line_info(lua_State* s) { int g = RdBegin(), r = l_line_info_(s); RdEnd(g); return r; }
