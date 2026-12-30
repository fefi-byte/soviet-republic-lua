-- ui_bonus_button.lua: a button in every factory window with the sum of all rules that act on it; a click lists them one by one.
-- Works with the rules of all mods, because factors(b).details names the source of every factor (API 0.17, window.dll 1.9).
local NAME = { productivity = "Productivity", output = "Output", input = "Raw materials", machine_wear = "Machine wear", building_wear = "Building wear" }

local function percent(f) return string.format("%+.0f %%", (f - 1) * 100) end

local function productivity(b)                           -- all factors on productivity multiplied
  local f = 1
  for _, d in ipairs(factors(b).details) do if d.target == "productivity" then f = f * d.mul end end
  return f
end

local function open_list(b)
  ui.remove("bonus_list")                                -- only one of these windows at a time
  local list = factors(b).details
  local w = ui.window{ id = "bonus_list", title = "What acts here: " .. b.display, x = 700, y = 220, w = 560, h = 110 + math.max(1, #list) * 28 }
  if #list == 0 then w:text{ text = "No rule acts on this factory.", x = 0, y = 0, size = 16 } end
  for i, d in ipairs(list) do
    local y = (i - 1) * 28
    local less = d.target == "input" or d.target:find("wear")                 -- here less is better
    local good = d.mul > 1; if less then good = d.mul < 1 end
    w:text{ text = d.source ~= "" and d.source or "(no source)", x = 0, y = y, size = 16 }
    w:text{ text = (NAME[d.target] or d.target) .. (d.resource and " " .. d.resource or ""), x = 270, y = y, size = 16, color = "#606060" }
    w:text{ text = percent(d.mul), x = 450, y = y, size = 16, color = good and "#206020" or "#990000" }
  end
end

on_building_window(function(b, win)
  if b.kind ~= 6 then return end
  win:insert{ before = "Maximum production per workday", height = 32, x = 8, width = 190, size = 15,
    text = function() return "Bonuses: " .. percent(productivity(b)) end,
    on_click = function() open_list(b) end }
end)
