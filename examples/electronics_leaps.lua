-- electronics_leaps.lua: technology leaps in electronics.
-- Four eras. Each begins once (by research or year), is saved with the game and then acts:
--   transistor   factories for electronic components: +20 % output
--   tv_wave      everybody wants a TV set: the citizens' electronics level drops once (demand),
--                electronics cost 50 % more for 3 years
--   microchip    electronics factories: 40 % fewer components per device, +30 % output
--   western      random event: western imports of electronics are 40 % cheaper for 1-2 years (in dollars)
-- Console: = electronics_eras()   |   electronics_start("tv_wave")

local ERAS = {
  transistor = {
    title = "Transistor", research = "electronics_1", from_year = 1958,
    text = "The transistor replaces the valve: component factories make 20 % more.",
    effect = function()
      rule{ target = "output", resource = "ecomponents", mul = 1.2, source = "Era: transistor" }
    end,
  },
  tv_wave = {
    title = "TV wave", research = "television_study", from_year = 1965,
    text = "Every family wants a TV set. The citizens are no longer content with their electronics, and electronics get more expensive for 3 years.",
    once = function()
      citizens_status_add(9, -0.7)                                   -- lower level: demand
      rule{ target = "price", resource = "eletronics", mul = 1.5, days = 1095, source = "Era: TV wave" }
    end,
  },
  microchip = {
    title = "Microchip", from_year = 1975, needs = "transistor",
    text = "Integrated circuits: electronics factories need 40 % fewer components and make 30 % more.",
    effect = function()
      for _, t in ipairs(ELECTRONICS_FACTORIES()) do
        rule{ target = "input", type = t, resource = "ecomponents", mul = 0.6, source = "Era: microchip" }
        rule{ target = "output", type = t, resource = "eletronics", mul = 1.3, source = "Era: microchip" }
      end
    end,
  },
  western = {
    title = "Western electronics", chance = 0.04, from_year = 1970, pause = 1095,
    text = "Cheap devices from the west: western imports of electronics are 40 % cheaper for 1-2 years.",
    once = function()
      rule{ target = "price", resource = "eletronics", currency = "usd", mul = 0.6, days = math.random(365, 730), source = "Era: western electronics" }
    end,
  },
}
local ORDER = { "transistor", "tv_wave", "microchip", "western" }

-- building types that make electronics (from the recipes of the existing factories)
function ELECTRONICS_FACTORIES()
  local list, seen = {}, {}
  for _, b in ipairs(buildings{ kind = 6 }) do
    if b.output and b.output.eletronics and not seen[b.type] then seen[b.type] = true; list[#list + 1] = b.type end
  end
  return list
end

data.electronics = data.electronics or {}      -- name -> { since = day it began, free = next possible day }

local function done(name) local r = research(name); return r and r.progress >= 1 end

local function start(name)
  local e = ERAS[name]
  data.electronics[name] = { since = world.date, free = world.date + (e.pause or 0) }
  if e.once then e.once() end
  if e.effect then e.effect() end
  notify("New technology: " .. e.title, e.text, "notification/gov_industry.png")
  log("electronics era " .. name .. " begins")
end

-- on loading: set the lasting effects of eras already reached again (rules with a duration are saved with the game)
for _, name in ipairs(ORDER) do
  local e = ERAS[name]
  if data.electronics[name] and e.effect then e.effect() end
end

local function check(monthly)
  for _, name in ipairs(ORDER) do
    local e, s = ERAS[name], data.electronics[name]
    if e.chance then
      if monthly and world.year >= (e.from_year or 0) and (not s or world.date >= s.free)
         and math.random() < 1 - (1 - e.chance) ^ (1 / 12) then start(name) end
    elseif not s then
      local ok = (e.research and done(e.research)) or (e.from_year and world.year >= e.from_year)
      if e.needs and not data.electronics[e.needs] then ok = false end
      if ok then start(name) end
    end
  end
end

on_load(function() check(false) end)
on_month(function() check(true) end)
on_research_done(function() check(false) end)

-- console
function electronics_eras()
  local out = {}
  for _, name in ipairs(ORDER) do
    local s = data.electronics[name]
    out[#out + 1] = string.format("%s: %s", name, s and ("since day " .. s.since) or "not yet")
  end
  return table.concat(out, "\n")
end
function electronics_start(name)
  if not ERAS[name] then return "unknown, possible: " .. table.concat(ORDER, ", ") end
  start(name); return name .. " started"
end
