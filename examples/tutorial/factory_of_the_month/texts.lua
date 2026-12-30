-- texts.lua: all texts in one place, loaded with include("texts")
return {
  title = "Factory of the month",
  winner = function(w) return string.format("%s in %s works %d %% better this month.", w.name, w.area, w.percent) end,
}
