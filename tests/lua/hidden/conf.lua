-- No window at start: main.lua makes one with love.window.setMode().
function love.conf(t)
    t.window.window = false
end
