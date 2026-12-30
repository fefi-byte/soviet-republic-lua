-- 01_hello.lua: a message as soon as a save is loaded
on_load(function()
  notify("Hello, comrade!", "Your first script is running. It is the year " .. world.year .. ".")
  log("hello from 01_hello.lua, buildings: " .. world.building_count)
end)
