-- ui_replace_text.lua: replace texts of the game
ui.replace_text("Current production percentage", "Productivity (replaced everywhere)")
on_building_window(function(b, win)
    win:replace("Maximum production per workday", "Max. per day (only in this window)")
    win:hide_text("Notify me when production will stop")
end)
