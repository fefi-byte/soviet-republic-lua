-- long_game.lua: a slower republic for long games. All numbers are only suggestions.
-- The console shows a type:  = truck("706")

-- citizens: a quarter of the speed of the game (about 4 years of life per year), births to match
game_value("aging", 0.25)
game_value("birth_rate", 0.25)

-- things last longer, but nothing is for free
game_value("clothes_wear", 0.5)
game_value("vehicle_wear", 0.6)
game_value("fuel_use", 1.3)
game_value("heating", 1.2)

-- vehicles: old lorries stay on sale for five more years, trains cost more
on_load(function()
  for _, v in ipairs(vehicle_types{ kind = "road" }) do
    if v.to > 0 and v.to < 1970 then vehicle_set("=" .. v.name, { to = v.to + 5 }) end
  end
  vehicle_set({ kind = "locomotive" }, { cost = 1.4 })
end)

function truck(name)
  local t = {}
  for _, v in ipairs(vehicle_types(name)) do
    t[#t + 1] = string.format("%s  %s  %.0f km/h  %.1f t  %d-%d", v.name, game_text(v.text) or "", v.speed, v.capacity, v.from, v.to)
  end
  return table.concat(t, "\n")
end
