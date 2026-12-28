-- tests/settings_test.lua : the settings window and the weather wrapper of src/mods.lua with a window that only takes notes. lua5.4 tests/settings_test.lua
local dir = arg[0]:match("^(.*)/") or "."
data, SETTINGS_KEY, WRSR_LUA_VERSION = {}, "F8", "0.13.0"
local logs, days, loads, keys, W = {}, {}, {}, {}, nil
function log(t) logs[#logs + 1] = tostring(t) end
function game_text() return "Research tree" end
function on_day(f) days[#days + 1] = f end
function on_load(f) loads[#loads + 1] = f end
function notify() end
function rule(r) return r end
function __key_watch(k) keys[#keys + 1] = k end
function __mod_load() end
ui = { window = function(d) W = { d = d, el = {}, open = true }
  local function add(role) return function(w, e) e.role = role; assert(e.x + (e.w or 0) <= d.w - 32, "too wide: " .. tostring(e.text)); assert(e.y + (e.h or 20) <= d.h - 46, "too low: " .. tostring(e.text)); w.el[#w.el + 1] = e; assert(#w.el <= 96, "too many elements"); return e.id or #w.el end end
  W.text, W.button, W.check, W.bar = add("text"), add("button"), add("check"), add("bar")
  function W:set(id, t) for _, e in ipairs(self.el) do if e.id == id then for k, v in pairs(t) do e[k] = v end return end end error("no element " .. id) end
  function W:rect() return 10, 20 end function W:visible() return self.open end function W:close() self.open = false end
  return W end }
local wx, now = {}, 100
function __weather_start(k, d) if k == "snow" then return nil, "snow only in winter" end wx[k] = now + (d or 1); return wx[k] end
function __weather_until(k, t) if t > now then wx[k] = t; return true end return false end
function weather_stop(k) if k then wx[k] = nil else wx = {} end return true end
data.__weather = { rain = 103.5, snow = 99 }; data.__settings = { a = { n = 7, gone = 1 }, c = { on = false } }
assert(loadfile(dir .. "/../src/mods.lua"))()
local n = 0; local function ok(c, t) n = n + 1; if not c then error("FAILED: " .. t, 2) end end
local function find(text, role) for _, e in ipairs(W.el) do if e.text and e.text:find(text, 1, true) and (not role or e.role == role) then return e end end end
local function click(text) local e = assert(find(text, "button"), "no button " .. text); e.on_click() end
-- weather
ok(wx.rain == 103.5 and data.__weather.snow == nil, "weather goes on after loading, what is over is dropped")
ok(weather_start("rain", 2) == true and data.__weather.rain == 102, "end of the rain is kept")
local r, why = weather_start("snow"); ok(r == nil and why == "snow only in winter" and data.__weather.snow == nil, "reason")
weather_stop(); ok(next(data.__weather) == nil and not wx.rain, "stop")
-- settings
__key_pressed(119); ok(W == nil, "no window without mods")
local A, B, C = __mod_env("a"), __mod_env("b"), __mod_env("c"); local clicked, status, changed = 0, "one", nil
local SA = A.settings{ title = "Mod A", { heading = "Part" }, { id = "n", title = "Number", default = 5, min = 0, max = 10, on_change = function(v) changed = v end }, { id = "pick", title = "Pick", choices = { "x", "y" } } }
local SB = B.settings{ title = "Mod B with a very long name that does not fit", { text = function() return "Status " .. status end }, { button = "Do it", on_click = function() clicked = clicked + 1; status = "two" end } }
local SC = C.settings{ title = "Mod C", tab = "a", { id = "on", title = "Switch", default = true } }
ok(SA.n == 7 and SA.pick == "x" and SC.on == false, "saved values")
ok(not pcall(A.settings, { title = "again", { id = "z", title = "z", default = true } }), "only once per mod")
ok(not pcall(__mod_env("d").settings, { { id = "z", title = "z", default = 1 } }), "number without limits")
__key_pressed(119)
ok(W.d.title == "Mod settings" and find("Mod A", "button") and find("Mod B", "button") and not find("Mod C", "button"), "one tab per mod, C is part of A")
ok(find("Part", "text") and find("Mod C", "text") and find("Switch", "check"), "sections of tab A")
click("+"); ok(SA.n == 8 and changed == 8 and data.__settings.a.n == 8, "number")
click("Reset"); ok(SA.n == 5 and SC.on == true and data.__settings.a.n == nil, "reset with the section")
click("Mod B"); ok(find("Status one") and not find("Number") and not find("Reset"), "tab B only has its own entries")
click("Do it"); ok(clicked == 1 and find("Status two"), "button, text is new after it")
status = "three"; for _, f in ipairs(days) do f() end; ok(find("Status three"), "text follows once a day")
__key_pressed(119); ok(not W.open, "closed"); __key_pressed(119); ok(W.open and find("Status three"), "opens with the last tab")
ui.open_settings("c"); ok(find("Number") and data.__settings.__tab == "a", "tab by name, section -> its tab")
-- a section whose host is missing gets its own tab; empty settings give none
local E = __mod_env("e"); E.settings{ title = "Mod E", tab = "nobody", { id = "v", title = "V", default = false } }; __mod_env("f").settings{ title = "Mod F" }
ui.open_settings("e"); ok(find("Mod E", "button") and find("V", "check") and not find("Mod F"), "own tab without the host")
-- many entries and many mods
local big = { title = "Big" }; for i = 1, 40 do big[#big + 1] = i % 7 == 1 and { heading = "H" .. i } or { id = "e" .. i, title = "E" .. i, default = 1, min = 0, max = 3, help = "help" } end
__mod_env("big").settings(big); ui.open_settings("big"); local seen, sheets = {}, 0
repeat sheets = sheets + 1; for _, e in ipairs(W.el) do if e.role == "text" and e.text:match("^[EH]%d+$") then seen[e.text] = true end end; click("Next") until W.el and find("Next").text:find("(1/", 1, true)
local c = 0; for _ in pairs(seen) do c = c + 1 end; ok(c == 40 and sheets > 2, "all entries are on some sheet: " .. c)
for i = 1, 30 do __mod_env("m" .. i).settings{ title = "Mod no " .. i, { id = "x", title = "X", default = true } } end
ui.open_settings("a"); ok(find("More mods (1/3)"), "many mods"); click("More mods"); click("Mod no 12"); ok(find("X", "check"), "tab of the second list")
ok(#logs == 0, "nothing logged: " .. table.concat(logs, "; "))
print(n .. " checks passed")
