-- resource_add.lua - built into LuaApiWaR.dll (0.7.1). A new good with one command:
--   resource_add{ name, title, like | transport, kind, icon, price, customs, cargo, fields }
-- Files: plugins/lua/resources/*.lua and plugins/lua/mods/<mod>/resources/*.lua. They run twice: when the game starts (the entries
-- go into the version of resources.ini that resources.dll reads) and after loading (name in the game's language, customs, price). WR_LIVE tells which.
local GOODKIND = { raw = 0, goods = 1, consumer = 2, parts = 3, electronics = 4 }
local TCLASS = { covered = 1, open = 1, gravel = 1, oil = 1, cement = 1, cooler = 1, livestock = 1, concrete = 1, general = 1, nuclear1 = 1, nuclear2 = 1 }
local KNOWN_FIELD = { name = 1, title = 1, like = 1, transport = 1, kind = 1, icon = 1, price = 1, customs = 1, cargo = 1, fields = 1 }
local GAME_GOODS = {}
for w in ([[workers eletric vehicles trains heat gravel rawgravel plants steel aluminium prefabpanels bricks wood oil chemicals coal rawcoal iron rawiron bauxite rawbauxite bitumen boards uranium yellowcake uf6 nuclearfuel nuclearfuelburned fuel kerosene udmh n2o4 lox fabric alcohol cement alumina food clothes meat livestock asphalt concrete ecomponents mcomponents plastics eletronics explosives water usagewater fertiliser_liquid waste_gravel waste_steel waste_aluminium waste_plastic waste_bio fertiliser waste_burnable waste_toxic waste_other waste_ash]]):gmatch("%S+") do GAME_GOODS[w] = true end
local FORM = {}                                          -- goods of the game with their own 3D model of the load; copies of the others get cargo = none
for w in ("aluminium asphalt bauxite boards bricks coal gravel iron livestock prefabpanels rawbauxite rawcoal rawgravel rawiron steel uranium wood yellowcake"):gmatch("%S+") do FORM[w] = true end
local ROWLIST, BY_NAME = {}, {}

local function textnr(name)                               -- 930000-989999: neither the game nor researches (720000-919999) nor resources.dll (from 1000000)
  local h = 2166136261
  for i = 1, #name do h = ((h ~ name:byte(i)) * 16777619) & 0xffffffff end
  return 930000 + h % 60000
end
local function validate(d)
  local function f(ok, t) if not ok then error("resource_add" .. (type(d) == "table" and type(d.name) == "string" and " '" .. d.name .. "'" or "") .. ": " .. t, 4) end end
  f(type(d) == "table", "expects a table { name = ..., title = ..., like = ... }")
  f(type(d.name) == "string" and d.name:find("^[a-z_][a-z0-9_]*$") and #d.name <= 31, "name must be 1-31 small letters, digits or _")
  f(not BY_NAME[d.name], "this name is already used")
  f(not GAME_GOODS[d.name], "the game has a resource with this name")
  for k in pairs(d) do f(KNOWN_FIELD[k], "unknown field '" .. tostring(k) .. "'") end
  local t = type(d.title) == "table" and (d.title.en or d.title.de) or d.title
  f(type(t) == "string" and t ~= "", "title is missing")
  for _, x in pairs(type(d.title) == "table" and d.title or { t }) do f(type(x) == "string" and #x <= 60 and not x:find("[%c;=]"), "title: up to 60 characters, no ; or =") end
  f((d.like == nil) ~= (d.transport == nil), "give either like = \"resource of the game\" or transport = \"covered\"")
  f(d.like == nil or GAME_GOODS[d.like], "like: the game has no resource '" .. tostring(d.like) .. "'")
  f(d.transport == nil or TCLASS[d.transport], "transport must be covered, open, gravel, oil, cement, cooler, livestock, concrete, general, nuclear1 or nuclear2")
  if GOODKIND[d.kind] then d.kind = GOODKIND[d.kind] end
  f(d.kind == nil or (math.type(d.kind) == "integer" and d.kind >= 0 and d.kind <= 4), "kind must be raw, goods, consumer, parts or electronics")
  f(d.icon == nil or GAME_GOODS[d.icon], "icon: name of a resource of the game whose picture is used")
  f(d.cargo == nil or d.cargo == "none" or d.cargo == "auto" or d.cargo == "open" or d.cargo == "bulk", "cargo must be none, auto, open or bulk")
  f(d.customs == nil or d.customs == false or d.customs == "both" or d.customs == "west" or d.customs == "east", "customs must be both, west, east or false")
  if type(d.price) == "number" then d.price = { rub = d.price, usd = d.price } end
  f(d.price == nil or (type(d.price) == "table" and type(d.price.rub or 0) == "number" and type(d.price.usd or 0) == "number" and (d.price.rub or d.price.usd)), "price must be a number or { rub = 100, usd = 30 }")
  f(d.fields == nil or type(d.fields) == "table", "fields must be a table, for example { family = \"none\" }")
  for k, v in pairs(d.fields or {}) do f(type(k) == "string" and k:find("^[%a_]+$") and (type(v) == "number" or (type(v) == "string" and not v:find("[%c%[]"))), "fields: name = number or text") end
end

-- ---------------------------------------------------------------- 1. start: extend the text of resources.ini -> new text (nil = unchanged), messages, pictures
function __resource_merge(text)
  text = "\n" .. text:gsub("\r\n?", "\n") .. "\n"
  local messages_v, pictures_, da, numbers, rowlist, fieldlist, n = {}, {}, {}, {}, {}, {}, 0
  local section_
  for z in text:gmatch("([^\n]*)\n") do
    local s = z:match("^%s*%[([^%]]*)%]")
    if s then section_ = s:lower() elseif section_ == "list" then local k = z:match("^%s*([^;#=%s][^=]-)%s*="); if k then da[k:lower()] = true end end
  end
  for _, d in ipairs(ROWLIST) do
    pictures_[d.name] = d.icon or d.like or "eletronics"
    if da[d.name] then messages_v[#messages_v + 1] = "'" .. d.name .. "' is already in resources.ini - the entry there is used"
    elseif numbers[textnr(d.name)] then messages_v[#messages_v + 1] = "'" .. d.name .. "' has the same text number as '" .. numbers[textnr(d.name)] .. "' - please rename it"
    else
      n = n + 1; numbers[textnr(d.name)] = d.name
      rowlist[#rowlist + 1] = d.name .. " = " .. (d.like or "custom") .. ", " .. (type(d.title) == "table" and (d.title.en or d.title.de) or d.title)
      local f = {}
      if d.transport then f[#f + 1] = "transport = " .. d.transport end
      if d.kind then f[#f + 1] = "kind = " .. d.kind end
      if d.cargo or not FORM[d.like] then f[#f + 1] = "cargo = " .. (d.cargo or "none") end
      local x = {}; for k in pairs(d.fields or {}) do x[#x + 1] = k end; table.sort(x)
      for _, k in ipairs(x) do f[#f + 1] = k .. " = " .. tostring(d.fields[k]) end
      if #f > 0 then fieldlist[#fieldlist + 1] = "[custom:" .. d.name .. "]\n" .. table.concat(f, "\n") .. "\n" end
    end
  end
  if n == 0 then return nil, messages_v, pictures_ end
  local fresh_v = table.concat(rowlist, "\n") .. "\n"
  local a = text:lower():find("\n[ \t]*%[list%]")
  if a then
    local tail = text:find("\n[ \t]*%[", (text:find("]", a, true))) or #text       -- end of the section [list]
    text = text:sub(1, tail) .. fresh_v .. text:sub(tail + 1)
  else text = text .. "\n[list]\n" .. fresh_v end
  messages_v[#messages_v + 1] = n .. " resource(s) added by Lua"
  return text:sub(2) .. "\n" .. table.concat(fieldlist, "\n"), messages_v, pictures_
end

-- ---------------------------------------------------------------- 2. game: name, customs, price
local function T(v)
  if type(v) ~= "table" then return v end
  local de = (game_text(19047) or ""):find("Forschungsbaum", 1, true)
  return (de and v.de) or v.en or v.de or ""
end
if WR_LIVE then
  local set_caption = __resource_caption; __resource_caption = nil
  on_load(function()
    for _, d in ipairs(ROWLIST) do
      if not set_caption(d.name, textnr(d.name), d.price and d.price.rub, d.price and d.price.usd) then log("resource_add '" .. d.name .. "': not in the game - see the lines 'resources:' and 'resource' at the start of the log")
      else ui.replace_text(textnr(d.name), T(d.title)) end
    end
  end)
end
-- 0.13.1: resource_added() -> { { name=, kind=, title= }, ... } all goods made with resource_add, so that other mods can treat them like those of the game
function resource_added()
  local o = {}
  for i, d in ipairs(ROWLIST) do
    local kind = d.kind; for k, v in pairs(GOODKIND) do if v == d.kind then kind = k end end
    local t = {}; if type(d.title) == "table" then for k, v in pairs(d.title) do t[k] = v end else t.en = d.title end
    o[i] = { name = d.name, kind = kind, title = t }
  end
  return o
end
function resource_add(d)
  validate(d)
  ROWLIST[#ROWLIST + 1] = d; BY_NAME[d.name] = d
  if WR_LIVE then
    if d.customs ~= false then customs_only(d.name, d.customs or "both") end
    for _, w in ipairs{ "rub", "usd" } do if d.price and d.price[w] then rule{ target = "price", resource = d.name, currency = w, set = d.price[w], source = "resource_add" } end end
  end
  return d.name
end
