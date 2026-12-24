-- Example: a research with one command
research_add{
  name        = "example_rolling",
  title       = { de = "Neue Walztechnik", en = "New rolling technology" },
  description = { de = "+5 % Stahl bei gleichem Einsatz.", en = "+5 % steel from the same input." },
  category    = "technical",            -- technical, medical, soviet, space
  cost        = 1500,                   -- workdays
  after       = "steel_production",     -- prerequisite(s)
  -- material needs a building with storage. Without place that is the academy (workshop building 9100000700), which is not part of
  -- this plugin: name your own research building here, otherwise no building offers this research.
  -- place    = "9100000999/my_institute",
  material    = { steel = 60, mcomponents = 20 },
  rules       = { target = "output", resource = "steel", mul = 1.05 },
}
research_add{
  name = "example_campaign", title = { de = "Stahl-Werbung", en = "Steel campaign" }, cost = 500, category = "soviet",
  after = "example_rolling",
  active = function() log("the steel campaign is active") end,
  done   = function() notify("Steel campaign", "The campaign is finished.") end,
}
