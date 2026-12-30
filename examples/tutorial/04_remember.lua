-- 04_remember.lua: count finished buildings; the numbers are saved with the game
data.finished = data.finished or 0          -- keep the saved number, start with 0 in a new save

on_building_built(function(b)
  data.finished = data.finished + 1
  b.data.opened = world.year                -- a note on this one building, saved as well
  if data.finished % 10 == 0 then
    notify("Construction", "Building number " .. data.finished .. " is finished: " .. b.display)
  end
end)
