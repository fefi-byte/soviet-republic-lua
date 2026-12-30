// titles.c - names of building and vehicle types in the language of the player (included by part_b.c, 0.18.0)
// $NAME_STR in a building.ini or script.ini knows one language only. The game gives such a name a text number below 0; whoever asks for this number
// (windows, menus, lists) gets the text of a script instead.
typedef struct { int id; wchar_t txt[64]; } Title;
static Title g_title[1024]; static volatile int g_nTitle;
wchar_t* TitleOf(int id) { if (id < 0) for (int i = 0; i < g_nTitle; ++i) if (g_title[i].id == id) return g_title[i].txt; return 0; }
static void TitleSet(int id, const char* u)
{
    wchar_t w[64]; if (id >= 0) return; if (!MultiByteToWideChar(CP_UTF8, 0, u, -1, w, 64)) w[63] = 0; int i = 0; while (i < g_nTitle && g_title[i].id != id) ++i;
    if (i == 1024) return; wcscpy(g_title[i].txt, w); g_title[i].id = id; if (i == g_nTitle) ++g_nTitle;
}
// building_title("/my_hut", "Holzhaus") -> number of building types; only names given with $NAME_STR
static int l_building_title(lua_State* s)
{
    const char *p = luaL_checkstring(s, 1), *u = luaL_checkstring(s, 2); int k = 0; unsigned char *t = *(unsigned char**)(g_exe + 0xA30AF0), *e = *(unsigned char**)(g_exe + 0xA30AF8); if (strlen(u) > 120) return luaL_error(s, "building_title: the name is too long");
    for (; t && t < e; t += 0xE98) { const char* n = TName(t); if (!strncmp(n, "MIRRORZ_", 8)) n += 8; const char* q = p[0] == '/' ? p + 1 : p; size_t ln = strlen(n), lq = strlen(q);
        if (strcmp(n, q) && !(ln > lq && n[ln - lq - 1] == '/' && !strcmp(n + ln - lq, q))) continue; if (*(int*)(t + 0x200) < 0) { TitleSet(*(int*)(t + 0x200), u); ++k; } }
    lua_pushinteger(s, k); return 1;
}
// vehicle_title("/my_truck", "Lastwagen") -> number of vehicle types; the first value as in vehicle_types
static int l_vehicle_title(lua_State* s)
{
    VFilter f = VehFilter(s, 1); const char* u = luaL_checkstring(s, 2); unsigned char* b; int k = 0, n = VehList(&b); if (strlen(u) > 120) return luaL_error(s, "vehicle_title: the name is too long");
    for (int i = 0; i < n; ++i) { unsigned char* t = b + (size_t)i * VT_SIZE; if (t[0] && VehIs(&f, t) && *(int*)(t + VT_TEXT) < 0) { TitleSet(*(int*)(t + VT_TEXT), u); ++k; } }
    lua_pushinteger(s, k); return 1;
}
