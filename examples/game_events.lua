-- game_events.lua: the events of the game itself (epidemic, price jump, earthquake) under your own rules.
-- To try it in the console:  price_shock("oil", 0.8, 60)   |   game_event_stop("price")   |   = running()

-- how often the game rolls its own events: 1 = as usual, 0 = never
game_value("price_events", 0)            -- prices only move when this script says so
game_value("epidemics", 0.5)             -- half as many

-- every event the game or a campaign wants to start comes through here first
on_game_event(function(e)
  if e.name == "epidemic" then
    if world.year < 1965 then return false end          -- none in the first years
    e.strength = math.min(e.strength, 0.5)              -- and never a really bad one
  end
end)

-- a price jump of your own, with your own message instead of that of the game
function price_shock(resource, strength, days)
  local e, why = game_event_start("price", { resource = resource, strength = strength, days = days, message_day = -1 })
  if not e then return "not started: " .. why end
  notify("World market", string.format("%s will be up to %.0f %% dearer for %d days.", resource, strength * 100, e.days))
  return "started, highest price on day " .. e.peak
end

-- once a year, with a chance of 1 : 3
on_year(function()
  if math.random(3) == 1 then price_shock(({ "oil", "rawiron", "rawcoal", "wood" })[math.random(4)], 0.3 + math.random() * 0.9, math.random(60, 200)) end
end)

function running()
  local t = {}
  for _, e in ipairs(game_events()) do t[#t + 1] = string.format("%s: day %d%s", e.name, e.elapsed, e.days and " of " .. e.days or "") end
  return #t > 0 and table.concat(t, "\n") or "none"
end
