-- Drives apps/spirit-level/level.lua against a simulated display, sensor and keys.
-- arg[1] is the script; arg[2], when given, is a directory for PBM snapshots.
local script, snapshots = arg[1], arg[2]
local G = 9.80665

-- A device whose sensor has a constant error. `quarter` is the edge it stands
-- on (display orientation / 90) or "flat"; angles are the true slopes.
local function vector(pose)
    local up_r, up_u, out
    if pose.flat then
        up_r, up_u = math.sin(math.rad(pose.x)), math.sin(math.rad(pose.y))
        out = math.sqrt(1 - up_r * up_r - up_u * up_u)
    else
        local e, lean = math.rad(pose.tilt), math.rad(pose.lean or 0)
        up_r, up_u, out = math.sin(e), math.cos(e) * math.cos(lean), math.cos(e) * math.sin(lean)
        -- Undo the quarter turns: unrotated screen directions.
        for _ = 1, pose.quarter do up_r, up_u = up_u, -up_r end
    end
    local bias = pose.bias or {0, 0}
    return up_r * G + bias[2], up_u * G - bias[1], out * G
end

-- How the sensor sits in the simulated device: from screen right, screen up
-- and out of the screen to the sensor's x, y and z.
local function sticky(right, up, out) return {x = -up, y = right, z = out} end

local function run(options)
    local W, H = options.width or 400, options.height or 240
    local pixels, ink, now, exit = {}, 1, 0, false
    local frames, last, files = 0, nil, options.files or {}
    local gfx = {WHITE = 0, BLACK = 1, KEY_ESCAPE = 27, KEY_UP = 128, KEY_DOWN = 129}
    local keys = {}
    local steps, step = options.steps, 0
    local pose
    local results = {}
    local function int(...)
        for _, v in ipairs({...}) do assert(math.tointeger(v), "not an integer") end
    end
    local function set(x, y)
        assert(x >= 0 and x < W and y >= 0 and y < H,
               string.format("drawing outside the canvas: %d,%d", x, y))
        pixels[y * W + x] = ink
    end
    function gfx.begin() end
    gfx["end"] = function() results.ended = true end
    function gfx.size() return W, H end
    function gfx.clear() for i = 0, W * H - 1 do pixels[i] = 0 end end
    function gfx.color(c) ink = c end
    function gfx.fill_rect(x, y, w, h)
        int(x, y, w, h)
        assert(w > 0 and h > 0)
        for j = y, y + h - 1 do for i = x, x + w - 1 do set(i, j) end end
    end
    function gfx.fill_circle(x, y, r)
        int(x, y, r)
        for j = -r, r do for i = -r, r do
            if i * i + j * j <= r * r then set(x + i, y + j) end
        end end
    end
    function gfx.circle(x, y, r)
        int(x, y, r)
        for j = -r, r do for i = -r, r do
            local d = i * i + j * j
            if d <= r * r and d > (r - 1) * (r - 1) then set(x + i, y + j) end
        end end
    end
    function gfx.present()
        frames = frames + 1
        last = table.move(pixels, 0, W * H - 1, 0, {})
    end
    function gfx.getch(timeout)
        now = now + (timeout or 0)
        return table.remove(keys, 1)
    end
    local function advance()
        -- Every step lasts five simulated seconds.
        while not exit and now >= step * 5000 do
            if step > 0 then
                results[step] = {pixels = last, frames = frames, width = W, height = H}
            end
            step = step + 1
            local s = steps[step]
            if not s then exit = true return end
            pose = s.pose or pose
            if s.key then keys[#keys + 1] = s.key end
        end
    end
    local seed = 1
    local env = setmetatable({arg = {[0] = script, options.argument}}, {__index = _G})
    env.solaros = {
        gfx = gfx,
        should_exit = function() advance() return exit end,
        tick_interval = function() return 25 end,
        time = {sleep_ms = function(ms) now = now + ms advance() end},
        imu = {
            list = function() return options.no_sensor and {} or {{name = "imu0"}} end,
            sample = function()
                now = now + 10
                advance()
                local a = (options.mount or sticky)(vector(pose))
                for _, k in ipairs({"x", "y", "z"}) do
                    seed = (seed * 1103515245 + 12345) % 2147483648
                    a[k] = a[k] + (seed / 2147483648 - 0.5) * 0.02
                end
                return {acceleration_m_s2 = a}
            end,
        },
        board = {info = function()
            return {id = options.mount and "other_board" or "seeed_reterminal_sticky"}
        end},
        storage = {
            read_file = function(path) return files[path] or error("missing") end,
            write_file = function(path, data) files[path] = data return #data end,
        },
    }
    env.require = function(name) assert(name == "solaros") return env.solaros end
    local chunk = assert(loadfile(script, "t", env))
    results.ok, results.err = pcall(chunk)
    results.files = files
    return results
end

local function save(name, image)
    if not snapshots then return end
    local out = assert(io.open(snapshots .. "/" .. name .. ".pbm", "w"))
    out:write("P1\n", image.width, " ", image.height, "\n")
    for y = 0, image.height - 1 do
        out:write(table.concat(image.pixels, " ", y * image.width, (y + 1) * image.width - 1), "\n")
    end
    out:close()
end

local function same(a, b)
    if a.width ~= b.width then return false end
    for i = 0, a.width * a.height - 1 do
        if a.pixels[i] ~= b.pixels[i] then return false end
    end
    return true
end

local function one(pose, extra)
    local options = {steps = {{pose = pose}}}
    for k, v in pairs(extra or {}) do options[k] = v end
    local r = run(options)
    assert(r.ok, r.err)
    assert(r.ended)
    return r[1], r
end

-- Every edge down, with the display left at its default orientation, must
-- look the same to the reader as a display that was rotated to match.
for quarter = 0, 3 do
    for _, tilt in ipairs({0, 0.6, -2.3, 12}) do
        local pose = {quarter = quarter, tilt = tilt, lean = 10}
        local turned = one(pose)
        save(string.format("edge%d_%g", quarter * 90, tilt), turned)
        local portrait = quarter % 2 == 1
        local upright = one(pose, {argument = tostring(quarter * 90),
            width = portrait and 240 or 400, height = portrait and 400 or 240})
        local W, H = upright.width, upright.height
        -- Compare filled areas; circles have an odd size and map exactly too.
        for y = 0, H - 1 do
            for x = 0, W - 1 do
                local cx, cy = x, y
                if quarter == 1 then cx, cy = 399 - y, x
                elseif quarter == 2 then cx, cy = 399 - x, 239 - y
                elseif quarter == 3 then cx, cy = y, 239 - x end
                assert(turned.pixels[cy * 400 + cx] == upright.pixels[y * W + x],
                       "picture differs at quarter " .. quarter)
            end
        end
    end
end

-- The right side being high reads differently from the left side, and a lean
-- against the wall does not change the reading.
assert(not same(one({quarter = 0, tilt = 1}), one({quarter = 0, tilt = -1})))
assert(same(one({quarter = 0, tilt = 1}), one({quarter = 0, tilt = 1, lean = 35})))

save("flat", (one({flat = true, x = 1.2, y = -0.7})))
save("flat_level", (one({flat = true, x = 0, y = 0})))
save("flat_portrait", (one({flat = true, x = 1.2, y = -0.7}, {width = 240, height = 400})))

-- Slopes here are whole tenths, which only one displayed value can match,
-- and small: the uncorrected axis scales a slope by a few percent.
-- Calibrating an edge on a sloping shelf removes a sensor error of over two
-- degrees, keeps the shelf's own slope, and survives a restart.
local UP, bias = 128, {0.2, 0.4}
for quarter = 0, 3 do
    local function pose(tilt) return {quarter = quarter, tilt = tilt, bias = bias} end
    local r = run({steps = {
        {pose = pose(1.5)}, {key = UP}, {pose = pose(-1.5)}, {key = UP}, {}, {pose = pose(0.5)}}})
    assert(r.ok, r.err)
    save("turn" .. quarter, r[2])
    local clean = one({quarter = quarter, tilt = 0.5}, {files = {["/level.cal"] = "edge" .. quarter .. "=0"}})
    assert(same(r[6], clean), "edge calibration " .. quarter)
    local restarted = one(pose(0.5), {files = r.files})
    assert(same(restarted, clean), "stored calibration " .. quarter)
end

local r = run({steps = {
    {pose = {flat = true, x = 0.8, y = -1.1, bias = bias}}, {key = UP},
    {pose = {flat = true, x = -0.8, y = 1.1, bias = bias}}, {key = UP}, {},
    {pose = {flat = true, x = 0, y = 0, bias = bias}}}})
assert(r.ok, r.err)
save("flat_calibrated", r[6])
assert(same(r[6], (one({flat = true, x = 0, y = 0}, {files = {["/level.cal"] = "flatx=0\nflaty=0"}}))))

-- Enter does what Up does.
local function confirm_with(key)
    local result = run({steps = {
        {pose = {quarter = 0, tilt = 1, bias = bias}}, {key = key},
        {pose = {quarter = 0, tilt = -1, bias = bias}}, {key = key}, {}}})
    assert(result.ok, result.err)
    return assert(result.files["/level.cal"])
end
assert(confirm_with(13) == confirm_with(UP))

-- Changing the edge half way through, or cancelling, stores nothing.
for _, steps in ipairs({
    {{pose = {quarter = 0, tilt = 1}}, {key = UP}, {pose = {quarter = 1, tilt = 1}}, {key = UP}, {}},
    {{pose = {quarter = 0, tilt = 1}}, {key = UP}, {key = 129}, {}},
}) do
    r = run({steps = steps})
    assert(r.ok, r.err)
    assert(next(r.files) == nil)
end

-- A still device does not keep repainting the e-paper.
r = run({steps = {{pose = {quarter = 0, tilt = 0.75}}, {}, {}, {}, {}}})
assert(r.ok, r.err)
assert(r[5].frames - r[1].frames <= 1, "repaints while still: " .. r[5].frames - r[1].frames)

r = run({no_sensor = true, steps = {{pose = {quarter = 0, tilt = 0}}}})
assert(not r.ok and tostring(r.err):find("no motion sensor", 1, true))
-- A board with an unknown sensor position asks once, then reads the same as
-- the Sticky, whatever way the sensor is mounted.
local upright, lying = {quarter = 0, tilt = 0}, {flat = true, x = 0, y = 0}
for name, mount in pairs({
    plain = function(right, up, out) return {x = right, y = up, z = out} end,
    behind = function(right, up, out) return {x = -right, y = up, z = -out} end,
    sideways = function(right, up, out) return {x = out, y = right, z = up} end,
    down = function(right, up, out) return {x = up, y = right, z = -out} end,
}) do
    local setup = {{pose = upright}, {key = UP}, {pose = lying}, {key = UP}, {}}
    for quarter = 0, 3 do
        local pose = {quarter = quarter, tilt = 1.2}
        setup[6] = {pose = pose}
        r = run({mount = mount, steps = setup})
        assert(r.ok, r.err)
        assert(same(r[6], (one(pose))), name .. " edge " .. quarter)
        assert(same((one(pose, {mount = mount, files = r.files})), r[6]), name .. " restarted")
    end
    save("setup1", r[1])
    save("setup2", r[3])
    -- Set up while the display is turned by a quarter.
    setup = {{pose = {quarter = 1, tilt = 0}}, {key = UP}, {pose = lying}, {key = UP}, {}}
    r = run({mount = mount, argument = "90", width = 240, height = 400, steps = setup})
    assert(r.ok, r.err)
    local pose = {quarter = 2, tilt = 1.2}
    assert(same((one(pose, {mount = mount, files = r.files})), (one(pose))), name .. " turned")
end

-- Setup repeats when both positions are the same, and can be left.
local plain = function(right, up, out) return {x = right, y = up, z = out} end
r = run({mount = plain, steps = {{pose = upright}, {key = UP}, {}, {key = UP}, {}, {}}})
assert(r.ok and next(r.files) == nil and same(r[6], r[1]))
r = run({mount = plain, steps = {{pose = upright}, {key = 27}, {}}})
assert(r.ok and r.ended and next(r.files) == nil)

r = run({width = 128, height = 64, steps = {{pose = upright}}})
assert(not r.ok and r.ended and tostring(r.err):find("too small", 1, true))
r = run({argument = "45", steps = {{pose = {quarter = 0, tilt = 0}}}})
assert(not r.ok and r.ended)
print("spirit level ok")
