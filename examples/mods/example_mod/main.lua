-- Example mod: copy the folder to plugins/lua/mods/ (so that plugins/lua/mods/example_mod/main.lua exists)

-- Settings: shown in the settings window (key F8); S.winter and so on always hold the current value
S = settings{ title = { de = "Beispiel-Mod", en = "Example mod" },
  { id = "winter", title = { de = "Harter Winter", en = "Hard winter" }, default = true },
  { id = "increase", title = { de = "Preisaufschlag Kleidung", en = "Clothes price increase" }, default = 50, min = 10, max = 200, step = 10, unit = "%" },
}

local texts = include("texts")            -- another file of this mod: texts.lua

on_month(function()
  if world.month == 12 and S.winter then
    rule{ target = "price", resource = "clothes", mul = 1 + S.increase / 100, days = 90 }
    notify(texts.title, texts.winter(S.increase))
    data.winters = (data.winters or 0) + 1   -- data belongs to this mod only and is saved with the game
    log("winter number " .. data.winters)
  end
end)
