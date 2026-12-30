-- 05_look_around.lua: once a month a list of the factories that lack workers
local function short_of_workers()
  local list = {}
  for _, b in ipairs(buildings{ kind = 6 }) do           -- 6 = factory
    if not b.under_construction and b.workers < b.workers_needed / 2 then
      list[#list + 1] = string.format("%s in %s: %d of %d", b.display, b.area, b.workers, b.workers_needed)
    end
  end
  return list
end

on_month(function()
  local list = short_of_workers()
  if #list == 0 then return end
  notify("Workers wanted", #list .. " factories have less than half of their workers.")
  for _, line in ipairs(list) do log(line) end
end)
