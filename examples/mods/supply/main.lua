-- Supply: happiness by what the citizens have (happiness_model)
--   100 points, fixed sum: food, medicine, clothes = basic supply; electricity; the rest is shared by the comforts.
--   Water stays as in the original.
--   Every own need (need_add) takes its share of the comforts, the sum stays the same.
local S = settings{ title = { de = "Versorgung und Zufriedenheit", en = "Supply and happiness" },
  { id = "on", title = { de = "Zufriedenheit nach Versorgung", en = "Happiness by supply" }, default = true,
    help = { de = "Aus: Das Spiel rechnet wieder wie im Original.", en = "Off: the game calculates as in the original." } },
  { id = "basic", title = { de = "Punkte Grundversorgung", en = "Points: basic supply" }, default = 30, min = 10, max = 60, step = 5,
    help = { de = "Nahrung, Medizin, Kleidung (im Verhältnis 12 : 10 : 8). Mehr = leichterer Start.", en = "Food, medicine, clothes (12 : 10 : 8). More = easier start." } },
  { id = "power", title = { de = "Punkte Strom", en = "Points: electricity" }, default = 8, min = 0, max = 30, step = 1 },
}
local function values()
  local b, p = S.basic, S.power
  return { active = S.on,
    points = { food = b * 0.4, medicine = b / 3, clothes = b * 4 / 15, power = p, comfort = math.max(0, 100 - b - p) },
    weights = { meat = 1, pub = 1, culture = 1, sport = 1, electronics = 1, religion = 0 } }   -- the church does not count: it lowers loyalty
end
local function state() return table.concat({ tostring(S.on), S.basic, S.power }, ";") end
happiness_model(values())
local last = state()
on_day(function() local n = state(); if n ~= last then happiness_model(values()); last = n end end)

return { info = function() return happiness_info() end }
