-- ui_building_window.lua: own rows at the bottom of every building window
on_building_window(function(b, win)
    win:text  { text = "Lua: " .. tostring(b.type) .. "  (" .. tostring(b.name) .. ")", size = 18, color = "#990000" }
    win:text  { id = "workers", text = "Workers: " .. tostring(b.workers) .. " / " .. tostring(b.workers_needed), size = 16 }
    win:bar   { id = "efficiency", value = b.efficiency or 0, text = string.format("Efficiency %.0f %%", (b.efficiency or 0) * 100), w = 360 }
    local n = 0
    win:button{ text = "Click me", w = 160, on_click = function()
        n = n + 1
        win:set("workers", { text = "Button pressed: " .. n .. "x" })
    end }
end)
