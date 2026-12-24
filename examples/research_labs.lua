-- Research only in labs: universities (kind 27) no longer research; a lab needs 0.1 t steel
-- per research day or stops. ("lab_engineering" is a placeholder type name.)
rule{ target = "research", kind = 27, set = 0, source = "Universities only teach" }  -- labs need their own type (not kind 27)

on_day(function()
  for _, lab in ipairs(buildings{ type = "lab_engineering" }) do
    if take(lab, { steel = 0.1 }) then
      if lab.data.stop then remove(lab.data.stop); lab.data.stop = nil end
    elseif not lab.data.stop then
      lab.data.stop = rule{ target = "research", building = lab.key, set = 0, source = "Lab: no steel", save = true }
    end
  end
end)
