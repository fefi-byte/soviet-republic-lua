-- mods.lua - built into LuaApiWaR.dll (0.6.0): separate mods, settings, keys.
--   plugins/lua/mods/<folder>/main.lua   every mod runs in its own environment (own global names, own "data")
--   include("part.lua")                  another file of the mod, run once, its return value is remembered
--   mods.<folder>                        what main.lua returns to other mods with return
--   settings{ ... }                      values for the settings window (key F8)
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

-- ---------------------------------------------------------------- settings
local MODPAGES, PAGE_MOD, SHEET, SETWIN = {}, 1, 1, nil
local LINES_PER_SHEET = 8                                        -- per page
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
-- settings{ id=, title=, { id=, title=, default=, min=, max=, step=, unit=, choices=, names=, on_change= }, ... } -> table with the current values
function settings(d)
  local function f(ok, t) if not ok then error("settings: " .. t, 3) end end
  f(type(d) == "table", "table expected")
  local s = { id = tostring(d.id or "scripts"), title = d.title or d.id or "Scripts", values_ = {}, rowlist = {} }
  for _, x in ipairs(MODPAGES) do f(x.id ~= s.id, "'" .. s.id .. "' already has settings (use one settings{} per mod)") end
  local before_ = part_of("__settings")[s.id] or {}
  for i, p in ipairs(d) do
    f(type(p) == "table" and type(p.id) == "string", "entry " .. i .. " needs an id")
    f(p.title, "'" .. p.id .. "' needs a title"); f(s.values_[p.id] == nil, "'" .. p.id .. "' exists twice")
    local q = {}; for k, v in pairs(p) do q[k] = v end
    if q.choices then q.role_ = "choice"; if q.default == nil then q.default = q.choices[1] end
    elseif type(q.default) == "boolean" then q.role_ = "check"
    else
      q.role_ = "number"; q.step = q.step or 1
      f(type(q.default) == "number" and type(q.min) == "number" and type(q.max) == "number" and q.min < q.max and q.step > 0, "'" .. q.id .. "' needs a default (true/false, a number with min and max, or choices)")
    end
    f(valid_(q, q.default), "'" .. q.id .. "': default is not allowed")
    local v = before_[q.id]; if v == nil or not valid_(q, v) then v = q.default end
    s.values_[q.id] = v; s.rowlist[#s.rowlist + 1] = q
  end
  f(#s.rowlist > 0, "no entries")
  MODPAGES[#MODPAGES + 1] = s
  return s.values_
end

local function value_of(p, v)
  if p.role_ == "choice" then for i, c in ipairs(p.choices) do if c == v then return T(p.names and p.names[i] or c) end end end
  local t = math.type(v) == "integer" and tostring(v) or string.format("%.2f", v):gsub("0+$", ""):gsub("%.$", "")
  if is_german() then t = t:gsub("%.", ",") end
  return t .. (p.unit and " " .. T(p.unit) or "")
end
draw_page = function()
  local s = MODPAGES[PAGE_MOD]; if not s then return end
  local x, y = 160, 160
  if SETWIN then local ok, a, b = pcall(function() return SETWIN:rect() end); if ok and a then x, y = a, b end end
  local w = ui.window{ id = "wrpp_settings", title = T{ de = "Einstellungen: ", en = "Settings: " } .. tostring(T(s.title)), x = x, y = y, w = 620, h = 520,
    on_close = function() SETWIN = nil end }
  SETWIN = w
  local yy = 0
  if #MODPAGES > 1 then                                   -- switch between the mods
    w:button{ text = "<", x = 0, y = 0, w = 40, h = 30, on_click = function() PAGE_MOD = (PAGE_MOD - 2) % #MODPAGES + 1; SHEET = 1; draw_page() end }
    w:text{ text = string.format("%s  (%d/%d)", tostring(T(s.title)), PAGE_MOD, #MODPAGES), x = 56, y = 4, size = 18, color = "#B02020" }
    w:button{ text = ">", x = 540, y = 0, w = 40, h = 30, on_click = function() PAGE_MOD = PAGE_MOD % #MODPAGES + 1; SHEET = 1; draw_page() end }
    yy = 42
  end
  local sheets = math.ceil(#s.rowlist / LINES_PER_SHEET)
  for i = (SHEET - 1) * LINES_PER_SHEET + 1, math.min(#s.rowlist, SHEET * LINES_PER_SHEET) do
    local p, v = s.rowlist[i], s.values_[s.rowlist[i].id]
    if p.role_ == "check" then
      w:check{ text = tostring(T(p.title)), x = 0, y = yy, value = v, on_change = function(an) set_value(s, p, an) end }
    else
      w:text{ text = tostring(T(p.title)), x = 0, y = yy + 4, size = 16 }
      local id = "v" .. i
      local function fresh_v() local n = s.values_[p.id]
        if p.role_ == "number" then w:set(id, { value = (n - p.min) / (p.max - p.min), text = value_of(p, n) }) else w:set(id, { text = value_of(p, n) }) end end
      local function step_by(r)
        if p.role_ == "number" then set_value(s, p, s.values_[p.id] + r * p.step)
        else for k, c in ipairs(p.choices) do if c == s.values_[p.id] then set_value(s, p, p.choices[(k - 1 + r) % #p.choices + 1]); break end end end
        fresh_v()
      end
      w:button{ text = p.role_ == "number" and "-" or "<", x = 330, y = yy, w = 34, h = 28, on_click = function() step_by(-1) end }
      if p.role_ == "number" then w:bar{ id = id, x = 372, y = yy + 2, w = 168, h = 24, value = (v - p.min) / (p.max - p.min), text = value_of(p, v) }
      else w:text{ id = id, x = 376, y = yy + 4, text = value_of(p, v), size = 16 } end
      w:button{ text = p.role_ == "number" and "+" or ">", x = 548, y = yy, w = 34, h = 28, on_click = function() step_by(1) end }
    end
    yy = yy + 34
    if p.help then w:text{ text = tostring(T(p.help)), x = 12, y = yy - 6, size = 13, color = "#7A7A7A" }; yy = yy + 14 end
  end
  yy = yy + 12
  if sheets > 1 then
    w:button{ text = string.format(T{ de = "Weiter (%d/%d)", en = "Next (%d/%d)" }, SHEET, sheets), x = 0, y = yy, w = 150, h = 32, on_click = function() SHEET = SHEET % sheets + 1; draw_page() end }
  end
  w:button{ text = T{ de = "Zurücksetzen", en = "Reset" }, x = 432, y = yy, w = 150, h = 32, on_click = function() for _, p in ipairs(s.rowlist) do set_value(s, p, p.default) end; draw_page() end }
  w:text{ text = T{ de = "Gilt für diesen Spielstand. Öffnen und schließen: Taste ", en = "Applies to this save. Open and close: key " } .. SETTINGS_KEY, x = 0, y = yy + 40, size = 13, color = "#7A7A7A" }
  w:move(x, y, 620, 36 + 10 + yy + 70)
end
local function toggle_window()
  if #MODPAGES == 0 or not (ui and ui.window) then return end
  if SETWIN then local ok, da = pcall(function() return SETWIN:visible() end); if ok and da then pcall(function() SETWIN:close() end); SETWIN = nil; return end end
  draw_page()
end
if ui then ui.open_settings = toggle_window end
on_key(SETTINGS_KEY, toggle_window)
on_load(function()
  local t = part_of("__settings")
  if #MODPAGES > 0 and not t.__told and ui and ui.window then t.__told = true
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
