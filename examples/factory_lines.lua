-- factory_lines.lua: one factory with several production lines, the player shares out the workers (0.18.0)
-- Needs a factory of your own. Its building.ini names every good once ($PRODUCTION, $CONSUMPTION, a storage for each), here for the type "improvised_factory".
-- A line without raw material stands still, the others go on. Fabric goes straight from its line to the clothes.
local TYPE = "improvised_factory"
local LINES = {                                          -- tonnes per day with all workers on this line
  food    = { output = { food = 2.0 },    input = { plants = 8.0 } },
  fabric  = { output = { fabric = 0.8 },  input = { plants = 6.4 } },
  clothes = { output = { clothes = 0.4 }, input = { fabric = 1.2 } },
}
local ORDER, TITLE = { "food", "fabric", "clothes" }, { food = "Food", fabric = "Fabric", clothes = "Clothes" }
if #building_types(TYPE) == 0 then log("factory_lines.lua: there is no building type " .. TYPE) return end
factory_lines{ type = TYPE, lines = LINES }

on_load(function()                                       -- the shares are not saved by the API: keep them in b.data
  for _, b in ipairs(buildings{ type = TYPE }) do line_shares(b, b.data.shares or { food = 1 }) end
end)
on_building_built(function(b) if b.type:find(TYPE, 1, true) then b.data.shares = { food = 1 }; line_shares(b, b.data.shares) end end)

-- One line gets the share v, the others give or take in proportion: the total stays 100 %
local function set_share(shares, name, v)
  v = math.max(0, math.min(1, v))
  local rest = 0
  for _, n in ipairs(ORDER) do if n ~= name then rest = rest + (shares[n] or 0) end end
  for _, n in ipairs(ORDER) do
    if n == name then shares[n] = v
    elseif rest > 0 then shares[n] = (shares[n] or 0) / rest * (1 - v)
    else shares[n] = (1 - v) / (#ORDER - 1) end
  end
end

local function percent(x) return string.format("%.0f %%", x * 100) end
local function open(b)
  ui.remove("lines")
  local w = ui.window{ id = "lines", title = "Production lines: " .. b.display, x = 660, y = 220, w = 640, h = 90 + #ORDER * 62 }
  local function draw()
    local info = line_info(b)
    for _, n in ipairs(ORDER) do
      local i, out = info[n], {}
      for good, t in pairs(i.output) do out[#out + 1] = string.format("%.2f t of %s per day", t, good) end
      w:set(n, { value = i.share, text = percent(i.share) })
      w:set(n .. "_state", { text = i.state == "missing" and "no " .. i.good or i.state == "full" and "storage full: " .. i.good or i.state == "off" and "off" or table.concat(out, ", ") })
    end
  end
  for k, n in ipairs(ORDER) do
    local y = (k - 1) * 62
    local function change(by) return function() local s = b.data.shares; set_share(s, n, (s[n] or 0) + by); line_shares(b, s); draw() end end
    w:text{ text = TITLE[n], x = 0, y = y + 6, size = 18 }
    w:button{ text = "-", x = 150, y = y, w = 40, h = 32, on_click = change(-0.05) }
    w:bar{ id = n, value = 0, text = "", x = 200, y = y, w = 330 }
    w:button{ text = "+", x = 545, y = y, w = 40, h = 32, on_click = change(0.05) }
    w:text{ id = n .. "_state", text = "", x = 200, y = y + 36, size = 14, color = "#606060" }
  end
  draw()
end
on_building_window(function(b, win)
  if not b.type:find(TYPE, 1, true) then return end
  win:insert{ before = "Maximum production per workday", height = 32, x = 8, width = 190, size = 15, text = "Production lines", on_click = function() open(b) end }
end)
