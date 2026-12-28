-- mods.lua - built into LuaApiWaR.dll (0.6.0): separate mods, settings, keys.
--   plugins/lua/mods/<folder>/main.lua   every mod runs in its own environment (own global names, own "data")
--   include("part.lua")                  another file of the mod, run once, its return value is remembered
--   mods.<folder>                        what main.lua returns to other mods with return
--   settings{ ... }                      tab of the mod in the settings window (key F8)
--   on_key("F7", fn)                     key, only while the game is in the foreground
local load_file, watch_keys = __mod_load, __key_watch
__mod_load, __key_watch = nil, nil

-- 0.10.0: api_version("0.10") -> true when the plugin is at least this new; api_version() -> "0.10.0"
function api_version(min)
  if min == nil then return WRSR_LUA_VERSION end
  local a, b = {}, {}; for n in tostring(WRSR_LUA_VERSION):gmatch("%d+") do a[#a + 1] = tonumber(n) end; for n in tostring(min):gmatch("%d+") do b[#b + 1] = tonumber(n) end
  for i = 1, math.max(#a, #b) do local x, y = a[i] or 0, b[i] or 0; if x ~= y then return x > y end end
  return true
end

local function is_german() local t = game_text and game_text(19047); return t and t:find("Forschungsbaum", 1, true) ~= nil end
local function T(v)
  if type(v) ~= "table" then return v end
  return is_german() and v.de or v.en or v.de or ""
end
-- 0.7.0: title and missing of need_add/need_set may be { de=, en= }
for _, f in ipairs{ "need_add", "need_set" } do
  local c = _G[f]
  if c then _G[f] = function(...) local a = table.pack(...); local t = a[a.n]; if type(t) == "table" then local n = {}; for k, v in pairs(t) do n[k] = v end; n.title = T(t.title); n.missing = T(t.missing)
      if n.title and not n.missing then n.missing = (is_german() and "Nicht bekommen: " or "Unable to get: ") .. n.title end; a[a.n] = n end; return c(table.unpack(a, 1, a.n)) end end
end
local function part_of(name) data[name] = type(data[name]) == "table" and data[name] or {}; return data[name] end

-- ---------------------------------------------------------------- keys
local KEYCODE = { SPACE = 32, TAB = 9, HOME = 36, END = 35, INSERT = 45, DELETE = 46, PAGEUP = 33, PAGEDOWN = 34 }
for i = 1, 12 do KEYCODE["F" .. i] = 111 + i end
for i = 0, 25 do local c = string.char(65 + i); KEYCODE[c] = 65 + i end
for i = 0, 9 do KEYCODE[tostring(i)] = 48 + i end
local PRESS_FN = {}
function on_key(keyname, fn)
  local vk = KEYCODE[tostring(keyname):upper()]
  if not vk then error("on_key: unknown key '" .. tostring(keyname) .. "' (F1-F12, A-Z, 0-9, SPACE, TAB, HOME, END, INSERT, DELETE, PAGEUP, PAGEDOWN)", 2) end
  if type(fn) ~= "function" then error("on_key: function expected", 2) end
  if not PRESS_FN[vk] then PRESS_FN[vk] = {}; watch_keys(vk) end
  table.insert(PRESS_FN[vk], fn)
end
function __key_pressed(vk)                              -- called by LuaApiWaR.dll
  for _, f in ipairs(PRESS_FN[vk] or {}) do local ok, e = pcall(f); if not ok then log("on_key: " .. tostring(e)) end end
end

-- ---------------------------------------------------------------- weather (weather.c)
-- weather_start("rain" | "snow" [, days]) -> true, or nil and the reason. The game does not save the weather, so the end is kept here.
do
  local start_, until_, stop_ = __weather_start, __weather_until, weather_stop
  __weather_start, __weather_until = nil, nil
  function weather_start(kind, days)
    local e, why = start_(kind, days); if not e then return nil, why end
    part_of("__weather")[kind] = e; return true
  end
  function weather_stop(kind)
    local t = part_of("__weather"); if kind == nil then t.rain, t.snow = nil, nil else t[kind] = nil end
    return stop_(kind)
  end
  for _, k in ipairs{ "rain", "snow" } do local t = part_of("__weather"); if type(t[k]) ~= "number" or not until_(k, t[k]) then t[k] = nil end end
end

-- ---------------------------------------------------------------- settings
-- One window (key F8), one tab per mod. settings{ tab = "other_mod" } puts the entries into the tab of another mod, below its own.
local MODPAGES, SETWIN, TABLIST, SHEET = {}, nil, 1, 1
local WIN_W, WIN_H, TAB_W, TAB_H, PAGE_H = 856, 580, 210, 34, 420    -- the tabs are on the left, PAGE_H: room for entries
local TABS_PER_LIST = 12
local draw_page
local function round_to(p, v)
  v = math.max(p.min, math.min(p.max, p.min + math.floor((v - p.min) / p.step + 0.5) * p.step))
  return math.type(p.default) == "integer" and math.type(p.step) == "integer" and math.type(p.min) == "integer" and math.floor(v + 0.5) or v
end
local function valid_(p, v)
  if p.role_ == "check" then return type(v) == "boolean" end
  if p.role_ == "choice" then for _, c in ipairs(p.choices) do if c == v then return true end end return false end
  return type(v) == "number" and v >= p.min and v <= p.max
end
local function set_value(s, p, v)
  if p.role_ == "number" then v = round_to(p, v) end
  if not valid_(p, v) or s.values_[p.id] == v then return end
  s.values_[p.id] = v
  local t = part_of("__settings"); t[s.id] = t[s.id] or {}; if v == p.default then t[s.id][p.id] = nil else t[s.id][p.id] = v end
  if p.on_change then local ok, e = pcall(p.on_change, v); if not ok then log("settings " .. s.id .. "." .. p.id .. ": " .. tostring(e)) end end
end
local ISTEXT = { string = true, ["function"] = true, table = true }
-- settings{ id=, title=, tab=, { id=, title=, default=, min=, max=, step=, unit=, choices=, names=, on_change= }, { heading= }, { text= }, { button=, on_click= }, ... }
-- -> table with the current values
function settings(d)
  local function f(ok, t) if not ok then error("settings: " .. t, 3) end end
  f(type(d) == "table", "table expected")
  local s = { id = tostring(d.id or "scripts"), title = d.title or d.id or "Scripts", tab = d.tab and tostring(d.tab), values_ = {}, rowlist = {} }
  for _, x in ipairs(MODPAGES) do f(x.id ~= s.id, "'" .. s.id .. "' already has settings (use one settings{} per mod)") end
  local before_ = part_of("__settings")[s.id] or {}
  for i, p in ipairs(d) do
    f(type(p) == "table", "entry " .. i .. " is not a table")
    local q = {}; for k, v in pairs(p) do q[k] = v end
    if q.heading ~= nil then q.role_ = "heading"; f(ISTEXT[type(q.heading)], "entry " .. i .. ": heading is not a text")
    elseif q.button ~= nil then q.role_ = "button"; f(type(q.on_click) == "function", "entry " .. i .. ": a button needs on_click = function() ... end")
    elseif q.text ~= nil and q.id == nil then q.role_ = "text"; f(ISTEXT[type(q.text)], "entry " .. i .. ": text is not a text or a function")
    else
      f(type(q.id) == "string", "entry " .. i .. " needs an id (or heading, text, button)")
      f(q.title, "'" .. q.id .. "' needs a title"); f(s.values_[q.id] == nil, "'" .. q.id .. "' exists twice")
      if q.choices then q.role_ = "choice"; if q.default == nil then q.default = q.choices[1] end
      elseif type(q.default) == "boolean" then q.role_ = "check"
      else
        q.role_ = "number"; q.step = q.step or 1
        f(type(q.default) == "number" and type(q.min) == "number" and type(q.max) == "number" and q.min < q.max and q.step > 0, "'" .. q.id .. "' needs a default (true/false, a number with min and max, or choices)")
      end
      f(valid_(q, q.default), "'" .. q.id .. "': default is not allowed")
      local v = before_[q.id]; if v == nil or not valid_(q, v) then v = q.default end
      s.values_[q.id] = v
    end
    s.rowlist[#s.rowlist + 1] = q
  end
  MODPAGES[#MODPAGES + 1] = s
  return s.values_
end

local function value_of(p, v)
  if p.role_ == "choice" then for i, c in ipairs(p.choices) do if c == v then return T(p.names and p.names[i] or c) end end end
  local t = math.type(v) == "integer" and tostring(v) or string.format("%.2f", v):gsub("0+$", ""):gsub("%.$", "")
  if is_german() then t = t:gsub("%.", ",") end
  return t .. (p.unit and " " .. T(p.unit) or "")
end
local function text_of(p) local t = p.text; if type(t) == "function" then local ok, r = pcall(t); t = ok and r or ok and "" or "error: " .. tostring(r) end return tostring(T(t)) end
local function short(t, n) t = tostring(t); if (utf8.len(t) or 0) <= n then return t end return t:sub(1, utf8.offset(t, n - 1) - 1) .. "..." end
-- tabs: every mod with settings of its own; a mod with tab = "other" is a section of the other tab, or has its own tab if the other mod is missing
local function tabs()
  local byid, list = {}, {}
  for _, s in ipairs(MODPAGES) do byid[s.id] = s end
  for _, s in ipairs(MODPAGES) do s.host = s.tab and s.tab ~= s.id and byid[s.tab] and not byid[s.tab].tab and byid[s.tab] or nil end
  for _, s in ipairs(MODPAGES) do if not s.host then
    local t = { id = s.id, title = s.title, rows = {} }
    for _, p in ipairs(s.rowlist) do t.rows[#t.rows + 1] = { s = s, p = p } end
    for _, c in ipairs(MODPAGES) do if c.host == s and #c.rowlist > 0 then
      t.rows[#t.rows + 1] = { s = c, p = { role_ = "heading", heading = c.title } }
      for _, p in ipairs(c.rowlist) do t.rows[#t.rows + 1] = { s = c, p = p } end
    end end
    if #t.rows > 0 then list[#list + 1] = t end
  end end
  return list
end
local function height_of(p)
  if p.role_ == "heading" then return 36 elseif p.role_ == "text" then return 26 elseif p.role_ == "button" then return p.help and 54 or 40 end
  return p.help and 48 or 34
end
local function sheets_of(t)                                          -- a new sheet when the room is used up; a heading does not stay alone at the end
  local out, y = { {} }, 0
  for i, r in ipairs(t.rows) do
    local h = height_of(r.p); local need = h + (r.p.role_ == "heading" and t.rows[i + 1] and height_of(t.rows[i + 1].p) or 0)
    if y + need > PAGE_H and #out[#out] > 0 then out[#out + 1] = {}; y = 0 end
    table.insert(out[#out], r); y = y + h
  end
  return out
end
local LIVE = {}                                                      -- texts with a function on the open page
draw_page = function()
  local list = tabs(); if #list == 0 then return end
  local mem, now = part_of("__settings"), 1
  for i, t in ipairs(list) do if t.id == mem.__tab then now = i end end
  local tab = list[now]; local x, y = 160, 160
  if SETWIN then local ok, a, b = pcall(function() return SETWIN:rect() end); if ok and a then x, y = a, b end end
  local w = ui.window{ id = "wrpp_settings", title = T{ de = "Einstellungen der Mods", en = "Mod settings" }, x = x, y = y, w = WIN_W, h = WIN_H, on_close = function() SETWIN = nil end }
  SETWIN, LIVE = w, {}
  -- left: the tabs
  local lists = math.ceil(#list / TABS_PER_LIST); if TABLIST > lists then TABLIST = 1 end
  for k = 1, TABS_PER_LIST do
    local i = (TABLIST - 1) * TABS_PER_LIST + k; local t = list[i]; if not t then break end
    w:button{ id = "tab" .. i, text = short(T(t.title), 24), x = i == now and 8 or 0, y = (k - 1) * TAB_H, w = TAB_W - (i == now and 0 or 8), h = TAB_H - 4, size = 15, color = i == now and "#B02020" or "#404040",
      on_click = function() mem.__tab = t.id; SHEET = 1; draw_page() end }
  end
  if lists > 1 then w:button{ id = "tabs_more", text = string.format(T{ de = "Weitere Mods (%d/%d)", en = "More mods (%d/%d)" }, TABLIST, lists), x = 0, y = TABS_PER_LIST * TAB_H + 6, w = TAB_W - 8, h = TAB_H - 4, size = 14,
    on_click = function() TABLIST = TABLIST % lists + 1; draw_page() end } end
  -- right: the page of the mod
  local X, yy = TAB_W + 24, 40
  local sheets = sheets_of(tab); if SHEET > #sheets then SHEET = 1 end
  w:text{ id = "tabtitle", text = short(T(tab.title), 48), x = X, y = 0, size = 20, color = "#B02020" }
  for i, r in ipairs(sheets[SHEET]) do
    local s, p = r.s, r.p; local v = p.id and s.values_[p.id]
    if p.role_ == "heading" then w:text{ text = short(T(p.heading), 56), x = X, y = yy + 8, size = 17, color = "#7A2A20" }
    elseif p.role_ == "text" then
      w:text{ id = "t" .. i, text = short(text_of(p), 90), x = X, y = yy, size = 15, color = p.color }
      if type(p.text) == "function" then LIVE["t" .. i] = p end
    elseif p.role_ == "button" then
      w:button{ text = short(T(p.button), 40), x = X, y = yy, w = 280, h = 32, size = 16, on_click = function()
        local ok, e = pcall(p.on_click); if not ok then log("settings " .. s.id .. ": " .. tostring(e)) end
        if SETWIN then draw_page() end end }
      if p.help then w:text{ text = short(T(p.help), 90), x = X + 12, y = yy + 34, size = 13, color = "#7A7A7A" } end
    elseif p.role_ == "check" then
      w:check{ text = tostring(T(p.title)), x = X, y = yy, value = v, on_change = function(an) set_value(s, p, an) end }
    else
      w:text{ text = tostring(T(p.title)), x = X, y = yy + 4, size = 16 }
      local id = "v" .. i
      local function fresh_v() local n = s.values_[p.id]
        if p.role_ == "number" then w:set(id, { value = (n - p.min) / (p.max - p.min), text = value_of(p, n) }) else w:set(id, { text = value_of(p, n) }) end end
      local function step_by(k)
        if p.role_ == "number" then set_value(s, p, s.values_[p.id] + k * p.step)
        else for n, c in ipairs(p.choices) do if c == s.values_[p.id] then set_value(s, p, p.choices[(n - 1 + k) % #p.choices + 1]); break end end end
        fresh_v()
      end
      w:button{ text = p.role_ == "number" and "-" or "<", x = X + 330, y = yy, w = 34, h = 28, on_click = function() step_by(-1) end }
      if p.role_ == "number" then w:bar{ id = id, x = X + 372, y = yy + 2, w = 168, h = 24, value = (v - p.min) / (p.max - p.min), text = value_of(p, v) }
      else w:text{ id = id, x = X + 376, y = yy + 4, text = value_of(p, v), size = 16 } end
      w:button{ text = p.role_ == "number" and "+" or ">", x = X + 548, y = yy, w = 34, h = 28, on_click = function() step_by(1) end }
    end
    if p.help and p.role_ ~= "button" and p.id then w:text{ text = tostring(T(p.help)), x = X + 12, y = yy + 28, size = 13, color = "#7A7A7A" } end
    yy = yy + height_of(p)
  end
  -- below: next sheet, reset, note
  local by = 40 + PAGE_H + 6
  if #sheets > 1 then
    w:button{ id = "sheet", text = string.format(T{ de = "Weiter (%d/%d)", en = "Next (%d/%d)" }, SHEET, #sheets), x = X, y = by, w = 150, h = 32, on_click = function() SHEET = SHEET % #sheets + 1; draw_page() end }
  end
  local any; for _, r in ipairs(tab.rows) do any = any or r.p.id end
  if any then w:button{ id = "reset", text = T{ de = "Zurücksetzen", en = "Reset" }, x = X + 432, y = by, w = 150, h = 32, on_click = function() for _, r in ipairs(tab.rows) do if r.p.id then set_value(r.s, r.p, r.p.default) end end; draw_page() end } end
  w:text{ text = T{ de = "Gilt für diesen Spielstand. Öffnen und schließen: Taste ", en = "Applies to this save. Open and close: key " } .. SETTINGS_KEY, x = X, y = by + 38, size = 13, color = "#7A7A7A" }
end
local function is_open() if not SETWIN then return false end local ok, da = pcall(function() return SETWIN:visible() end); return ok and da end
-- ui.open_settings(): open or close. ui.open_settings("my_mod"): open with the tab of this mod
local function toggle_window(name)
  if not (ui and ui.window) or #tabs() == 0 then return end
  if type(name) == "string" then
    for _, s in ipairs(MODPAGES) do if s.id == name then part_of("__settings").__tab = s.host and s.host.id or name; SHEET = 1 end end
    draw_page(); return
  end
  if is_open() then pcall(function() SETWIN:close() end); SETWIN = nil; return end
  draw_page()
end
if ui then ui.open_settings = toggle_window end
on_key(SETTINGS_KEY, toggle_window)
on_day(function() if is_open() then for id, p in pairs(LIVE) do pcall(function() SETWIN:set(id, { text = short(text_of(p), 90) }) end) end end end)
on_load(function()
  local t = part_of("__settings")
  if #tabs() > 0 and not t.__told and ui and ui.window then t.__told = true
    pcall(notify, T{ de = "Einstellungen der Mods", en = "Mod settings" }, T{ de = "Einstellungen öffnen mit der Taste ", en = "Open the settings with the key " } .. SETTINGS_KEY .. ".") end
end)

-- ---------------------------------------------------------------- Mods
mods = {}
local UMG = {}
function __mod_env(name)
  if UMG[name] then return UMG[name] end
  local caption_, loaded_files = name, {}
  local e = setmetatable({}, { __index = _G })
  e._G, e.MOD = e, name
  e.data = {}; part_of("__mods")[name] = type(part_of("__mods")[name]) == "table" and part_of("__mods")[name] or e.data; e.data = part_of("__mods")[name]
  e.log = function(t) log("[" .. name .. "] " .. tostring(t)) end
  e.print = function(...) local o = {}; for i = 1, select("#", ...) do o[i] = tostring((select(i, ...))) end; log("[" .. name .. "] " .. table.concat(o, " ")) end
  e.rule = function(r) if type(r) == "table" and not r.source then local k = {}; for a, b in pairs(r) do k[a] = b end; k.source = name; r = k end return rule(r) end
  e.settings = function(d) if type(d) == "table" then d.id = name; d.title = d.title or caption_ end return settings(d) end
  e.include = function(filename)
    if type(filename) ~= "string" or filename:find("%.%.") or filename:find("^[/\\]") or filename:find(":") then error("include: file name inside the mod folder expected", 2) end
    if not filename:find("%.lua$") then filename = filename .. ".lua" end
    if loaded_files[filename] == nil then
      local f, err = load_file("mods\\" .. name .. "\\" .. filename:gsub("/", "\\"), e)
      if not f then error("include: " .. tostring(err), 2) end
      loaded_files[filename] = true; local r = f(); if r ~= nil then loaded_files[filename] = r end
    end
    return loaded_files[filename]
  end
  UMG[name] = e
  return e
end
function __mod_run(name)
  local f, err = load_file("mods\\" .. name .. "\\main.lua", __mod_env(name))
  if not f then error(err, 0) end
  local r = f()
  mods[name] = r == nil and true or r
end
