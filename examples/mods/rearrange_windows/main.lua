-- Example: read and rearrange windows of the game (needs fenster.dll 1.4)

-- 1. What is in a window? Writes all rows to tesmioloader.log - that is how to find the anchors.
local SHOW = false
local function show(name, win)
  if not SHOW then return end
  for i, r in ipairs(win:rows()) do
    log(string.format("%s %2d  y=%6.1f  %-40s  %s", name, i, r.y, r.icon or "-", r.text))
  end
end

-- 2. Residential building: insert a row after "Car owners" (2397 = text number, works in every language)
on_building_window(function(b, win)
  show(b.type, win)
  if b.kind == 2 then
    win:insert{ after = 2397, height = 30, icon = "editor/icon_car.png", color = "#7A1010",
      text = function() return string.format("Happiness in the republic: %d %%", math.floor(citizens_status_avg(0) * 100 + 0.5)) end }
  end
end)

-- 3. Population overview: hide education and electronics
on_window("population", function(win)
  show("population", win)
  win:remove{ from_icon = "editor/education_none.png", to_icon = "editor/eletronic_radio.png" }
end)
