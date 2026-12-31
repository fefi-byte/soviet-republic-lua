-- container_supply.lua: "keep this container unloading facility supplied with these goods". A button in the window of the facility opens a list of the goods
-- that are sold in containers; the player sets how many tonnes of each have to be in its warehouse. If there is less, full containers are bought at the
-- customs house at the price of the game. Open trucks of a distribution office bring them, once the player has given that office the customs house as
-- source and the facility as target. Trucks, trains and ships on a line of the player's own ("load vehicles") take them along as well.
-- The choice is kept in the save. Without this script nothing is bought any more; what is on its way arrives.
local STEP = 25                                                                  -- tonnes per click
local STATE = {
  ok = "enough", buying = "buying", limit = "too many containers not unloaded", warehouse_full = "warehouse full", no_room_at_customs = "no room at the customs house",
  no_money = "not enough money", no_customs_house = "no customs house", border_closed = "border closed", not_sold = "not sold now", under_construction = "not finished" }

local function apply(b, good)                                                    -- hands the choice of the player to the plugin
  local ok, why = container_supply{ to = b, good = good, amount = b.data.supply[good] or 0 }
  if not ok then log("container_supply, " .. good .. ": " .. tostring(why)) end
end

local function open(b)
  ui.remove("container_supply")
  local list = container_offers()
  for i = #list, 1, -1 do if not list[i].size:find("covered_20", 1, true) then table.remove(list, i) end end
  table.sort(list, function(x, y) return x.good < y.good end)
  local want = b.data.supply
  local w = ui.window{ id = "container_supply", title = "Supply by container", x = 500, y = 150, w = 900, h = 150 + #list * 32 }
  w:text{ text = "Tonnes that have to be in the warehouse. If there is less, full containers are bought.", x = 0, y = 0, size = 16 }
  local function draw()
    local now = {}
    for _, s in ipairs(container_supplies(b)) do now[s.good] = s end
    for _, o in ipairs(list) do
      local s = now[o.good]
      w:set(o.good, { text = want[o.good] and string.format("%d t", want[o.good]) or "-" })
      w:set(o.good .. "_state", { text = s and string.format("%.0f t here, %.0f t in %d containers - %s", s.have, s.coming_tonnes, s.standing + s.on_the_way + s.at_customs, STATE[s.state] or s.state) or "" })
    end
  end
  for i, o in ipairs(list) do
    local y, good = 34 + (i - 1) * 32, o.good
    local function change(by) return function()
      local t = (want[good] or 0) + by
      want[good] = t > 0 and t or nil
      apply(b, good); draw()
    end end
    w:image{ tex = "resources/" .. good .. ".png", x = 0, y = y, w = 26, h = 26 }
    w:text{ text = good, x = 34, y = y + 4, size = 16 }
    w:text{ text = string.format("%.1f t for %.0f R", o.tonnes, o.rub), x = 190, y = y + 5, size = 14, color = "#606060" }
    w:button{ text = "-", x = 360, y = y, w = 32, h = 26, on_click = change(-STEP) }
    w:text{ id = good, text = "-", x = 402, y = y + 4, size = 16 }
    w:button{ text = "+", x = 460, y = y, w = 32, h = 26, on_click = change(STEP) }
    w:text{ id = good .. "_state", text = "", x = 505, y = y + 5, size = 14, color = "#404040" }
  end
  w:text{ text = "Price: a 20' container for rubles, the box itself is free. Which size comes depends on the trucks.", x = 0, y = 40 + #list * 32, size = 14, color = "#606060" }
  draw()
end

local function summary(b)                                                        -- one line for the window of the facility
  local n, t = 0, 0
  for _, s in ipairs(container_supplies(b)) do n = n + 1; t = t + s.coming_tonnes end
  return n == 0 and "Supply by container: off" or string.format("Supply by container: %d goods, %.0f t on the way", n, t)
end

on_building_window(function(b, win)
  if container_facility(b) ~= "unload" then return end
  b.data.supply = b.data.supply or {}
  win:insert{ before = 2183, height = 34, x = 8, width = 330, size = 15, text = function() return summary(b) end, on_click = function() open(b) end }
end)
on_load(function()                                                               -- orders are not part of the save, the choice of the player is
  for _, b in ipairs(buildings()) do
    if container_facility(b) == "unload" then for good in pairs(b.data.supply or {}) do apply(b, good) end end
  end
end)
