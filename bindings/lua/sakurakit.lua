-- SPDX-License-Identifier: GPL-3.0-only
-- LuaJIT binding for include/sakurakit.h, ABI 1.
local ffi = require("ffi")
local jit = require("jit")

ffi.cdef[[
typedef struct sk_surface sk_surface;
typedef struct sk_rect { uint32_t x, y, width, height; } sk_rect;
typedef int (*sk_submit_fn)(void *, const uint8_t *, uint32_t, const sk_rect *, int);
uint32_t sk_abi_version(void);
sk_surface *sk_create(uint32_t, uint32_t, uint32_t);
void sk_destroy(sk_surface *);
uint32_t sk_width(const sk_surface *);
uint32_t sk_height(const sk_surface *);
int sk_fill(sk_surface *, int32_t, int32_t, uint32_t, uint32_t, uint8_t);
int sk_blit(sk_surface *, int32_t, int32_t, uint32_t, uint32_t,
            const uint8_t *, size_t, uint32_t);
int sk_present(sk_surface *, int, sk_submit_fn, void *);
]]

local C = ffi.load("sakurakit")
assert(C.sk_abi_version() == 1, "KindleSakuraKit requires ABI 1")

local kit = { UI = 0, PAGE = 1, CLEAN = 2, OK = 0, IDLE = 1 }
local Surface = {}
Surface.__index = Surface

local function integer(n, low, high)
    assert(type(n) == "number" and n >= low and n <= high and n % 1 == 0,
        "KindleSakuraKit expected an integer in range")
    return n
end

local function uint(n) return integer(n, 0, 4294967295) end
local function coord(n) return integer(n, -2147483648, 2147483647) end

local function handle(self)
    assert(not self._busy, "surface is submitting a frame")
    return assert(self._ptr, "surface is closed")
end

local function checked(code)
    if code < 0 then error("KindleSakuraKit status " .. code, 3) end
    return code
end

function kit.new(width, height, interval)
    local ptr = C.sk_create(uint(width), uint(height), uint(interval))
    assert(ptr ~= nil, "could not allocate KindleSakuraKit surface")
    return setmetatable({ _ptr = ffi.gc(ptr, C.sk_destroy) }, Surface)
end

function Surface:close()
    if self._ptr then
        C.sk_destroy(ffi.gc(handle(self), nil))
        self._ptr = nil
    end
end

function Surface:size()
    local ptr = handle(self)
    return C.sk_width(ptr), C.sk_height(ptr)
end

function Surface:fill(x, y, w, h, gray)
    return checked(C.sk_fill(handle(self), coord(x), coord(y), uint(w), uint(h),
        integer(gray, 0, 255)))
end

-- Accept only byte storage of known size, never a bare pointer.
local bytes = ffi.typeof("uint8_t[?]")
function Surface:blit(x, y, w, h, data, stride)
    local size
    if type(data) == "string" then
        size = #data
    else
        assert(ffi.istype(bytes, data), "expected a string or uint8_t[?] array")
        size = ffi.sizeof(data)
    end
    return checked(C.sk_blit(handle(self), coord(x), coord(y), uint(w), uint(h),
        data, size, uint(stride or w)))
end

-- submit(pixels, stride, area, mode) borrows pixels for this call only.
-- Return true to acknowledge. Errors or rejection leave the frame pending.
function Surface:present(intent, submit)
    local ptr = handle(self)
    integer(intent, kit.UI, kit.CLEAN)
    assert(type(submit) == "function", "expected a submit function")
    local failure
    local function deliver(pixels, stride, rect, mode)
        local area = { x = rect.x, y = rect.y, width = rect.width, height = rect.height }
        return submit(pixels, stride, area, mode)
    end
    local callback = ffi.cast("sk_submit_fn", function(_, pixels, stride, rect, mode)
        local ok, accepted = pcall(deliver, pixels, stride, rect, mode)
        if ok and accepted == true then return 0 end
        failure = not ok and accepted or "frame rejected"
        return -1
    end)
    self._busy = true
    local status = C.sk_present(ptr, intent, callback, nil)
    self._busy = false
    callback:free()
    if failure then error(failure, 2) end
    return checked(status)
end

-- A traced C call must never re-enter the Lua VM through an FFI callback.
jit.off(Surface.present, true)

return kit
