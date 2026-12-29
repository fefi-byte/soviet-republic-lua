-- layout.lua - built into LuaApiWaR.dll (0.8.0): read and rearrange windows of the game. Drawing is done by window.dll 1.4 (layout.c).
--   on_window("population", function(win) ... end)      window of the game by name; on_building_window(function(b, win) ... end) as before
--   win:rows{ from=, to=, from_icon=, to_icon= }        read rows -> list { y, x, icon, text, texts, width }, .height
--   row:place{ x=, y=, width= }                         move a row to another place (y from the first row of the list)
--   win:bar{ icon=, title=, value= }                    own bar, positioned with place (named windows only)
--   win:insert{ after=, height=, text=, icon=, value= } own row in between, everything below moves down
--   win:remove{ from=, to= }                            remove rows, everything below moves up
-- Lua runs once when the window opens; window.dll applies the rules on every frame.
local M, need_list_ = ui.__methods, need_list
ui.__methods = nil
local function is_german() local t = game_text and game_text(19047); return t and t:find("Forschungsbaum", 1, true) ~= nil end
local function T(v)
  if type(v) == "number" then return game_text(v) or "" end
  if type(v) ~= "table" then return v end
  return is_german() and v.de or v.en or v.de or ""
end
local S, FN, OPENWIN = {}, {}, {}             -- rules per window, functions per name, last opened named windows
local PLACE, INSERT, REMOVE, OWN = 1, 2, 3, 4
local function fail_(t) error(t, 3) end
local function win_state(ud)
  local k = ud:__key()
  if not k then error("window was removed", 3) end
  if not S[k] then S[k] = { ud = ud, lay_rules = {} } end
  return S[k]
end

-- ---------------------------------------------------------------- anchors
local function plain_text(t) return (t:gsub("^[%s%-]+", ""):lower()) end
local function starts_with(row_, a) for _, t in ipairs(row_.texts) do if plain_text(t):sub(1, #a) == a then return true end end return false end
local function anchor_v(t, fieldname)               -- t[field] = text, text number, {de=,en=} or row; t[field.."_icon"] = icon
  local v, i = t[fieldname], t[fieldname .. "_icon"]
  if i then return { icon = tostring(i), text = "", nth = t.nth or 1 } end
  if type(v) == "table" and v.__isrow then
    if not v.id then error("this row has neither a picture nor a text to hold on to", 4) end
    return v.id
  end
  v = T(v); if v == nil then return nil end
  if type(v) ~= "string" or plain_text(v) == "" then error(fieldname .. ": text, text number or row expected", 4) end
  return { icon = "", text = v, nth = t.nth or 1 }
end
local function find_row(all_rows, a)
  local n = a.nth
  for i, z in ipairs(all_rows) do
    if (a.icon ~= "" and (z.icon or ""):lower() == a.icon:lower()) or (a.icon == "" and starts_with(z, plain_text(a.text))) then n = n - 1; if n == 0 then return i end end
  end
end

-- ---------------------------------------------------------------- rows
local ROWCLASS = {}; ROWCLASS.__index = ROWCLASS
local ROWLIST = { __newindex = function(l, k, v) rawset(l, k, v); if type(v) == "table" and v.__isrow and not v.rowlist then v.rowlist = l end end }
local function read_rows(ud)
  local all_rows = ud:__rows()
  for i, z in ipairs(all_rows) do
    z.__isrow, z.ud = true, ud
    if z.icon == "" then z.icon = nil end
    z.text = table.concat(z.texts, " ")
    if z.icon then z.id = { icon = z.icon, text = "", nth = 0 }
    else for _, t in ipairs(z.texts) do if t:find("[%a\128-\255][%a\128-\255]") then z.id = { icon = "", text = t, nth = 0 }; break end end end
    if z.id then
      for k = 1, i do
        local q = all_rows[k]
        if (z.icon and q.icon == z.icon) or (not z.icon and starts_with(q, plain_text(z.id.text))) then z.id.nth = z.id.nth + 1 end
      end
    end
    setmetatable(z, ROWCLASS)
  end
  return all_rows
end
local function rows(ud, f)
  f = f or {}
  local all_rows = read_rows(ud); if #all_rows == 0 then return setmetatable({ height = 0 }, ROWLIST) end
  local a, b = 1, #all_rows
  if f.from or f.from_icon then a = find_row(all_rows, anchor_v(f, "from")); if not a then return setmetatable({ height = 0 }, ROWLIST) end end
  if f.to or f.to_icon then b = find_row(all_rows, anchor_v(f, "to")); if not b then return setmetatable({ height = 0 }, ROWLIST) end end
  local l, y0 = {}, all_rows[a].y
  for i = a, b do local z = all_rows[i]; if z.icon or #z.texts > 0 then z.rowlist = l; z.y = z.y - y0; l[#l + 1] = z end end
  local last_y = l[#l].y
  l.height = last_y + (#l > 1 and last_y / (#l - 1) or 24)
  return setmetatable(l, ROWLIST)
end
local function number_of(t, k, before_, a, b)
  local v = t[k]; if v == nil then return before_ end
  if type(v) ~= "number" or v ~= v or v < a or v > b then fail_(k .. " must be a number from " .. a .. " to " .. b) end
  return v
end
local function lay_rule(ud, r)
  local s = win_state(ud); if #s.lay_rules >= 64 then fail_("at most 64 changes per window") end
  s.lay_rules[#s.lay_rules + 1] = r; s.fresh_v = true; __layout_dirty(); return r
end
function ROWCLASS:place(t)
  t = t or {}
  local l = self.rowlist; if not l then fail_("place: put your own bar into a list from win:rows() first (list[#list + 1] = bar)") end
  local ref; for _, z in ipairs(l) do if z.id then ref = z.id; break end end
  if not ref then fail_("place: the list has no row with a picture or text") end
  if not self.is_own and not self.id then fail_("place: this row has neither a picture nor a text to hold on to") end
  local x, y, w = number_of(t, "x", 0, -2000, 2000), number_of(t, "y", self.y or 0, -2000, 4000), number_of(t, "width", 0, 0, 2000)
  local r = self.lay_rule
  if r and r.enabled_ then r.x, r.y, r.w = x, y, w; win_state(self.ud).fresh_v = true; __layout_dirty(); return self end
  r = { role_ = self.is_own and OWN or PLACE, enabled_ = true, a = self.id or ref, b = ref, x = x, y = y, w = w }
  if self.is_own then r.icon, r.title, r.value = self.is_own.icon, T(self.is_own.title), self.is_own.value end
  self.lay_rule = lay_rule(self.ud, r); return self
end
function ROWCLASS:remove() if self.is_own then if self.lay_rule then self.lay_rule.role_ = 0; win_state(self.ud).fresh_v = true; __layout_dirty() end else lay_rule(self.ud, { role_ = REMOVE, a = anchor_v({ from = self }, "from") }) end end

-- ---------------------------------------------------------------- windows
local function value_of(v, was) if v ~= nil and type(v) ~= "number" and type(v) ~= "function" then fail_(was .. " must be a number from 0 to 1 or a function") end return v end
local HANDLE_ = {}; HANDLE_.__index = HANDLE_
function HANDLE_:set(t)
  local r = self.lay_rule
  for k, v in pairs(t) do if k == "text" or k == "title" then r[k] = T(v) elseif k == "value" or k == "icon" or k == "color" or k == "size" then r[k] = v else fail_("set: text, title, value, icon, color, size") end end
  win_state(self.ud).fresh_v = true; __layout_dirty()
end
function HANDLE_:remove() self.lay_rule.role_ = 0; win_state(self.ud).fresh_v = true; __layout_dirty() end
local function insert(ud, t)
  if type(t) ~= "table" then fail_("insert: table expected") end
  local a, nach = anchor_v(t, "after"), true
  if not a then a, nach = anchor_v(t, "before"), false end
  if not a then fail_("insert: after, after_icon, before or before_icon is missing") end
  if t.text == nil and t.icon == nil and t.value == nil then fail_("insert: text, icon or value is missing") end
  local r = { role_ = INSERT, a = a, after = nach, h = number_of(t, "height", 24, 4, 1000), x = number_of(t, "x", 0, -2000, 2000), w = number_of(t, "width", 0, 0, 2000), icon = t.icon, title = T(t.title), color = t.color, size = number_of(t, "size", 22, 8, 60),
    value = value_of(t.value, "value") }
  if t.on_click ~= nil then if type(t.on_click) ~= "function" or t.text == nil or t.value ~= nil then fail_("insert: on_click needs a function and a text, no value") end r.on_click = t.on_click end
  if type(t.text) == "function" then r.textfn = t.text else r.text = T(t.text) end
  return setmetatable({ ud = ud, lay_rule = lay_rule(ud, r) }, HANDLE_)
end
local function remove(ud, t)
  if type(t) ~= "table" or t.__isrow then t = { from = t } end
  local a = anchor_v(t, "from"); if not a then fail_("remove: from or from_icon is missing") end
  lay_rule(ud, { role_ = REMOVE, a = a, b = anchor_v(t, "to") })
end
local function own_bar(ud, t)
  if type(t) ~= "table" or t.value == nil then fail_("bar: value is missing") end
  return setmetatable({ __isrow = true, ud = ud, texts = {}, is_own = { icon = t.icon, title = t.title, value = value_of(t.value, "value") } }, ROWCLASS)
end
M.rows, M.insert, M.remove = rows, insert, remove          -- also in on_building_window; there win:bar is already the bar in the appendix
local NAMEDWIN = {}; NAMEDWIN.__index = NAMEDWIN
function NAMEDWIN:rows(f) return rows(self.ud, f) end
function NAMEDWIN:insert(t) return insert(self.ud, t) end
function NAMEDWIN:remove(t) return remove(self.ud, t) end
function NAMEDWIN:bar(t) return own_bar(self.ud, t) end

function on_window(name, fn)
  if type(name) ~= "string" or type(fn) ~= "function" then error("on_window: name and function expected", 2) end
  local ok; for _, n in ipairs(__window_names()) do ok = ok or n == name end
  if not ok then
    local l, da = {}, {}; for _, n in ipairs(__window_names()) do if not da[n] then da[n] = true; l[#l + 1] = n end end
    error("on_window: unknown window '" .. name .. "' (" .. table.concat(l, ", ") .. ")", 2)
  end
  FN[name] = FN[name] or {}; table.insert(FN[name], fn)
end
local function run_handlers(name, ud)
  local k = ud:__key(); if not k then return end
  S[k] = { ud = ud, lay_rules = {}, fresh_v = true }
  for _, f in ipairs(FN[name] or {}) do
    local ok, e = pcall(f, setmetatable({ ud = ud, name = name }, NAMEDWIN)); if not ok then log("on_window " .. name .. ": " .. tostring(e)) end
  end
  __layout_dirty()
end
function __window_open(name, ud) OPENWIN[name] = ud; run_handlers(name, ud) end                      -- called by LuaApiWaR.dll
function window_refresh(name) if OPENWIN[name] and OPENWIN[name]:__key() then run_handlers(name, OPENWIN[name]) end end

local function evaluate_v(r)                   -- evaluate functions; true = text changed
  if type(r.value) == "function" then local ok, v = pcall(r.value); r.v = ok and type(v) == "number" and v == v and math.max(0, math.min(1, v)) or 0; if not ok and not r.reported then r.reported = true; log("window value: " .. tostring(v)) end
  elseif r.value then r.v = math.max(0, math.min(1, r.value)) else r.v = r.on_click and -2 or -1 end
  if r.textfn then local ok, v = pcall(r.textfn); v = ok and tostring(T(v)) or "?"; if not ok and not r.reported then r.reported = true; log("window text: " .. tostring(v)) end; if v ~= r.text then r.text = v; return true end end
end
function __layout_click(k, nr) local s = S[k]; local r = s and s.lay_rules[nr]; if r and r.on_click and r.role_ == INSERT then r.on_click() end end      -- called by LuaApiWaR.dll
local last_tick = 0
function __layout_tick(every_second)             -- called by LuaApiWaR.dll: after changes and every second
  for k, s in pairs(S) do
    if s.ud:__key() ~= k then S[k] = nil
    else
      if every_second or s.fresh_v then for _, r in ipairs(s.lay_rules) do local before_ = r.v; if evaluate_v(r) then s.fresh_v = true elseif not s.fresh_v and r.v ~= before_ then s.ud:__value(r.nr, r.v) end end end
      if s.fresh_v then for i, r in ipairs(s.lay_rules) do r.nr = i end; s.ud:__layout(s.lay_rules); s.fresh_v = nil end
    end
  end
end

-- ---------------------------------------------------------------- population overview: add own needs (need_add), two columns
on_window("population", function(win)
  local n = need_list(); if #n == 0 then return end
  local w = win:rows{ from_icon = "editor/status_happiness.png", to_icon = "editor/status_clothes.png" }
  if #w ~= 9 then return end                -- window looks different than expected: leave it
  for _, d in ipairs(n) do
    w[#w + 1] = win:bar{ icon = d.icon, title = d.title, value = function() local i = need_info(d.id); return i and i.level or 0 end }
  end
  local nLines = math.ceil(#w / 2)
  local h = w.height / nLines
  for i, z in ipairs(w) do z:place{ x = (i - 1) // nLines * 300, y = ((i - 1) % nLines + 0.5) * h - 18, width = 205 } end
end)
for _, f in ipairs{ "need_add", "need_set" } do
  local c = _G[f]; if c then _G[f] = function(...) local r = table.pack(c(...)); window_refresh("population"); return table.unpack(r, 1, r.n) end end
end
