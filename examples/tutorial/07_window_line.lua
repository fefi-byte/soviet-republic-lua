-- 07_window_line.lua: two lines of our own in the window of every factory
on_building_window(function(b, win)
  if b.kind ~= 6 then return end
  local free = b.workers_needed - b.workers
  win:text{ text = free > 0 and "Free jobs: " .. free or "Every job is taken", size = 18, color = free > 0 and "#990000" or "#206020" }
  if b.data.opened then win:text{ text = "Opened in " .. b.data.opened, size = 16 } end      -- from 04_remember.lua
end)
