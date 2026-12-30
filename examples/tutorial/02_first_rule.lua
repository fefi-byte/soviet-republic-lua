-- 02_first_rule.lua: every building that makes clothes works 20 % better
rule{ target = "productivity", resource = "clothes", mul = 1.2, source = "Tutorial" }

-- check it: one line in tesmioloader.log for each of these buildings
on_load(function()
  for _, b in ipairs(buildings{ resource = "clothes" }) do
    log(string.format("%s: productivity x%.2f", b.display, factors(b).productivity_mul))
  end
end)
