-- A game that starts without a window (conf.lua) and makes one with
-- love.window.setMode(). In a hidden run (CLOVE_HIDDEN=1) that window must be
-- hidden too. tests/lua/run.sh runs it under tests/hidden/no_window_x11.py,
-- which fails if the window is ever mapped, so it draws for a second to give
-- the watcher time to look.
local elapsed = 0

function love.load()
    love.window.setMode(320, 240)
end

function love.update(dt)
    elapsed = elapsed + dt
    if elapsed >= 1 then
        print("CLOVE_TEST_OK")
        love.event.quit()
    end
end

function love.draw()
    love.graphics.rectangle("fill", 10, 10, 100, 50)
end
