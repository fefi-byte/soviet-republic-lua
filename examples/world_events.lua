-- world_events.lua: world events and border crises.
-- Every month each event is rolled (chance per year). An event never runs twice at the same time.
-- The effects are ordinary rules with a duration -> they are saved with the game and end by themselves.
-- To try it in the console:  event("oil_crisis")   |   = events_active()
--
-- Fields of an event:
--   chance  probability per year (0..1)             from    earliest year
--   days    duration (number or {min, max})         pause   days after the end before it can come again
--   without events that must not run at the same time
--   start(days) sets the rules, title/text for the message, end_text for the message at the end

local PICTURE = "notification/gov_industry.png"

local EVENTS = {
  bad_harvest = {
    chance = 0.12, from = 1950, days = 365, pause = 365, without = { "record_harvest" },
    title = "Bad harvest", text = "Drought and pests: plants cost 2.5 times as much for a year.",
    end_text = "The harvest has recovered, the price of plants is back to normal.",
    start = function(t)
      rule{ target = "price", resource = "plants", mul = 2.5, days = t, source = "Event: bad harvest" }
    end,
  },
  record_harvest = {
    chance = 0.10, from = 1950, days = 365, pause = 365, without = { "bad_harvest" },
    title = "Record harvest", text = "The collective farms report record yields: plants cost only 60 % for a year.",
    end_text = "The record harvest is used up, plants cost the normal price again.",
    start = function(t)
      rule{ target = "price", resource = "plants", mul = 0.6, days = t, source = "Event: record harvest" }
    end,
  },
  oil_crisis = {
    chance = 0.06, from = 1970, days = { 180, 360 }, pause = 1500,
    title = "Oil crisis", text = "The oil countries cut their deliveries: crude oil costs three times as much, and everything made of oil follows.",
    end_text = "The oil crisis is over, prices calm down.",
    start = function(t)
      rule{ target = "base_price", resource = "oil", mul = 3, days = t, source = "Event: oil crisis" }
      rule{ target = "inflation", resource = "oil", mul = 2, days = t, source = "Event: oil crisis" }
    end,
  },
  steel_boom = {
    chance = 0.08, from = 1950, days = { 180, 365 }, pause = 730,
    title = "Steel boom", text = "The west is building: steel fetches almost twice the price.",
    end_text = "The steel boom has faded.",
    start = function(t)
      rule{ target = "price", resource = "steel", mul = 1.8, days = t, source = "Event: steel boom" }
      rule{ target = "price", resource = "rawiron", mul = 1.3, days = t, source = "Event: steel boom" }
    end,
  },
  border_conflict = {                                -- the western customs houses are closed for a while
    chance = 0.10, from = 1950, days = { 30, 120 }, pause = 365,
    title = "Border conflict", text = "Incident at the western border: all western customs houses are closed until further notice.",
    end_text = "The western border is open again.",
    condition = function() return #buildings{ border = "west" } > 0 end,
    start = function(t)
      rule{ target = "customs", border = "west", set = 0, days = t, source = "Event: border conflict" }
      rule{ target = "status_text", border = "west", text = "Closed: border conflict", days = t, source = "Event: border conflict" }
    end,
  },
  eastern_border = {                                 -- less often: the eastern border closes too
    chance = 0.04, from = 1950, days = { 20, 60 }, pause = 730,
    title = "Dispute among brothers", text = "Political dispute with the neighbours: the eastern customs houses are closed.",
    end_text = "The eastern border is open again.",
    condition = function() return #buildings{ border = "east" } > 0 end,
    start = function(t)
      rule{ target = "customs", border = "east", set = 0, days = t, source = "Event: eastern border" }
      rule{ target = "status_text", border = "east", text = "Closed: dispute among brothers", days = t, source = "Event: eastern border" }
    end,
  },
  rouble_crisis = {
    chance = 0.04, from = 1960, days = { 180, 360 }, pause = 1500, without = { "currency_reform" },
    title = "Rouble crisis", text = "The rouble loses value: all base prices in roubles rise by 20 %, inflation picks up.",
    end_text = "The rouble crisis is over, but prices stay higher.",
    start = function(t)
      change_base_price{ mul = 1.2, currency = "rub" }                 -- permanent
      rule{ target = "inflation", currency = "rub", mul = 2.5, days = t, source = "Event: rouble crisis" }
    end,
  },
  currency_reform = {
    chance = 0.02, from = 1960, days = 365, pause = 3650, without = { "rouble_crisis" },
    title = "Currency reform", text = "New roubles: 10 % of the republic's rouble savings are lost, in return rouble prices are frozen for a year.",
    end_text = "Prices may move again.",
    condition = function() return world.rub > 0 end,
    start = function(t)
      book{ rub = -math.floor(world.rub * 0.10) }
      rule{ target = "inflation", currency = "rub", set = 0, days = t, source = "Event: currency reform" }
    end,
  },
}

-- saved with the game: data.events[name] = { stop = day, free = day }
data.events = data.events or {}

local function active(name)
  local s = data.events[name]
  return s and s.stop and world.date < s.stop
end

local function possible(name)
  local e, s = EVENTS[name], data.events[name]
  if world.year < (e.from or 0) or active(name) then return false end
  if s and s.free and world.date < s.free then return false end
  for _, n in ipairs(e.without or {}) do if active(n) then return false end end
  if e.condition and not e.condition() then return false end
  return true
end

local function start(name)
  local e = EVENTS[name]
  local t = type(e.days) == "table" and math.random(e.days[1], e.days[2]) or e.days
  e.start(t)
  data.events[name] = { stop = world.date + t, free = world.date + t + (e.pause or 0) }
  notify(e.title, e.text .. string.format(" (%d days)", t), e.picture or PICTURE)
  log(string.format("world event %s started, %d days", name, t))
end

local function names()                                -- always in the same order
  local n = {}; for k in pairs(EVENTS) do n[#n + 1] = k end
  table.sort(n); return n
end

-- console: event("name") starts at once (without rolling and pause)
function event(name)
  if not EVENTS[name] then return "unknown, possible: " .. table.concat(names(), ", ") end
  start(name); return name .. " started"
end
function events_active()
  local out = {}
  for _, name in ipairs(names()) do
    if active(name) then out[#out + 1] = string.format("%s: %d days left", name, data.events[name].stop - world.date) end
  end
  return #out > 0 and table.concat(out, "\n") or "none"
end

on_month(function()
  for _, name in ipairs(names()) do
    local p = 1 - (1 - EVENTS[name].chance) ^ (1 / 12)   -- chance per year converted to a month
    if possible(name) and math.random() < p then start(name) end
  end
end)

on_day(function()
  for name, s in pairs(data.events) do
    if s.stop and world.date >= s.stop then
      local e = EVENTS[name]
      if e then notify(e.title .. " is over", e.end_text, e.picture or PICTURE) end
      s.stop = nil
    end
  end
end)
