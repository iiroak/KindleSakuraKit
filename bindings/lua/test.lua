-- SPDX-License-Identifier: GPL-3.0-only
local kit = require("sakurakit")
local ffi = require("ffi")
local function rejected(fn, ...)
    local ok = pcall(fn, ...)
    assert(not ok, "operation should have been rejected")
end

rejected(kit.new, 0, 5, 1)
rejected(kit.new, 4, 2^32 + 4, 1)
local s = kit.new(4, 3, 2)
local w, h = s:size()
assert(w == 4 and h == 3)
rejected(s.fill, s, 0, 0, 1, 1, 256)
rejected(s.blit, s, 0, 0, 2, 2, "abc")
rejected(s.blit, s, 0, 0, 1, 1, ffi.cast("uint8_t *", nil))
assert(s:blit(-1, 0, 2, 2, "ab_cd", 3) == kit.OK)
rejected(s.present, s, kit.PAGE, function() error("write failed") end)
rejected(s.present, s, kit.PAGE, function() return false end)
assert(s:present(kit.PAGE, function(data, stride, area, mode)
    assert(mode == kit.CLEAN and area.width == 4 and stride == 4)
    assert(data[0] == string.byte("b") and data[stride] == string.byte("d"))
    rejected(s.close, s)
    return true
end) == kit.OK)
assert(s:present(kit.PAGE, function() error("idle") end) == kit.IDLE)
local count = 0
local function submit(_, _, area, mode)
    assert(mode == kit.UI and area.x == 2 and area.width == 1)
    count = count + 1
    return true
end
-- More calls than LuaJIT's available FFI callback slots.
for i = 1, 2048 do
    s:fill(2, 1, 1, 1, i % 256)
    assert(s:present(kit.UI, submit) == kit.OK)
end
assert(count == 2048)
s:close()
s:close()
rejected(s.size, s)
print("LuaJIT binding tests passed")
