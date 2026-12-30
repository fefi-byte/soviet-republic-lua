-- 08_own_window.lua: key F6 opens a window with the ten busiest factories
local function open_window()
  local old = ui.get("tutorial_factories")
  if old then ui.remove("tutorial_factories") return end               -- second press closes it

  local list = buildings{ kind = 6 }
  table.sort(list, function(a, b) return a.efficiency > b.efficiency end)

  local w = ui.window{ id = "tutorial_factories", title = "Busiest factories", x = 120, y = 160, w = 520, h = 420 }
  for i = 1, math.min(10, #list) do
    local b, y = list[i], (i - 1) * 34
    w:text{ text = b.display .. ", " .. b.area, x = 0, y = y + 4, size = 16 }
    w:bar{ value = math.min(1, b.efficiency), text = string.format("%.0f %%", b.efficiency * 100), x = 290, y = y, w = 200 }
  end
end

on_key("F6", open_window)
