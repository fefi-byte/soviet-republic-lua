-- ui_demo.lua: example of an own window (needs fenster.dll)
local count = 0

local w = ui.window{ id = "demo", title = "Lua window", x = 140, y = 200, w = 440, h = 250 }
w:text  { id = "info", text = "Clicks: 0", size = 22 }
w:text  { id = "date", text = "Year: " .. tostring(world.year), size = 16 }
w:button{ id = "plus", text = "+1", x = 0, w = 120,
          on_click = function()
              count = count + 1
              w:set("info", { text = "Clicks: " .. count })
              w:set("bar", { value = (count % 11) / 10, text = (count % 11) * 10 .. " %" })
          end }
w:check { id = "red", text = "Paint it red", value = false,
          on_change = function(on) w:set("info", { color = on and "#990000" or "#202020" }) end }
w:bar   { id = "bar", value = 0, text = "0 %", w = 400 }

on_day(function() w:set("date", { text = "Year: " .. tostring(world.year) .. ", day " .. tostring(world.day) }) end)
