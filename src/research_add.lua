-- research_add.lua - built into LuaApiWaR.dll (0.5.13). One command for a whole research:
--   research_add{ name, title, description, category, cost, year, after, material, place, unlocks, icon, rules, active, done }
-- Files in plugins/lua/research/*.lua run twice: once while the tree is built (only the entry, before the save) and once
-- after loading (texts, material, place, effect). WR_LIVE tells which; functions in active/done only run in the game.
local CATEGORY = { technical = "$TYPE_TECHNICAL", medical = "$TYPE_MEDICAL", soviet = "$TYPE_SOVIET", space = "$TYPE_SPACE" }
local DEFAULT_PIC = { technical = "engineering_1", medical = "preventive_medicine", soviet = "broadcasting_intro", space = "space_sputnik" }
local PLACE_OF = { academy = "/akademie|/labor_unitest|/labor_unimedizin|/labor_unisozial|/labor_ingenieur|/labor_sozial|/labor_medizin" }
local KNOWN_FIELD = { name = 1, title = 1, description = 1, category = 1, cost = 1, year = 1, after = 1, material = 1, place = 1, unlocks = 1, icon = 1,
  rules = 1, active = 1, done = 1 }
local ROWLIST, BY_NAME, FREE = {}, {}, {}

local function rowlist(x) if x == nil then return {} end if type(x) == "table" then return x end return { x } end
local function textnr(name)
  local h = 2166136261
  for i = 1, #name do h = ((h ~ name:byte(i)) * 16777619) & 0xffffffff end
  return 720000 + (h % 100000) * 2
end

local function validate(d)
  local function f(ok, t) if not ok then error("research_add" .. (type(d) == "table" and type(d.name) == "string" and " '" .. d.name .. "'" or "") .. ": " .. t, 4) end end
  f(type(d) == "table", "expects a table { name = ..., title = ..., ... }")
  f(type(d.name) == "string" and d.name:find("^[%a_][%w_]*$") and #d.name <= 40, "name must be 1-40 letters, digits or _ (no spaces, no umlauts)")
  f(not BY_NAME[d.name], "this name is already used")
  for k in pairs(d) do f(KNOWN_FIELD[k], "unknown field '" .. tostring(k) .. "'") end
  f(type(d.title) == "string" or type(d.title) == "table", "title is missing")
  d.category = d.category or "technical"
  f(CATEGORY[d.category], "category must be technical, medical, soviet or space")
  f(math.type(d.cost) == "integer" and d.cost >= 1 and d.cost <= 1000000, "cost (workdays) must be a whole number from 1 to 1000000")
  f(d.year == nil or math.type(d.year) == "integer", "year must be a whole number")
  d.after, d.unlocks, d.rules = rowlist(d.after), rowlist(d.unlocks), d.rules or {}
  if d.rules.target then d.rules = { d.rules } end
  for _, p in ipairs(d.after) do f(type(p) == "string" and p ~= d.name, "after: names of other researches") end
  f(#d.after <= 6, "after: at most 6 researches")
  for _, u in ipairs(d.unlocks) do f(type(u) == "string" and #u >= 3 and #u < 120 and not u:find("%s"), "unlocks: \"workshop number/folder\" of a building") end
  f(d.material == nil or type(d.material) == "table", "material must be a table { steel = 20 }")
  local n = 0
  for w, t in pairs(d.material or {}) do n = n + 1; f(type(w) == "string" and type(t) == "number" and t > 0, "material: { resource = tonnes }") end
  f(n <= 6, "material: at most 6 resources")
  f(d.icon == nil or (type(d.icon) == "string" and d.icon:find("^[%w_]+$")), "icon: name of another research whose picture is used")
  if n > 0 and not d.place then d.place = "academy" end                       -- universities have no storage
end

-- ---------------------------------------------------------------- 1. tree: insert entries into the text of research.ini
-- returns: new text, messages, pictures { name = name of the picture }
function __research_merge(text)
  text = text:gsub("\r\n", "\n")
  local da, messages_v, pictures_, numbers = {}, {}, {}, {}
  local cur
  for z in (text .. "\n"):gmatch("([^\n]*)\n") do
    local n = z:match("^%s*%$RESEARCH%s+(%S+)")
    if n then cur = n elseif cur and z:match("^%s*%$RESEARCH_ADD") then da[cur] = true end
  end
  local fresh_v, pending, go_on = {}, {}, true
  for _, d in ipairs(ROWLIST) do
    if da[d.name] then messages_v[#messages_v + 1] = "'" .. d.name .. "' exists already in the research tree - skipped"
    elseif numbers[textnr(d.name)] then messages_v[#messages_v + 1] = "'" .. d.name .. "' has the same text number as '" .. numbers[textnr(d.name)] .. "' - please rename it"
    else numbers[textnr(d.name)] = d.name; pending[#pending + 1] = d end
  end
  while go_on do                                                              -- predecessors may be new as well, the order does not matter
    go_on = false
    for i = #pending, 1, -1 do
      local ok = true
      for _, p in ipairs(pending[i].after) do ok = ok and da[p] end
      if ok then fresh_v[#fresh_v + 1] = table.remove(pending, i); da[fresh_v[#fresh_v].name] = true; go_on = true end
    end
  end
  for _, d in ipairs(pending) do
    local f = {}; for _, p in ipairs(d.after) do if not da[p] then f[#f + 1] = p end end
    messages_v[#messages_v + 1] = "'" .. d.name .. "' skipped: unknown research in 'after': " .. table.concat(f, ", ")
  end
  local arrows, o = {}, {}
  for _, d in ipairs(fresh_v) do local p = d.after[1]; if p then arrows[p] = (arrows[p] or "") .. "$UNLOCK_RESEARCH " .. d.name .. "\n" end end
  for _, d in ipairs(fresh_v) do
    o[#o + 1] = "\n\n$RESEARCH " .. d.name .. "\n" .. CATEGORY[d.category] .. "\n$COST " .. d.cost .. "\n"
    if not d.after[1] then o[#o + 1] = "$AVAILABLE\n" end
    if d.year then o[#o + 1] = "$YEAR " .. d.year .. "\n" end
    for _, u in ipairs(d.unlocks) do o[#o + 1] = "$WR_UNLOCK_BUILDING " .. u .. "\n" end
    o[#o + 1] = "$NAME " .. textnr(d.name) .. "\n$DESC " .. textnr(d.name) + 1 .. "\n$RESEARCH_ADD\n"
    pictures_[d.name] = d.icon or DEFAULT_PIC[d.category]
  end
  if #fresh_v == 0 and #FREE == 0 then return nil, messages_v, pictures_ end
  for _, f in ipairs(FREE) do o[#o + 1] = "\n$WR_FREE_BUILDING " .. f .. "\n" end
  local whole_v = text .. table.concat(o)
  whole_v = ("\n" .. whole_v):gsub("(\n[ \t]*%$RESEARCH[ \t]+(%S+)[^\n]*\n)", function(z, n) return arrows[n] and z .. arrows[n] or nil end):sub(2)
  if #fresh_v > 0 then messages_v[#messages_v + 1] = #fresh_v .. " research(es) added to the tree" end
  return whole_v, messages_v, pictures_
end

-- ---------------------------------------------------------------- 2. game: texts, place, material, requirements, effect
local function T(v)
  if type(v) ~= "table" then return v end
  local de = (game_text(19047) or ""):find("Forschungsbaum", 1, true)
  return (de and v.de) or v.en or v.de or ""
end
local function apply_effects(d)
  if d.__applied then return end
  d.__applied = true
  for _, r in ipairs(d.rules) do
    local k = {}; for a, b in pairs(r) do k[a] = b end
    k.source = k.source or T(d.title)
    rule(k)
  end
  if d.active then d.active() end
end
local function in_game(d)
  local r = research(d.name)
  if not r then log("research_add '" .. d.name .. "': not in the tree yet - load the save once more"); return end
  if ui and ui.replace_text then
    local t = T(d.description) or ""
    if d.material and next(d.material) then
      local m = {}
      for w, x in pairs(d.material) do local n = WR_FB and WR_FB.waren and WR_FB.waren[w]; m[#m + 1] = string.format("%s %.1f t", n and T{ de = n[1], en = n[2] } or w, x) end
      table.sort(m); t = t .. (t == "" and "" or " ") .. T{ de = "Material: ", en = "Material: " } .. table.concat(m, ", ") .. "."
    end
    if d.place == "academy" then t = t .. T{ de = " Nur in der Akademie.", en = " Academy only." } end
    ui.replace_text(textnr(d.name), T(d.title)); ui.replace_text(textnr(d.name) + 1, t)
  end
  local where = d.place and (PLACE_OF[d.place] or d.place)
  if where and #building_types(where) == 0 then
    log("research_add '" .. d.name .. "': " .. (d.place == "academy" and "it needs the academy of W&R++ Five-Year Plan, which is not installed"
      or "there is no building type '" .. where .. "'") .. " - no building offers this research. Set place = \"/<folder of a building with storage>\"")
  end
  if d.place and not research_only(d.name .. "!", PLACE_OF[d.place] or d.place) then log("research_add '" .. d.name .. "': place not set") end
  if d.material and next(d.material) and not research_material(d.name, d.material) then log("research_add '" .. d.name .. "': unknown resource in material") end
  if #d.after > 1 then research_requires(d.name, d.after) end
  if r.progress >= 1 then apply_effects(d) end
end
if WR_LIVE then
  on_load(function() for _, d in ipairs(ROWLIST) do in_game(d) end end)
  on_research_done(function(r)
    local d = r and BY_NAME[r.name]
    if d then apply_effects(d); if d.done then d.done() end end
  end)
end

function research_add(d)
  validate(d)
  ROWLIST[#ROWLIST + 1] = d; BY_NAME[d.name] = d
  return d.name
end
-- research_free("/my_factory" [, "engineering_init"]) (0.19.2): this building type does not wait for a research, or not for this one.
-- The game ties every building that makes a certain good to a research, for example mechanical components. Goes into the same files as research_add.
function research_free(suffix, name)
  if type(suffix) ~= "string" or #suffix < 3 or #suffix >= 120 or suffix:find("%s") then error("research_free: the end of a building type expected, for example \"/my_factory\"", 2) end
  if name ~= nil and (type(name) ~= "string" or not name:find("^[%w_]+$") or #name > 60) then error("research_free: the second value is the name of a research", 2) end
  FREE[#FREE + 1] = suffix .. " " .. (name or "*")
end
