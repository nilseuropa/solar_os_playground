-- Spirit level for boards with an accelerometer.
--
-- Stand any edge of the device on a shelf to read its slope, or lay the device
-- flat to level a surface in both directions. The picture turns by itself to
-- suit the edge the device stands on, so leave the display orientation alone
-- while this runs. If the display is not at its default orientation, pass the
-- current one (0, 90, 180 or 270) as the only argument.
--
-- Keys: Up or Enter calibrates the current position, Down cancels, Escape or q
-- quits.
--
-- Calibration compares two readings of the same spot, the second with the
-- device turned half a turn, so the surface itself does not have to be level.
-- Each edge and the flat position keep their own correction.

local solaros = require("solaros")
local gfx = solaros.gfx
local imu = solaros.imu

local CAL_PATH = "/level.cal"
local SAMPLES = 12          -- readings averaged per update, about 0.1 s
local CAL_SAMPLES = 100     -- readings averaged per calibration step, about 1 s
local SETTLE_MS = 1500      -- lets the device stop moving after a key press
local MAX_CORRECTION = 8    -- degrees; more than this is not a sensor error
local FULL_SCALE = 5        -- degrees from the centre to the end of the vial
local KEY_Q = 113

-- Which sensor axis (1 = x, 2 = y, 3 = z, negative when reversed) points up
-- and to the right on the unrotated screen. Other boards are asked once, see
-- learn_axes().
local BOARD_AXES = {
    seeed_reterminal_sticky = {up = -1, right = 2},
}

if not (imu and imu.list()[1]) then
    error("no motion sensor found")
end

-- Glyphs are 5 by 7 cells, one number per row, leftmost cell in bit 4. The
-- firmware fonts cannot be drawn sideways, these can.
local FONT = {
    ["0"] = {14, 17, 19, 21, 25, 17, 14}, ["1"] = {4, 12, 4, 4, 4, 4, 14},
    ["2"] = {14, 17, 1, 2, 4, 8, 31},     ["3"] = {31, 2, 4, 2, 1, 17, 14},
    ["4"] = {2, 6, 10, 18, 31, 2, 2},     ["5"] = {31, 16, 30, 1, 1, 17, 14},
    ["6"] = {6, 8, 16, 30, 17, 17, 14},   ["7"] = {31, 1, 2, 4, 8, 8, 8},
    ["8"] = {14, 17, 17, 14, 17, 17, 14}, ["9"] = {14, 17, 17, 15, 1, 2, 12},
    A = {14, 17, 17, 31, 17, 17, 17}, B = {30, 17, 17, 30, 17, 17, 30},
    C = {14, 17, 16, 16, 16, 17, 14}, D = {28, 18, 17, 17, 17, 18, 28},
    E = {31, 16, 16, 30, 16, 16, 31}, F = {31, 16, 16, 30, 16, 16, 16},
    G = {14, 17, 16, 23, 17, 17, 15}, H = {17, 17, 17, 31, 17, 17, 17},
    I = {14, 4, 4, 4, 4, 4, 14},      L = {16, 16, 16, 16, 16, 16, 31},
    M = {17, 27, 21, 21, 17, 17, 17}, N = {17, 17, 25, 21, 19, 17, 17},
    O = {14, 17, 17, 17, 17, 17, 14}, P = {30, 17, 17, 30, 16, 16, 16},
    R = {30, 17, 17, 30, 20, 18, 17}, S = {15, 16, 16, 14, 1, 1, 30},
    T = {31, 4, 4, 4, 4, 4, 4},       U = {17, 17, 17, 17, 17, 17, 14},
    V = {17, 17, 17, 17, 17, 10, 4},  W = {17, 17, 17, 21, 21, 21, 10},
    X = {17, 17, 10, 4, 10, 17, 17},  Y = {17, 17, 17, 10, 4, 4, 4},
    ["."] = {0, 0, 0, 0, 0, 12, 12},  [":"] = {0, 12, 12, 0, 12, 12, 0},
    ["-"] = {0, 0, 0, 31, 0, 0, 0},   ["/"] = {0, 1, 2, 4, 8, 16, 0},
    ["*"] = {12, 18, 18, 12, 0, 0, 0}, -- degree sign
}

-- Drawing surface. `turn` is how many quarter turns clockwise the picture is
-- from the canvas; W and H are the size as the reader sees it.
local canvas_w, canvas_h, canvas_quarter
local turn, W, H = 0, 0, 0

local function face(quarter)
    turn = (quarter - canvas_quarter) % 4
    W, H = canvas_w, canvas_h
    if turn % 2 == 1 then W, H = H, W end
end

local function fill(x, y, w, h)
    if turn == 1 then
        x, y, w, h = canvas_w - y - h, x, h, w
    elseif turn == 2 then
        x, y = canvas_w - x - w, canvas_h - y - h
    elseif turn == 3 then
        x, y, w, h = y, canvas_h - x - w, h, w
    end
    gfx.fill_rect(x, y, w, h)
end

local function frame(x, y, w, h, t)
    fill(x, y, w, t)
    fill(x, y + h - t, w, t)
    fill(x, y + t, t, h - 2 * t)
    fill(x + w - t, y + t, t, h - 2 * t)
end

local function circle(x, y, radius, outline)
    if turn == 1 then
        x, y = canvas_w - 1 - y, x
    elseif turn == 2 then
        x, y = canvas_w - 1 - x, canvas_h - 1 - y
    elseif turn == 3 then
        x, y = y, canvas_h - 1 - x
    end
    local draw = outline and gfx.circle or gfx.fill_circle
    draw(x, y, radius)
end

local function text_width(text, size)
    return (#text * 6 - 1) * size
end

local function text(x, y, value, size)
    for i = 1, #value do
        local glyph = FONT[value:sub(i, i)]
        for row = 1, glyph and 7 or 0 do
            local start
            for column = 0, 5 do
                local set = column < 5 and glyph[row] & (16 >> column) ~= 0
                if set and not start then
                    start = column
                elseif start and not set then
                    fill(x + start * size, y + (row - 1) * size,
                         (column - start) * size, size)
                    start = nil
                end
            end
        end
        x = x + 6 * size
    end
end

local function centered(middle, y, value, size)
    text(middle - text_width(value, size) // 2, y, value, size)
end

-- Measurement ---------------------------------------------------------------

local function round(value)
    return math.floor(value + 0.5)
end

local function clamp(value, limit)
    return math.max(-limit, math.min(limit, value))
end

-- Mean direction away from the ground along the sensor's own axes.
local function read_sensor(count)
    local x, y, z, good = 0, 0, 0, 0
    for _ = 1, count do
        if solaros.should_exit() then break end
        local ok, sample = pcall(imu.sample)
        local a = ok and sample.acceleration_m_s2
        if a then
            x, y, z, good = x + a.x, y + a.y, z + a.z, good + 1
        end
    end
    local length = math.sqrt(x * x + y * y + z * z)
    if good == 0 or length == 0 then return nil end
    return {x / length, y / length, z / length}
end

local axes

local function along(v, axis)
    return axis < 0 and -v[-axis] or v[axis]
end

-- The same direction as seen on the unrotated screen.
local function measure(count)
    local v = read_sensor(count)
    return v and {right = along(v, axes.right), up = along(v, axes.up)}
end

-- The same direction seen on a screen turned by `quarter` quarter turns.
local function seen_from(quarter, right, up)
    for _ = 1, quarter do right, up = -up, right end
    return right, up
end

local function slope(component)
    return math.deg(math.asin(clamp(component, 1)))
end

local flat, quarter = true, 0

local function update_position(v)
    local in_plane = math.sqrt(v.right * v.right + v.up * v.up)
    if in_plane < 0.4 then
        flat = true
    elseif in_plane > 0.6 then
        flat = false
    end
    if flat then return end
    local _, up = seen_from(quarter, v.right, v.up)
    if up < 0.5 * in_plane then     -- more than 60 degrees away
        for candidate = 0, 3 do
            local _, other = seen_from(candidate, v.right, v.up)
            if other > up then quarter, up = candidate, other end
        end
    end
end

-- Calibration ---------------------------------------------------------------

local correction = {}

local function load_corrections()
    local ok, data = pcall(solaros.storage.read_file, CAL_PATH)
    if not ok then return end
    for key, value in data:gmatch("(%w+)=(%S+)") do
        correction[key] = tonumber(value)
    end
    local up, right = correction.up, correction.right
    correction.up, correction.right = nil, nil
    if not axes and math.tointeger(up) and math.tointeger(right) then
        axes = {up = math.tointeger(up), right = math.tointeger(right)}
    end
end

local function save_corrections()
    local lines = {}
    if not BOARD_AXES[solaros.board.info().id] then
        lines[1] = string.format("up=%d\nright=%d\n", axes.up, axes.right)
    end
    for key, value in pairs(correction) do
        lines[#lines + 1] = string.format("%s=%.4f\n", key, value)
    end
    return pcall(solaros.storage.write_file, CAL_PATH, table.concat(lines))
end

local function position_name()
    return flat and "flat" or "edge" .. quarter
end

-- Uncorrected slopes in degrees. Flat ones refer to the unrotated screen.
local function raw_slopes(v)
    if flat then return slope(v.right), slope(v.up) end
    return slope((seen_from(quarter, v.right, v.up))), 0
end

local function corrected_slopes(v)
    local a, b = raw_slopes(v)
    if flat then
        return seen_from(quarter, a - (correction.flatx or 0),
                         b - (correction.flaty or 0))
    end
    return a - (correction[position_name()] or 0), 0
end

local function calibrated()
    return correction[flat and "flatx" or position_name()] ~= nil
end

-- Screens -------------------------------------------------------------------

local function begin_screen()
    face(quarter)
    gfx.clear(gfx.WHITE)
    gfx.color(gfx.BLACK)
end

local function message(...)
    begin_screen()
    local lines = {...}
    local size = math.min(W, H) // 80
    for _, line in ipairs(lines) do
        size = math.min(size, W // (#line * 6))
    end
    local y = (H - #lines * 11 * size) // 2
    for _, line in ipairs(lines) do
        centered(W // 2, y, line, size)
        y = y + 11 * size
    end
    gfx.present()
end

local function draw_edge(degrees)
    local unit = math.min(W, H) // 120
    local middle = W // 2
    local level = degrees == 0
    local magnitude = math.abs(degrees)

    centered(middle, 8 * unit, string.format("%.1f*", magnitude), 3 * unit)
    centered(middle, 36 * unit,
             round(math.tan(math.rad(magnitude)) * 1000) .. " MM/M", unit)

    local h = 28 * unit
    local x, y = 6 * unit, (H + 48 * unit) // 2 - h // 2
    local w = W - 2 * x
    local radius = h // 2 - 3 * unit
    if level then
        fill(x, y, w, h)
        gfx.color(gfx.WHITE)
    else
        frame(x, y, w, h, unit)
    end
    local travel = w // 2 - radius - 2 * unit
    circle(middle + round(clamp(degrees / FULL_SCALE, 1) * travel),
           y + h // 2, radius)
    for _, side in ipairs({-1, 1}) do
        fill(middle + side * (radius + 2 * unit) - unit // 2, y, unit, h)
    end
    gfx.color(gfx.BLACK)
    centered(middle, y - 10 * unit, level and "LEVEL" or
             degrees > 0 and "RIGHT SIDE HIGH" or "LEFT SIDE HIGH", unit)
end

local function draw_flat(x_degrees, y_degrees)
    local unit = math.min(W, H) // 120
    local level = x_degrees == 0 and y_degrees == 0
    local radius = 44 * unit
    local cx, cy, tx, ty
    if W > H then
        cx, cy = radius + 6 * unit, (H - 12 * unit) // 2
        tx, ty = (cx + radius + W) // 2, cy - 26 * unit
    else
        cx, cy = W // 2, radius + 6 * unit
        tx, ty = cx, cy + radius + 8 * unit
    end
    local bubble = 9 * unit
    if level then
        circle(cx, cy, radius)
        gfx.color(gfx.WHITE)
    else
        circle(cx, cy, radius, true)
        circle(cx, cy, radius - 1, true)
    end
    circle(cx, cy, bubble + 2 * unit, true)
    -- The bubble rises to the high side and stays inside the ring.
    local bx, by = x_degrees / FULL_SCALE, y_degrees / FULL_SCALE
    local distance = math.sqrt(bx * bx + by * by)
    if distance > 1 then bx, by = bx / distance, by / distance end
    local travel = radius - bubble - 2 * unit
    circle(cx + round(bx * travel), cy - round(by * travel), bubble)
    gfx.color(gfx.BLACK)
    centered(tx, ty, string.format("X %.1f*", x_degrees), 3 * unit // 2)
    centered(tx, ty + 16 * unit, string.format("Y %.1f*", y_degrees), 3 * unit // 2)
    if level then centered(tx, ty + 34 * unit, "LEVEL", unit) end
end

local function draw(a, b)
    begin_screen()
    if flat then draw_flat(a, b) else draw_edge(a) end
    local size = math.min(W, H) // 120
    centered(W // 2, H - 9 * size,
             calibrated() and "CALIBRATED" or "CALIBRATE: PRESS UP", size)
    gfx.present()
end

-- Main loop -----------------------------------------------------------------

local function pause(...)
    message(...)
    solaros.time.sleep_ms(2000)
end

local function is_confirm(key)
    return key == gfx.KEY_UP or key == 10 or key == 13
end

local function hold_still()
    message("HOLD STILL")
    solaros.time.sleep_ms(SETTLE_MS)
    while gfx.getch(0) do end
end

-- True once Up or Enter is pressed, false when the user wants out.
local function wait_for_up()
    while not solaros.should_exit() do
        local key = gfx.getch(100)
        if is_confirm(key) then return true end
        if key == gfx.KEY_DOWN or key == gfx.KEY_ESCAPE or key == KEY_Q then
            return false
        end
    end
    return false
end

-- The sensor axis closest to vertical, or nil when none is close.
local function vertical_axis()
    if not wait_for_up() then return nil, true end
    hold_still()
    local v = read_sensor(CAL_SAMPLES)
    for axis = 1, v and 3 or 0 do
        if math.abs(v[axis]) > 0.85 then return v[axis] < 0 and -axis or axis end
    end
end

-- How the sensor is mounted differs between boards. Two positions tell: the
-- axis that points up while the screen stands upright, and the one that comes
-- out of the screen. The third follows from those. False when the user quits.
local function learn_axes()
    while true do
        message("SETUP 1 OF 2", "STAND IT UP", "TEXT UPRIGHT", "THEN PRESS UP")
        local up, quit = vertical_axis()
        if quit then return false end
        message("SETUP 2 OF 2", "LAY IT FLAT", "SCREEN UP", "THEN PRESS UP")
        local out
        out, quit = vertical_axis()
        if quit then return false end
        if up and out and math.abs(up) ~= math.abs(out) then
            -- right = up x out, in the sensor's right-handed axes
            local a, b = math.abs(up), math.abs(out)
            local right = (6 - a - b) * (up * out > 0 and 1 or -1)
            if b ~= a % 3 + 1 then right = -right end
            for _ = 1, canvas_quarter do right, up = up, -right end
            axes = {up = up, right = right}
            if not save_corrections() then pause("SETUP NOT SAVED") end
            return true
        end
        pause("TRY AGAIN")
    end
end

local function calibration_reading()
    hold_still()
    local v = measure(CAL_SAMPLES)
    if not v then return nil end
    update_position(v)
    local a, b = raw_slopes(v)
    return {name = position_name(), a = a, b = b}
end

local function calibrate()
    local first = calibration_reading()
    if not first then return pause("NO READING") end
    if flat then
        message("TURN IT AROUND", "ON THE SPOT", "THEN PRESS UP")
    else
        message("TURN IT AROUND", "SAME EDGE DOWN", "THEN PRESS UP")
    end
    if not wait_for_up() then return pause("CANCELLED") end
    local second = calibration_reading()
    if not second then return pause("NO READING") end
    if second.name ~= first.name then
        return pause("OTHER EDGE", "TRY AGAIN")
    end
    -- Turning the device flips the surface's slope but not the error.
    local a, b = (first.a + second.a) / 2, (first.b + second.b) / 2
    if math.abs(a) > MAX_CORRECTION or math.abs(b) > MAX_CORRECTION then
        return pause("TOO STEEP", "TRY AGAIN")
    end
    if flat then
        correction.flatx, correction.flaty = a, b
    else
        correction[first.name] = a
    end
    if save_corrections() then
        pause("CALIBRATED")
    else
        pause("CALIBRATED", "NOT SAVED")
    end
end

-- One decimal place, and only when the value has clearly moved on: every
-- change costs an e-paper update.
local function settle(shown, value)
    if shown and math.abs(value - shown) < 0.08 then return shown end
    value = round(value * 10) / 10
    return value == 0 and 0 or value    -- no negative zero
end

local function run()
    canvas_w, canvas_h = gfx.size()
    if math.min(canvas_w, canvas_h) < 120 then error("the display is too small") end
    axes = BOARD_AXES[solaros.board.info().id]
    -- Only known boards say which way round their default orientation is.
    local degrees = tonumber(arg and arg[1]) or
        (axes and canvas_w < canvas_h and 90 or 0)
    if degrees % 90 ~= 0 then error("display orientation must be 0, 90, 180 or 270") end
    canvas_quarter = degrees // 90 % 4
    quarter = canvas_quarter
    load_corrections()
    if not axes and not learn_axes() then return end

    local smooth, position, shown_a, shown_b
    while not solaros.should_exit() do
        local key = gfx.getch(0)
        if key == gfx.KEY_ESCAPE or key == KEY_Q then return end
        if is_confirm(key) then
            calibrate()
            smooth, position = nil, nil
        end

        local v = measure(SAMPLES)
        if v then
            -- Follow large movements at once and smooth out small ones.
            if smooth and math.abs(v.right - smooth.right) +
                          math.abs(v.up - smooth.up) < 0.02 then
                v.right = smooth.right + (v.right - smooth.right) * 0.4
                v.up = smooth.up + (v.up - smooth.up) * 0.4
            end
            smooth = v
            update_position(v)
            local now = position_name() .. quarter
            if now ~= position then shown_a, shown_b = nil, nil end
            local a, b = corrected_slopes(v)
            a, b = settle(shown_a, a), settle(shown_b, b)
            if a ~= shown_a or b ~= shown_b then
                position, shown_a, shown_b = now, a, b
                draw(a, b)
            end
        else
            pause("NO READING")
            position = nil
        end
        solaros.time.sleep_ms(50)
    end
end

gfx.begin()
local tick = solaros.tick_interval and solaros.tick_interval()
if tick then solaros.tick_interval(5) end
local ok, err = pcall(run)
if tick then solaros.tick_interval(0) end
gfx["end"]()
if not ok then error(err, 0) end
