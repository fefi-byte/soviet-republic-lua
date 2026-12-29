// ui.c - Lua interface "ui" for own windows (included by part_b.c).
// Drawing and mouse are done by window.dll (service "fenster", window_api.h); here is only Lua <-> service.
//
//   local w = ui.window{ id="info", title="My factory", x=100, y=150, w=420, h=240, on_close=fn }
//   w:text{ id="t1", text="Hello", size=20, color=0xFF202020 }       -- without y = next line
//   w:button{ id="b1", text="More", w=140, h=36, on_click=function() ... end }
//   w:check{ id="c1", text="On/off", value=true, on_change=function(v) ... end }
//   w:bar{ id="p", value=0.3, text="30 %", w=300, color="#B03A2E" }
//   w:image{ tex="editor/window_eye.png", w=48, h=48 }
//   w:set("t1", { text="new", color="#990000", visible=true })   w:get("c1").value
//   w:title("..."), w:show(), w:hide(), w:close(), w:move(x, y), w:visible(), w:rect()
//   ui.get("info"), ui.remove("info")
#include "../window/window_api.h"

static const FensterApi* g_ui; static int g_uiv;          // version of the service
#define MT_UIWIN "wrsr.uiwin"

static void U2W(const char* s, wchar_t* out, int n)
{
    out[0] = 0; if (!s) return;
    MultiByteToWideChar(CP_UTF8, 0, s, -1, out, n); out[n - 1] = 0;
}
static void W2U(const wchar_t* s, char* out, int n) { out[0] = 0; WideCharToMultiByte(CP_UTF8, 0, s, -1, out, n, 0, 0); out[n - 1] = 0; }
static void NeedUi(lua_State* s) { if (!g_ui) luaL_error(s, "ui not available (window.dll missing or off)"); }

// colour: number 0xAARRGGBB or text "#RRGGBB" / "#AARRGGBB"
static unsigned ColorArg(lua_State* s, int idx, unsigned def)
{
    if (lua_isinteger(s, idx)) return (unsigned)lua_tointeger(s, idx);
    if (lua_type(s, idx) == LUA_TSTRING) {
        const char* c = lua_tostring(s, idx); if (*c == '#') ++c;
        unsigned v = (unsigned)strtoul(c, 0, 16);
        return strlen(c) <= 6 ? 0xFF000000u | v : v;
    }
    return def;
}
static float FNum(lua_State* s, int t, const char* k, float d) { lua_getfield(s, t, k); float v = lua_isnumber(s, -1) ? (float)lua_tonumber(s, -1) : d; lua_pop(s, 1); return v; }
static int Has(lua_State* s, int t, const char* k) { lua_getfield(s, t, k); int r = !lua_isnil(s, -1); lua_pop(s, 1); return r; }

// --- window object
typedef struct { int win; unsigned serial; float nextY; unsigned char* building; } UiWin;
static UiWin* CheckWin(lua_State* s, int i)
{
    UiWin* u = (UiWin*)luaL_checkudata(s, i, MT_UIWIN);
    NeedUi(s);
    if (g_ui->serial(u->win) != u->serial) luaL_error(s, "window was removed");
    return u;
}
static void PushWin(lua_State* s, int win)
{
    UiWin* u = (UiWin*)lua_newuserdatauv(s, sizeof(UiWin), 1);
    u->win = win; u->serial = g_ui->serial(win); u->nextY = 0; u->building = 0;
    luaL_setmetatable(s, MT_UIWIN);
}
// store a callback: registry.ui_cb["win:serial:elem"] = fn
static void SetCb(lua_State* s, int win, unsigned serial, int elem, int fnIdx)
{
    fnIdx = lua_absindex(s, fnIdx);
    lua_getfield(s, LUA_REGISTRYINDEX, "ui_cb");
    char k[48]; snprintf(k, sizeof k, "%d:%u:%d", win, serial, elem);
    lua_pushvalue(s, fnIdx); lua_setfield(s, -2, k); lua_pop(s, 1);
}

static int l_ui_window(lua_State* s)
{
    NeedUi(s); luaL_checktype(s, 1, LUA_TTABLE);
    char id[32] = ""; lua_getfield(s, 1, "id"); if (lua_isstring(s, -1)) snprintf(id, sizeof id, "%s", lua_tostring(s, -1)); lua_pop(s, 1);
    if (!id[0]) { static int n; snprintf(id, sizeof id, "win%d", ++n); }
    wchar_t title[96]; lua_getfield(s, 1, "title"); U2W(lua_tostring(s, -1), title, 96); lua_pop(s, 1);
    int closable = 1; lua_getfield(s, 1, "closable"); if (lua_isboolean(s, -1)) closable = lua_toboolean(s, -1); lua_pop(s, 1);
    int w = g_ui->window(id, title, FNum(s, 1, "x", 120), FNum(s, 1, "y", 160), FNum(s, 1, "w", 420), FNum(s, 1, "h", 260), closable);
    if (w < 0) return luaL_error(s, "too many windows");
    PushWin(s, w);
    lua_getfield(s, 1, "on_close"); if (lua_isfunction(s, -1)) SetCb(s, w, g_ui->serial(w), -1, -1); lua_pop(s, 1);
    lua_getfield(s, 1, "visible"); if (lua_isboolean(s, -1) && !lua_toboolean(s, -1)) g_ui->show(w, 0); lua_pop(s, 1);
    return 1;
}

// read the common element fields from the table (index 2)
static void ElemFrom(lua_State* s, int t, FensterElem* e, UiWin* u, int type)
{
    memset(e, 0, sizeof *e); e->type = type; e->visible = 1;
    lua_getfield(s, t, "id"); if (lua_isstring(s, -1)) snprintf(e->id, sizeof e->id, "%s", lua_tostring(s, -1)); lua_pop(s, 1);
    float dw = 0, dh = 0, ds = 18; unsigned dc = 0xFF202020u;
    switch (type) {
    case FE_TEXT:   dh = 24; ds = 18; break;
    case FE_BUTTON: dw = 140; dh = 36; ds = 18; break;
    case FE_CHECK:  dh = 28; ds = 16; break;
    case FE_BAR:    dw = 300; dh = 24; ds = 14; break;
    case FE_IMAGE:  dw = 32; dh = 32; dc = 0xFFFFFFFFu; break;
    }
    e->w = FNum(s, t, "w", dw); e->h = FNum(s, t, "h", dh); e->size = FNum(s, t, "size", ds);
    if (type == FE_TEXT && !Has(s, t, "h")) e->h = e->size + 6;
    e->x = FNum(s, t, "x", 0);
    e->y = Has(s, t, "y") ? FNum(s, t, "y", 0) : u->nextY;        // without y: next line
    lua_getfield(s, t, "text"); U2W(lua_tostring(s, -1), e->text, 128); lua_pop(s, 1);
    lua_getfield(s, t, type == FE_BAR ? "text_color" : "color"); e->color = ColorArg(s, -1, dc); lua_pop(s, 1);
    if (type == FE_BAR) { lua_getfield(s, t, "color"); e->barColor = ColorArg(s, -1, 0xFFB03A2Eu); lua_pop(s, 1); }
    lua_getfield(s, t, "tex"); if (lua_isstring(s, -1)) snprintf(e->tex, sizeof e->tex, "%s", lua_tostring(s, -1)); lua_pop(s, 1);
    lua_getfield(s, t, "value");
    if (lua_isboolean(s, -1)) e->value = lua_toboolean(s, -1) ? 1.f : 0.f; else if (lua_isnumber(s, -1)) e->value = (float)lua_tonumber(s, -1);
    lua_pop(s, 1);
    lua_getfield(s, t, "visible"); if (lua_isboolean(s, -1)) e->visible = lua_toboolean(s, -1); lua_pop(s, 1);
}
static int AddElem(lua_State* s, int type)
{
    UiWin* u = CheckWin(s, 1); luaL_checktype(s, 2, LUA_TTABLE);
    FensterElem e; ElemFrom(s, 2, &e, u, type);
    int i = g_ui->add(u->win, &e);
    if (i < 0) return luaL_error(s, "too many elements in window");
    if (e.y + e.h + 8 > u->nextY) u->nextY = e.y + e.h + 8;
    lua_getfield(s, 2, type == FE_CHECK ? "on_change" : "on_click");
    if (lua_isfunction(s, -1)) SetCb(s, u->win, u->serial, i, -1);
    lua_pop(s, 1);
    if (e.id[0]) lua_pushstring(s, e.id); else lua_pushinteger(s, i + 1);
    return 1;
}
static int w_text(lua_State* s)   { return AddElem(s, FE_TEXT); }
static int w_button(lua_State* s) { return AddElem(s, FE_BUTTON); }
static int w_check(lua_State* s)  { return AddElem(s, FE_CHECK); }
static int w_bar(lua_State* s)    { return AddElem(s, FE_BAR); }
static int w_image(lua_State* s)  { return AddElem(s, FE_IMAGE); }

static int ElemIndex(lua_State* s, UiWin* u, int i)
{
    if (lua_isinteger(s, i)) return (int)lua_tointeger(s, i) - 1;
    int k = g_ui->findElem(u->win, luaL_checkstring(s, i));
    if (k < 0) luaL_error(s, "no element '%s'", lua_tostring(s, i));
    return k;
}
static int w_set(lua_State* s)
{
    UiWin* u = CheckWin(s, 1); int i = ElemIndex(s, u, 2); luaL_checktype(s, 3, LUA_TTABLE);
    FensterElem e; memset(&e, 0, sizeof e); unsigned m = 0;
    FensterElem cur; if (!g_ui->get(u->win, i, &cur)) return 0;
    if (Has(s, 3, "text")) { lua_getfield(s, 3, "text"); U2W(luaL_tolstring(s, -1, 0), e.text, 128); lua_pop(s, 2); m |= FM_TEXT; }
    if (Has(s, 3, "x") || Has(s, 3, "y")) { e.x = FNum(s, 3, "x", cur.x); e.y = FNum(s, 3, "y", cur.y); m |= FM_POS; }
    if (Has(s, 3, "w") || Has(s, 3, "h")) { e.w = FNum(s, 3, "w", cur.w); e.h = FNum(s, 3, "h", cur.h); m |= FM_SIZE; }
    if (Has(s, 3, "size")) { e.size = FNum(s, 3, "size", cur.size); m |= FM_FONT; }
    const char* ck = cur.type == FE_BAR ? "text_color" : "color";
    if (Has(s, 3, ck)) { lua_getfield(s, 3, ck); e.color = ColorArg(s, -1, cur.color); lua_pop(s, 1); m |= FM_COLOR; }
    if (cur.type == FE_BAR && Has(s, 3, "color")) { lua_getfield(s, 3, "color"); e.barColor = ColorArg(s, -1, cur.barColor); lua_pop(s, 1); m |= FM_BARCOLOR; }
    if (Has(s, 3, "tex")) { lua_getfield(s, 3, "tex"); snprintf(e.tex, sizeof e.tex, "%s", luaL_optstring(s, -1, "")); lua_pop(s, 1); m |= FM_TEX; }
    if (Has(s, 3, "value")) { lua_getfield(s, 3, "value"); e.value = lua_isboolean(s, -1) ? (lua_toboolean(s, -1) ? 1.f : 0.f) : (float)lua_tonumber(s, -1); lua_pop(s, 1); m |= FM_VALUE; }
    if (Has(s, 3, "visible")) { lua_getfield(s, 3, "visible"); e.visible = lua_toboolean(s, -1); lua_pop(s, 1); m |= FM_VISIBLE; }
    g_ui->set(u->win, i, &e, m);
    return 0;
}
static int w_get(lua_State* s)
{
    UiWin* u = CheckWin(s, 1); int i = ElemIndex(s, u, 2);
    FensterElem e; if (!g_ui->get(u->win, i, &e)) return 0;
    char t[512]; W2U(e.text, t, sizeof t);
    lua_newtable(s);
    lua_pushstring(s, t); lua_setfield(s, -2, "text");
    if (e.type == FE_CHECK) lua_pushboolean(s, e.value > 0.5f); else lua_pushnumber(s, e.value);
    lua_setfield(s, -2, "value");
    lua_pushboolean(s, e.visible); lua_setfield(s, -2, "visible");
    lua_pushnumber(s, e.x); lua_setfield(s, -2, "x"); lua_pushnumber(s, e.y); lua_setfield(s, -2, "y");
    lua_pushnumber(s, e.w); lua_setfield(s, -2, "w"); lua_pushnumber(s, e.h); lua_setfield(s, -2, "h");
    return 1;
}
static int w_title(lua_State* s) { UiWin* u = CheckWin(s, 1); wchar_t t[96]; U2W(luaL_checkstring(s, 2), t, 96); g_ui->title(u->win, t); return 0; }
static int w_show(lua_State* s)  { UiWin* u = CheckWin(s, 1); g_ui->show(u->win, 1); return 0; }
static int w_hide(lua_State* s)  { UiWin* u = CheckWin(s, 1); g_ui->show(u->win, 0); return 0; }
static int w_visible(lua_State* s) { UiWin* u = CheckWin(s, 1); lua_pushboolean(s, g_ui->visible(u->win)); return 1; }
static int w_close(lua_State* s) { UiWin* u = (UiWin*)luaL_checkudata(s, 1, MT_UIWIN); NeedUi(s); if (g_ui->serial(u->win) == u->serial) g_ui->remove(u->win); return 0; }
static int w_move(lua_State* s)  { UiWin* u = CheckWin(s, 1); g_ui->rect(u->win, (float)luaL_checknumber(s, 2), (float)luaL_checknumber(s, 3), (float)luaL_optnumber(s, 4, -1), (float)luaL_optnumber(s, 5, -1)); return 0; }
static int w_rect(lua_State* s)  { UiWin* u = CheckWin(s, 1); float x = 0, y = 0, w = 0, h = 0; g_ui->getRect(u->win, &x, &y, &w, &h);
    lua_pushnumber(s, x); lua_pushnumber(s, y); lua_pushnumber(s, w); lua_pushnumber(s, h); return 4; }
static int w_tostring(lua_State* s) { UiWin* u = (UiWin*)luaL_checkudata(s, 1, MT_UIWIN); lua_pushfstring(s, "ui.window #%d", u->win); return 1; }

// ---------------------------------------------------------------- replace/hide texts of the game
// All texts of the game go through C3D_LANGUAGE::GetString(id) (LuaApiWaR.dll is already hooked there for status_text).
// Key: text id (number) or the English text itself (exact match). With a building: only
// when the game fetches the text for this building (building in r14/rdi/rbx/rsi/r15 of the caller).
#define MAXREPL 2048        // 0.5.13: 2048 texts of 400 characters (before: 256 of 160), lookup by text id instead of through the whole list
#define REPLLEN 400
typedef struct { int used, id; wchar_t key[128]; wchar_t repl[REPLLEN]; unsigned char* building; } Repl;
static Repl g_repl[MAXREPL]; static volatile LONG g_nrepl; static int g_replTop;      // highest used slot + 1
static short g_replHead[1024], g_replNext[MAXREPL], g_replKeyed[MAXREPL]; static int g_nReplKeyed;   // chains per id (number + 1, 0 = end); entries with a text as key
static void ReplIndex(void)                       // under the write lock
{
    memset(g_replHead, 0, sizeof g_replHead); g_nReplKeyed = 0;
    for (int i = g_replTop - 1; i >= 0; --i) { Repl* e = &g_repl[i]; if (!e->used) continue;
        if (e->key[0]) g_replKeyed[g_nReplKeyed++] = (short)i; else { g_replNext[i] = g_replHead[e->id & 1023]; g_replHead[e->id & 1023] = (short)(i + 1); } }
}
  static SRWLOCK g_replLock = SRWLOCK_INIT;
static int RegHas(unsigned char* b)
{
    return (unsigned char*)g_luaR14 == b || (unsigned char*)g_luaRdi == b || (unsigned char*)g_luaRbx == b ||
           (unsigned char*)g_luaRsi == b || (unsigned char*)g_luaR15 == b;
}
static wchar_t* ReplLookup(int id, wchar_t* r)
{
    if (!g_nrepl) return r;
    wchar_t* out = r; Repl* hitAll = 0;
    AcquireSRWLockShared(&g_replLock);
    int chain_ = g_replHead[id & 1023], kn = 0;
    while (chain_ || kn < g_nReplKeyed) {
        Repl* e; if (chain_) { e = &g_repl[chain_ - 1]; chain_ = g_replNext[chain_ - 1]; } else e = &g_repl[g_replKeyed[kn++]];
        int m = e->id >= 0 ? e->id == id : (r && !wcscmp(r, e->key));
        if (!m) continue;
        if (e->id < 0) e->id = id;                          // remember text -> id (harmless race)
        if (e->building) { if (g_ui && g_ui->drawingBuilding() == e->building) { out = e->repl; hitAll = 0; break; } }
        else if (!hitAll) hitAll = e;
    }
    if (hitAll) out = hitAll->repl;
    ReleaseSRWLockShared(&g_replLock);
    return out;
}
static void ReplClear(void) { AcquireSRWLockExclusive(&g_replLock); memset(g_repl, 0, sizeof g_repl); g_nrepl = 0; g_replTop = 0; ReplIndex(); ReleaseSRWLockExclusive(&g_replLock); }
static int ReplSet(lua_State* s, int keyIdx, const char* repl, unsigned char* b)
{
    int id = -1; wchar_t key[128] = L"";
    if (lua_isinteger(s, keyIdx)) id = (int)lua_tointeger(s, keyIdx); else U2W(luaL_checkstring(s, keyIdx), key, 128);
    AcquireSRWLockExclusive(&g_replLock);
    int k = -1;
    for (int i = 0; i < g_replTop; i++) if (g_repl[i].used && g_repl[i].building == b &&
        ((id >= 0 && g_repl[i].id == id && !g_repl[i].key[0]) || (id < 0 && !wcscmp(g_repl[i].key, key)))) { k = i; break; }
    if (!repl) { if (k >= 0) { g_repl[k].used = 0; g_nrepl--; ReplIndex(); } ReleaseSRWLockExclusive(&g_replLock); return 0; }
    if (k < 0) for (int i = 0; i < MAXREPL; i++) if (!g_repl[i].used) { k = i; g_nrepl++; if (i >= g_replTop) g_replTop = i + 1; break; }
    if (k >= 0) { Repl* e = &g_repl[k]; e->used = 1; e->id = id; wcscpy(e->key, key); U2W(repl, e->repl, REPLLEN); e->building = b; ReplIndex(); }
    ReleaseSRWLockExclusive(&g_replLock);
    if (k < 0) return luaL_error(s, "too many text replacements");
    return 0;
}
// ui.replace_text(key, new)  /  ui.replace_text(key, nil) = undo  /  ui.hide_text(key)
static int l_ui_replace_text(lua_State* s) { return ReplSet(s, 1, lua_isnoneornil(s, 2) ? 0 : luaL_checkstring(s, 2), 0); }
static int l_ui_hide_text(lua_State* s)    { return ReplSet(s, 1, "", 0); }
// win:replace(key, new) / win:hide(key): only in the building window of this building
static int w_replace(lua_State* s) { UiWin* u = CheckWin(s, 1); if (!u->building) return luaL_error(s, "replace: not a building window");
    return ReplSet(s, 2, lua_isnoneornil(s, 3) ? 0 : luaL_checkstring(s, 3), u->building); }
static int w_hidetext(lua_State* s) { UiWin* u = CheckWin(s, 1); if (!u->building) return luaL_error(s, "hide_text: not a building window");
    return ReplSet(s, 2, "", u->building); }

static int l_ui_get(lua_State* s) { NeedUi(s); int w = g_ui->find(luaL_checkstring(s, 1)); if (w < 0) return 0; PushWin(s, w); return 1; }
static int l_ui_remove(lua_State* s) { NeedUi(s); int w = g_ui->find(luaL_checkstring(s, 1)); if (w >= 0) g_ui->remove(w); return 0; }

// ui.open_research_tree(): open the game's research tree
static int l_ui_open_research_tree(lua_State* s) { NeedUi(s); if (g_ui->openResearchTree) g_ui->openResearchTree(); return 0; }

// ---------------------------------------------------------------- 0.8.0: rearrange windows of the game (layout.lua calls these parts)
static volatile int g_layDirty;
static int l_layout_dirty(lua_State* s) { (void)s; g_layDirty = 1; return 0; }
static int l_window_names(lua_State* s) { lua_newtable(s); if (g_ui && g_uiv >= 5) for (int i = 0; g_ui->windowName(i); ++i) { lua_pushstring(s, g_ui->windowName(i)); lua_rawseti(s, -2, i + 1); } return 1; }
static int w_key(lua_State* s) { UiWin* u = (UiWin*)luaL_checkudata(s, 1, MT_UIWIN); if (!g_ui || g_ui->serial(u->win) != u->serial) { lua_pushnil(s); return 1; } lua_pushfstring(s, "%d:%d", u->win, (int)u->serial); return 1; }
static int w_rows(lua_State* s)
{
    UiWin* u = CheckWin(s, 1); static LayoutRow r[200]; int n = g_ui->rows(u->win, r, 200); lua_newtable(s); char t[400];
    for (int i = 0; i < n; ++i) { lua_newtable(s); lua_pushnumber(s, r[i].y); lua_setfield(s, -2, "y"); lua_pushnumber(s, r[i].x); lua_setfield(s, -2, "x"); if (r[i].bar > 0) { lua_pushnumber(s, r[i].bar); lua_setfield(s, -2, "width"); }
        lua_pushstring(s, r[i].icon); lua_setfield(s, -2, "icon"); lua_newtable(s); for (int k = 0; k < r[i].ntext; ++k) { W2U(r[i].text[k], t, sizeof t); lua_pushstring(s, t); lua_rawseti(s, -2, k + 1); } lua_setfield(s, -2, "texts"); lua_rawseti(s, -2, i + 1); }
    return 1;
}
static void LayId(lua_State* s, int t, const char* k, char* icon, wchar_t* text, int* nth)
{
    lua_getfield(s, t, k);
    if (lua_istable(s, -1)) { int i = lua_gettop(s); lua_getfield(s, i, "icon"); snprintf(icon, 64, "%s", luaL_optstring(s, -1, "")); lua_getfield(s, i, "text"); U2W(luaL_optstring(s, -1, ""), text, 64); lua_getfield(s, i, "nth"); *nth = (int)luaL_optinteger(s, -1, 1); lua_settop(s, i); }
    lua_pop(s, 1);
}
static int w_layout(lua_State* s)
{
    UiWin* u = CheckWin(s, 1); luaL_checktype(s, 2, LUA_TTABLE); static LayoutRule r[LAYOUT_MAX]; memset(r, 0, sizeof r); int n = (int)lua_rawlen(s, 2); if (n > LAYOUT_MAX) n = LAYOUT_MAX;
    for (int i = 0; i < n; ++i) { LayoutRule* q = &r[i]; lua_rawgeti(s, 2, i + 1); int t = lua_gettop(s);
        q->role_ = (int)FNum(s, t, "role_", 0); LayId(s, t, "a", q->aicon, q->atext, &q->anth); LayId(s, t, "b", q->bicon, q->btext, &q->bnth);
        lua_getfield(s, t, "after"); q->after = lua_toboolean(s, -1); lua_pop(s, 1); q->x = FNum(s, t, "x", 0); q->y = FNum(s, t, "y", 0); q->w = FNum(s, t, "w", 0); q->h = FNum(s, t, "h", 0);
        q->value = FNum(s, t, "v", -1); q->size = FNum(s, t, "size", 22); lua_getfield(s, t, "color"); q->color = ColorArg(s, -1, 0xFF000000u); lua_pop(s, 1);
        lua_getfield(s, t, "icon"); if (lua_isstring(s, -1)) snprintf(q->icon, sizeof q->icon, "%s", lua_tostring(s, -1)); lua_pop(s, 1);
        lua_getfield(s, t, "text"); if (lua_isstring(s, -1)) U2W(lua_tostring(s, -1), q->text, 128); lua_pop(s, 1); lua_getfield(s, t, "title"); if (lua_isstring(s, -1)) U2W(lua_tostring(s, -1), q->title, 64); lua_settop(s, t - 1); }
    g_ui->layout(u->win, r, n); return 0;
}
static int w_layvalue(lua_State* s) { UiWin* u = CheckWin(s, 1); g_ui->layoutValue(u->win, (int)luaL_checkinteger(s, 2) - 1, (float)luaL_checknumber(s, 3)); return 0; }
static int UiLayoutOk(void) { return g_ui && g_uiv >= 5; }
static void LayoutTick(void)
{
    static DWORD lastSec; int fullSec = GetTickCount() - lastSec >= 1000; if (g_uiv < 5 || (!fullSec && !g_layDirty)) return; if (fullSec) lastSec = GetTickCount(); g_layDirty = 0;
    lua_getglobal(L, "__layout_tick"); if (!lua_isfunction(L, -1)) { lua_pop(L, 1); return; } lua_pushboolean(L, fullSec); Call(L, 1, 0, "window layout");
}
static void UiOpen(lua_State* s)
{
    ReplClear();                       // replacements belong to the old Lua state
    lua_newtable(s); lua_setfield(s, LUA_REGISTRYINDEX, "ui_cb");
    static const luaL_Reg m[] = { {"text", w_text}, {"button", w_button}, {"check", w_check}, {"bar", w_bar}, {"image", w_image},
        {"set", w_set}, {"get", w_get}, {"title", w_title}, {"show", w_show}, {"hide", w_hide}, {"visible", w_visible},
        {"close", w_close}, {"move", w_move}, {"rect", w_rect}, {"replace", w_replace}, {"hide_text", w_hidetext}, {"__key", w_key}, {"__rows", w_rows}, {"__layout", w_layout}, {"__value", w_layvalue}, {0, 0} };
    luaL_newmetatable(s, MT_UIWIN);
    luaL_newlib(s, m); lua_pushvalue(s, -1); lua_setfield(s, LUA_REGISTRYINDEX, "ui_methods"); lua_setfield(s, -2, "__index");
    lua_pushcfunction(s, w_tostring); lua_setfield(s, -2, "__tostring"); lua_pushliteral(s, "window"); lua_setfield(s, -2, "__metatable");
    lua_pop(s, 1);
    static const luaL_Reg f[] = { {"window", l_ui_window}, {"open_research_tree", l_ui_open_research_tree}, {"get", l_ui_get}, {"remove", l_ui_remove},
        {"replace_text", l_ui_replace_text}, {"hide_text", l_ui_hide_text}, {0, 0} };
    luaL_newlib(s, f);
    lua_pushboolean(s, g_ui != 0); lua_setfield(s, -2, "available"); lua_getfield(s, LUA_REGISTRYINDEX, "ui_methods"); lua_setfield(s, -2, "__methods");
    lua_setglobal(s, "ui");
}

// pass clicks from window.dll to the Lua callbacks (under g_L, in the game tick or the pause thread)
static void UiPoll(void)
{
    if (!g_ui || !L) return;
    FensterEvent ev; int n = 0;
    while (n++ < 64 && g_ui->poll(&ev)) {
        if (ev.kind == FEV_BWOPEN) {           // building window opened: on_building_window(b, win)
            unsigned char* b = (unsigned char*)(uintptr_t)ev.data;
            if (!IsBuilding(b) || g_ui->serial(ev.win) != ev.serial) continue;
            lua_getfield(L, LUA_REGISTRYINDEX, "events"); lua_getfield(L, -1, "building_window");
            int nh = (int)lua_rawlen(L, -1);
            // one common win for all scripts: their rows stand below each other instead of on top of each other
            PushWin(L, ev.win); ((UiWin*)lua_touserdata(L, -1))->building = b;
            int wi = lua_gettop(L);
            for (int i = 1; i <= nh; ++i) { lua_rawgeti(L, -2, i); PushB(L, b); lua_pushvalue(L, wi);
                Call(L, 2, 0, "on_building_window"); }
            lua_pop(L, 3);
            continue;
        }
        if (ev.kind == FEV_BWCLOSE) continue;
        if (ev.kind == FEV_GWOPEN) {           // 0.8.0: named window of the game, on_window(name, win)
            const char* nm = g_ui->windowName(ev.elem); if (!nm || g_ui->serial(ev.win) != ev.serial) continue;
            lua_getglobal(L, "__window_open"); if (!lua_isfunction(L, -1)) { lua_pop(L, 1); continue; }
            lua_pushstring(L, nm); PushWin(L, ev.win); Call(L, 2, 0, "on_window"); continue;
        }
        if (ev.kind == FEV_CLICK && ev.elem >= LAYOUT_CLICK) {      // button in an inserted row (layout.lua)
            lua_getglobal(L, "__layout_click"); if (!lua_isfunction(L, -1)) { lua_pop(L, 1); continue; }
            char lk[32]; snprintf(lk, sizeof lk, "%d:%d", ev.win, (int)ev.serial); lua_pushstring(L, lk); lua_pushinteger(L, ev.elem - LAYOUT_CLICK + 1); Call(L, 2, 0, "ui on_click"); continue;
        }
        char k[48]; snprintf(k, sizeof k, "%d:%u:%d", ev.win, ev.serial, ev.kind == FEV_CLOSE ? -1 : ev.elem);
        lua_getfield(L, LUA_REGISTRYINDEX, "ui_cb");
        if (!lua_istable(L, -1)) { lua_pop(L, 1); continue; }
        lua_getfield(L, -1, k);
        if (lua_isfunction(L, -1)) {
            int na = 0;
            if (ev.kind == FEV_CHANGE) { lua_pushboolean(L, ev.value > 0.5f); na = 1; }
            Call(L, na, 0, ev.kind == FEV_CLOSE ? "ui on_close" : ev.kind == FEV_CHANGE ? "ui on_change" : "ui on_click");
        } else lua_pop(L, 1);
        lua_pop(L, 1);
    }
    LayoutTick();
}

// ---------------------------------------------------------------- reload when scripts change
static unsigned long long StampDir(const char* rel, unsigned long long s)
{
    char pat[MAX_PATH * 2]; WIN32_FIND_DATAA fd; LuaPath(pat, sizeof pat - 8, rel); strcat(pat, "*.lua");
    HANDLE h = FindFirstFileA(pat, &fd); if (h == INVALID_HANDLE_VALUE) return s;
    do { s = s * 1099511628211ull ^ (((unsigned long long)fd.ftLastWriteTime.dwHighDateTime << 32) | fd.ftLastWriteTime.dwLowDateTime) ^ ((unsigned long long)fd.nFileSizeLow << 20);
         for (const char* c = fd.cFileName; *c; ++c) s = s * 31 + (unsigned char)*c; } while (FindNextFileA(h, &fd));
    FindClose(h); return s;
}
static unsigned long long ScriptStamp(void)        // 0.6.0: also research\ and mods\<mod>\ (with their research\)
{
    unsigned long long s = StampDir("research\\", StampDir("", 14695981039346656037ull)); static char m[64][MAX_PATH]; int n = ModList(m, 64); char rel[MAX_PATH];
    for (int i = 0; i < n; ++i) { snprintf(rel, sizeof rel, "mods\\%s\\", m[i]); s = StampDir(rel, s); snprintf(rel, sizeof rel, "mods\\%s\\research\\", m[i]); s = StampDir(rel, s); }
    return s;
}
static unsigned long long g_stamp; static DWORD g_stampAt;
static void ReloadState(void);   // in part_b.c (needs NewState/LoadFrom/RunScripts)
static void CheckReload(void)
{
    if (!L || GetTickCount() - g_stampAt < 1000) return;
    g_stampAt = GetTickCount();
    unsigned long long st = ScriptStamp();
    if (!g_stamp) { g_stamp = st; return; }
    if (st != g_stamp) { g_stamp = st; LOG("scripts changed - reloading"); ReloadState(); }
}
