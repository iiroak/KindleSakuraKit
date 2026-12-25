-- SPDX-License-Identifier: GPL-3.0-only
-- A synthetic manga page, rendered without KOReader or a graphics toolkit.
local kit = require("sakurakit")
local ffi = require("ffi")
local target = assert(arg[1], "usage: demo.lua OUTPUT.pgm")
local width, height = 600, 800
local surface = kit.new(width, height, 6)
local panel_w, panel_h = width - 52, 440
local panel = ffi.new("uint8_t[?]", panel_w * panel_h)
local pattern = {}

-- A rising sun behind two ridges. Reuse the same grayscale storage each turn.
local function landscape(page)
    local sun_y = 260 - 11 * page
    for x = 0, panel_w - 1 do
        local ridge = 262 + math.abs(x - 200) * 0.26 + 14 * math.sin(x / 25)
        local near = 350 + 35 * math.sin(x / 86)
        for y = 0, panel_h - 1 do
            local gray = 245
            if y >= near then gray = 24
            elseif y >= ridge then gray = 105
            elseif (x - 354)^2 + (y - sun_y)^2 <= 78^2 then gray = 55
            elseif y % 11 == 0 then gray = 220 end
            panel[y * panel_w + x] = gray
        end
    end
end

for page = 1, 13 do
    landscape(page)
    surface:fill(22, 22, panel_w + 8, panel_h + 8, 0)
    surface:blit(26, 26, panel_w, panel_h, panel)
    surface:fill(22, 486, 556, 238, 24)
    -- Two cropped details from the same panel using the source row stride.
    surface:blit(26, 490, 225, 230, panel, panel_w)
    surface:fill(254, 486, 12, 238, 255)
    surface:blit(270, 490, 304, 230, panel, panel_w)
    surface:fill(22, 760, 556, 9, 220)
    surface:fill(22, 760, math.floor(556 * page / 13), 9, 0)
    local status = surface:present(kit.PAGE, function(pixels, stride, area, mode)
        assert(stride == width)
        if mode == kit.CLEAN then
            assert(area.width == width and area.height == height)
            pattern[page] = "F"
        else
            assert(mode == kit.PAGE)
            pattern[page] = "P"
        end
        if page == 13 then
            local file = assert(io.open(target, "wb"))
            assert(file:write(("P5\n%d %d\n255\n"):format(width, height)))
            for y = 0, height - 1 do
                assert(file:write(ffi.string(pixels + y * stride, width)))
            end
            assert(file:close())
        end
        return true
    end)
    assert(status == kit.OK)
end
surface:close()
assert(table.concat(pattern) == "FPPPPPFPPPPPF")
print("LuaJIT", table.concat(pattern), target)
