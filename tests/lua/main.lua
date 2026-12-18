-- Smoke test for CLove's Lua backend (USE_LUA=ON), run by tests/lua/run.sh.
-- It checks the Lua the engine embeds, the bindings that changed when Lua went
-- from 5.1 to 5.5, and that a few frames go by; then it prints CLOVE_TEST_OK.

local function check(cond, msg)
    if not cond then error(msg, 2) end
end

local frames = 0
local FRAMES_TO_RUN = 30

function love.load()
    check(_VERSION == "Lua 5.5", "the engine embeds Lua 5.5, not " .. tostring(_VERSION))

    -- Lua 5.3 and later have integers: 255 * 0.5 is the float 127.5. The
    -- bindings truncate it, as they did on Lua 5.1, instead of reading 0
    -- (lua_tointeger) or raising an error (luaL_optinteger).
    love.graphics.setColor(255 * 0.5, 64.9, 10, 255 * 0.5)
    local r, g, b, a = love.graphics.getColor()
    check(r == 127 and g == 64 and b == 10 and a == 127,
          "setColor truncates fractions: got " .. r .. " " .. g .. " " .. b .. " " .. a)
    love.graphics.setBackgroundColor(20.5, 30, 40)
    local br, bg, bb = love.graphics.getBackgroundColor()
    check(br == 20 and bg == 30 and bb == 40, "setBackgroundColor truncates too")
    love.graphics.setColor(255, 255, 255, 255)

    -- luaL_register became luaL_setfuncs: the modules and an object's methods.
    check(type(love.graphics.newMesh) == "function", "love.graphics is filled in")
    check(type(love.timer.getDelta) == "function", "love.timer is filled in")
    local image = love.graphics.newImage("sheet.png")
    check(image:getWidth() > 0, "an image knows its width")

    -- lua_objlen became lua_rawlen: a mesh reads its vertex and index tables'
    -- lengths. A vertex is {x, y, u, v[, r, g, b, a]}; the indices come as a
    -- table holding one table of them (that is how l_graphics_newMesh reads it).
    local mesh = love.graphics.newMesh({
        {0, 0, 0, 0},
        {64, 0, 1, 0},
        {64, 64, 1, 1},
        {0, 64, 0, 1, 255, 0, 0, 255},
    }, 6, {{0, 1, 2, 0, 2, 3}}, "triangles")
    check(mesh ~= nil, "a mesh is made from vertex tables")
    mesh:setTexture(image)
    _G.mesh = mesh

    check(math.type(3) == "integer" and math.type(3.5) == "float", "the 5.3+ math library")
    check(utf8.len("ăîș") == 3, "the utf8 library")
end

function love.update(dt)
    frames = frames + 1
    if frames == FRAMES_TO_RUN then
        print("CLOVE_TEST_OK")
        love.event.quit()
    end
end

function love.draw()
    love.graphics.rectangle("fill", 10, 10, 100.5, 50)
    love.graphics.draw(_G.mesh, 200, 100)
end
