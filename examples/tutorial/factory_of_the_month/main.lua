-- Factory of the month: a complete small mod. Copy this folder to plugins/lua/mods/
-- Every month the factory with the best productivity wins and gets a bonus until the next month.

local T = include("texts")                               -- texts.lua in this folder

-- 1. Settings: a tab of its own in the window behind F8. S.bonus is always the current value.
local choose                                             -- the function comes further down, the button needs its name now
S = settings{ title = T.title,
  { heading = "Competition" },
  { id = "on",    title = "Choose a factory every month", default = true },
  { id = "bonus", title = "Bonus for the winner", default = 10, min = 5, max = 50, step = 5, unit = "%", help = "Counts from the next choice on." },
  { heading = "Now" },
  { text = function() return data.winner and T.winner(data.winner) or "No winner yet." end },
  { button = "Choose now", on_click = function() choose() end, help = "Does not wait for the next month." },
}

-- 2. The bonus. "save = true" keeps the rule in the save, its number is in data.rule so that it can be removed later.
local function bonus_percent()
  local r = research("factory_of_the_month_medals")      -- research/medals.lua: doubles the bonus
  return S.bonus * (r and r.progress >= 1 and 2 or 1)
end

function choose()
  local best
  for _, b in ipairs(buildings{ kind = 6 }) do
    if b.workers > 0 and (not best or b.efficiency > best.efficiency) then best = b end
  end
  if data.rule then remove(data.rule); data.rule = nil end
  if not best then data.winner = nil; return end
  local percent = bonus_percent()
  data.rule = rule{ target = "productivity", building = best.key, mul = 1 + percent / 100, source = T.title, save = true }
  data.winner = { key = best.key, name = best.display, area = best.area, percent = percent }
  best.data.wins = (best.data.wins or 0) + 1
  notify(T.title, T.winner(data.winner))
end

on_month(function() if S.on then choose() end end)

-- 3. The window of the factory shows it.
on_building_window(function(b, win)
  if b.kind ~= 6 then return end
  if data.winner and data.winner.key == b.key then
    win:text{ text = "Factory of the month: +" .. data.winner.percent .. " %", size = 18, color = "#990000" }
  end
  if b.data.wins then win:text{ text = "Titles so far: " .. b.data.wins, size = 16 } end
end)

-- 4. Other mods can ask for the winner: mods.factory_of_the_month.winner()
return { winner = function() return data.winner end }
