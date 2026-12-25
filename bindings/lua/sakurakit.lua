-- SPDX-License-Identifier: GPL-3.0-only
-- LuaJIT binding for sakurakit.h, sk_input.h, sk_raster.h and sk_panel.h, ABI 1.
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
int sk_fill_diff(sk_surface *, int32_t, int32_t, uint32_t, uint32_t, uint8_t);
int sk_blit(sk_surface *, int32_t, int32_t, uint32_t, uint32_t,
            const uint8_t *, size_t, uint32_t);
int sk_blit_diff(sk_surface *, int32_t, int32_t, uint32_t, uint32_t,
                 const uint8_t *, size_t, uint32_t);
int sk_reset(sk_surface *, uint8_t);
int sk_present(sk_surface *, int, sk_submit_fn, void *);

typedef struct sk_device_profile {
    const char *id;
    const char *name;
    uint32_t width, height, dpi, ram_mib, default_interval;
} sk_device_profile;
size_t sk_device_count(void);
const sk_device_profile *sk_device_at(size_t);
const sk_device_profile *sk_device_find(const char *);

typedef struct sk_budget sk_budget;
typedef struct sk_budget_stats {
    size_t limit, used, peak;
    uint64_t allocs, releases, denials;
} sk_budget_stats;
sk_budget *sk_budget_create(size_t);
void sk_budget_destroy(sk_budget *);
int sk_budget_reserve(sk_budget *, int, size_t);
int sk_budget_release(sk_budget *, int, size_t);
int sk_budget_stats_total(const sk_budget *, sk_budget_stats *);
int sk_budget_stats_module(const sk_budget *, int, sk_budget_stats *);

typedef struct sk_prefetch sk_prefetch;
sk_prefetch *sk_prefetch_create(size_t);
void sk_prefetch_destroy(sk_prefetch *);
uint64_t sk_prefetch_enqueue(sk_prefetch *, uint32_t, int);
int sk_prefetch_next(sk_prefetch *, uint64_t *, uint32_t *);
int sk_prefetch_cancel(sk_prefetch *, uint64_t);
void sk_prefetch_cancel_all(sk_prefetch *);
int sk_prefetch_is_cancelled(const sk_prefetch *, uint64_t);
void sk_prefetch_plan(sk_prefetch *, uint32_t, uint32_t, int);

typedef struct sk_power sk_power;
typedef struct sk_battery_info { uint8_t percent; int charging, present, critical; } sk_battery_info;
typedef struct sk_frontlight { uint8_t level, warmth; } sk_frontlight;
typedef struct sk_thermal_info { int32_t panel_millic, battery_millic; } sk_thermal_info;
sk_power *sk_power_create_sim(const void *);
sk_power *sk_power_create_sysfs(const char *, const void *);
void sk_power_destroy(sk_power *);
int sk_power_state(const sk_power *);
int sk_power_battery(const sk_power *, sk_battery_info *);
int sk_power_thermal(const sk_power *, sk_thermal_info *);
int sk_power_frontlight_get(const sk_power *, sk_frontlight *);
int sk_power_frontlight_set(sk_power *, sk_frontlight);
int sk_power_suspend(sk_power *);
int sk_power_resume(sk_power *);
int sk_power_recover(sk_power *);

typedef struct sk_grid {
    sk_rect viewport;
    uint32_t columns, row_height, count;
    uint64_t scroll;
} sk_grid;
int sk_grid_range(const sk_grid *, uint32_t *, uint32_t *);
int sk_grid_cell(const sk_grid *, uint32_t, sk_rect *);
int sk_grid_hit(const sk_grid *, int32_t, int32_t, uint32_t *);
int sk_progress(sk_surface *, sk_rect, uint32_t, uint32_t, uint32_t, uint8_t, uint8_t);

typedef int (*sk_ui_text_fn)(void *, sk_surface *, sk_rect, const char *, int, uint8_t);
typedef struct sk_theme {
    uint8_t bg, fg, muted, border, accent_bg, accent_fg;
    uint32_t border_px, padding_px, scale_percent;
    sk_ui_text_fn text_cb;
    void *text_user;
} sk_theme;
sk_theme sk_theme_light(void);
sk_theme sk_theme_high_contrast(void);
sk_theme sk_theme_dark(void);
int sk_ui_frame(sk_surface *, const sk_theme *, sk_rect, uint8_t, uint32_t);
int sk_ui_label(sk_surface *, const sk_theme *, sk_rect, const char *, int, uint8_t);
int sk_ui_button(sk_surface *, const sk_theme *, sk_rect, const char *, unsigned);
int sk_ui_slider_draw(sk_surface *, const sk_theme *, sk_rect, uint32_t, uint32_t, int);
int sk_ui_slider_hit(sk_rect, int32_t, int32_t, uint32_t, uint32_t *);
int sk_ui_dialog_draw(sk_surface *, const sk_theme *, sk_rect, const char *, const char *,
                      const char *, const char *, int);
int sk_ui_dialog_hit(sk_rect, int, int32_t, int32_t);
int sk_ui_keyboard_draw(sk_surface *, const sk_theme *, sk_rect, int, int);
int sk_ui_keyboard_hit(sk_rect, int, int32_t, int32_t, char *, int *);

typedef struct sk_gray8 {
    const uint8_t *pixels;
    size_t size;
    uint32_t width, height, stride;
} sk_gray8;
int sk_raster_fit(const sk_gray8 *, const sk_rect *, int, uint32_t, uint32_t, sk_rect *);
int sk_raster_draw(sk_surface *, const sk_gray8 *, const sk_rect *, int32_t, int32_t,
                   uint32_t, uint32_t, int, unsigned);

typedef struct sk_panel sk_panel;
sk_panel *sk_panel_create(uint32_t, uint32_t, uint32_t);
void sk_panel_destroy(sk_panel *);
int sk_panel_set_ghosting(sk_panel *, uint32_t);
int sk_panel_present(sk_panel *, sk_surface *, int);
const uint8_t *sk_panel_pixels(const sk_panel *);
int sk_panel_last(const sk_panel *, sk_rect *, int *);
int sk_panel_save(const sk_panel *, const char *);

typedef struct sk_input sk_input;
typedef struct sk_input_config { uint32_t slop_px, hold_ms, swipe_px, swipe_ms; } sk_input_config;
typedef struct sk_gesture {
    int type;
    int32_t x, y, dx, dy;
    uint32_t scale_milli;
} sk_gesture;
sk_input *sk_input_create(const sk_input_config *);
void sk_input_destroy(sk_input *);
int sk_input_feed(sk_input *, int, uint64_t, int32_t, int32_t, uint64_t, sk_gesture *);
uint32_t sk_input_timeout(const sk_input *, uint64_t);
]]

local C = ffi.load("sakurakit")
assert(C.sk_abi_version() == 1, "KindleSakuraKit requires ABI 1")

local kit = {
    UI = 0, PAGE = 1, CLEAN = 2, OK = 0, IDLE = 1,
    DOWN = 1, MOVE = 2, UP = 3, TICK = 4, CANCEL = 5,
    TAP = 1, HOLD = 2, PAN = 3, SWIPE = 4, PAN_END = 5,
    PINCH = 6, PINCH_END = 7, CANCELLED = 8,
    MOD_SURFACE = 0, MOD_IMAGE = 1, MOD_TEXT = 2, MOD_CACHE = 3, MOD_UI = 4, MOD_OTHER = 5,
    ALIGN_LEFT = 0, ALIGN_CENTER = 1, ALIGN_RIGHT = 2,
    UI_FOCUSED = 1, UI_PRESSED = 2, UI_DISABLED = 4, UI_CHECKED = 8,
    POWER_ACTIVE = 0, POWER_IDLE = 1, POWER_SUSPENDED = 2, POWER_FAULT = 3,
}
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

function Surface:fill_diff(x, y, w, h, gray)
    return checked(C.sk_fill_diff(handle(self), coord(x), coord(y), uint(w), uint(h),
        integer(gray, 0, 255)))
end

function Surface:reset(gray)
    return checked(C.sk_reset(handle(self), integer(gray, 0, 255)))
end

-- Accept only byte storage of known size, never a bare pointer.
local bytes = ffi.typeof("uint8_t[?]")
local function byte_count(data)
    if type(data) == "string" then return #data end
    assert(ffi.istype(bytes, data), "expected a string or uint8_t[?] array")
    return ffi.sizeof(data)
end

function Surface:blit(x, y, w, h, data, stride)
    return checked(C.sk_blit(handle(self), coord(x), coord(y), uint(w), uint(h),
        data, byte_count(data), uint(stride or w)))
end

function Surface:blit_diff(x, y, w, h, data, stride)
    return checked(C.sk_blit_diff(handle(self), coord(x), coord(y), uint(w), uint(h),
        data, byte_count(data), uint(stride or w)))
end

function Surface:progress(r, prev, value, total, fg, bg)
    local rect = ffi.new("sk_rect", uint(r.x), uint(r.y), uint(r.width), uint(r.height))
    return checked(C.sk_progress(handle(self), rect, uint(prev), uint(value), uint(total),
        integer(fg, 0, 255), integer(bg, 0, 255)))
end

-- Draw one image, centered by default. The caller clears margins as needed.
function Surface:draw_gray(data, w, h, options)
    local opt = options or {}
    local angle = integer(opt.degrees or 0, 0, 270)
    local flags = (opt.bilinear and 1 or 0) + (opt.dither and 2 or 0)
    local img = ffi.new("sk_gray8", data, byte_count(data), uint(w), uint(h), uint(opt.stride or w))
    local crop = opt.crop
    if crop then
        crop = ffi.new("sk_rect", uint(crop.x), uint(crop.y), uint(crop.width), uint(crop.height))
    end
    local dst = opt.dest
    if not dst then
        local sw, sh = self:size()
        dst = ffi.new("sk_rect")
        checked(C.sk_raster_fit(img, crop, angle, sw, sh, dst))
    end
    local status = C.sk_raster_draw(handle(self), img, crop, coord(dst.x), coord(dst.y),
        uint(dst.width), uint(dst.height), angle, flags)
    -- img.pixels is a borrowed pointer. Keep the original owner alive through the call.
    assert(data ~= nil)
    return checked(status)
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

local Panel = {}
Panel.__index = Panel
-- Keep the byte count and its corresponding native allocation inseparable.
local panels = setmetatable({}, { __mode = "k" })
local function panel_data(self)
    return assert(panels[self], "panel is closed")
end

function kit.panel(width, height, ghost)
    if ghost == nil then ghost = 0 end
    local ptr = C.sk_panel_create(uint(width), uint(height), integer(ghost, 0, 100))
    assert(ptr ~= nil, "could not allocate KindleSakuraKit panel")
    local panel = setmetatable({}, Panel)
    panels[panel] = { ptr = ffi.gc(ptr, C.sk_panel_destroy), size = width * height }
    return panel
end

function Panel:close()
    if panels[self] then
        C.sk_panel_destroy(ffi.gc(panels[self].ptr, nil))
        panels[self] = nil
    end
end

function Panel:set_ghosting(percent)
    return checked(C.sk_panel_set_ghosting(panel_data(self).ptr, integer(percent, 0, 100)))
end

function Panel:present(surface, intent)
    assert(getmetatable(surface) == Surface, "expected a surface")
    return checked(C.sk_panel_present(panel_data(self).ptr, handle(surface),
        integer(intent, kit.UI, kit.CLEAN)))
end

function Panel:pixels()
    local panel = panel_data(self)
    return ffi.string(C.sk_panel_pixels(panel.ptr), panel.size)
end

function Panel:last()
    local area, mode = ffi.new("sk_rect"), ffi.new("int[1]")
    if checked(C.sk_panel_last(panel_data(self).ptr, area, mode)) == kit.IDLE then return nil end
    return { mode = mode[0], area = { x = area.x, y = area.y, width = area.width, height = area.height } }
end

function Panel:save(path)
    assert(type(path) == "string" and not path:find("\0", 1, true), "expected a path without NUL")
    return checked(C.sk_panel_save(panel_data(self).ptr, path))
end

local Input = {}
Input.__index = Input

local function uint64(n)
    if type(n) == "cdata" and ffi.istype("uint64_t", n) then return n end
    return integer(n, 0, 9007199254740991)
end

function kit.input(config)
    local cfg
    if config ~= nil then
        assert(type(config) == "table", "expected an input configuration")
        cfg = ffi.new("sk_input_config", {uint(config.slop_px), uint(config.hold_ms),
            uint(config.swipe_px), uint(config.swipe_ms)})
    end
    local ptr = C.sk_input_create(cfg)
    assert(ptr ~= nil, "invalid input configuration or allocation failed")
    return setmetatable({ _ptr = ffi.gc(ptr, C.sk_input_destroy), _out = ffi.new("sk_gesture") }, Input)
end

function Input:close()
    if self._ptr then
        C.sk_input_destroy(ffi.gc(self._ptr, nil))
        self._ptr = nil
    end
end

function Input:timeout(ms)
    local timeout = C.sk_input_timeout(assert(self._ptr, "input is closed"), uint64(ms))
    if timeout ~= 4294967295 then return timeout end
    return nil
end

function Input:feed(action, id, x, y, ms)
    local g = self._out
    local status = checked(C.sk_input_feed(assert(self._ptr, "input is closed"),
        integer(action, kit.DOWN, kit.CANCEL), uint64(id), coord(x), coord(y), uint64(ms), g))
    if status == kit.IDLE then return nil end
    return { type = g.type, x = g.x, y = g.y, dx = g.dx, dy = g.dy, scale_milli = g.scale_milli }
end

function Input:tick(ms)
    return self:feed(kit.TICK, 0, 0, 0, ms)
end

function Input:cancel(ms)
    return self:feed(kit.CANCEL, 0, 0, 0, ms)
end

local function profile_to_table(p)
    if p == nil then return nil end
    return {
        id = ffi.string(p.id), name = ffi.string(p.name),
        width = p.width, height = p.height, dpi = p.dpi,
        ram_mib = p.ram_mib, default_interval = p.default_interval,
    }
end

function kit.device(id)
    assert(type(id) == "string", "expected a device id string")
    return profile_to_table(C.sk_device_find(id))
end

function kit.devices()
    local list = {}
    local n = tonumber(C.sk_device_count())
    for i = 0, n - 1 do list[i + 1] = profile_to_table(C.sk_device_at(i)) end
    return list
end

local Budget = {}
Budget.__index = Budget
function kit.budget(limit_bytes)
    local ptr = C.sk_budget_create(uint64(limit_bytes))
    assert(ptr ~= nil, "could not allocate budget")
    return setmetatable({ _ptr = ffi.gc(ptr, C.sk_budget_destroy) }, Budget)
end
function Budget:close()
    if self._ptr then C.sk_budget_destroy(ffi.gc(self._ptr, nil)); self._ptr = nil end
end
function Budget:reserve(mod_id, bytes)
    return checked(C.sk_budget_reserve(assert(self._ptr, "budget is closed"), integer(mod_id, 0, 5), uint64(bytes)))
end
function Budget:release(mod_id, bytes)
    return checked(C.sk_budget_release(assert(self._ptr, "budget is closed"), integer(mod_id, 0, 5), uint64(bytes)))
end
local function budget_stats_tbl(st)
    return { limit = tonumber(st.limit), used = tonumber(st.used), peak = tonumber(st.peak),
             allocs = tonumber(st.allocs), releases = tonumber(st.releases), denials = tonumber(st.denials) }
end
function Budget:stats_total()
    local st = ffi.new("sk_budget_stats")
    checked(C.sk_budget_stats_total(assert(self._ptr, "budget is closed"), st))
    return budget_stats_tbl(st)
end
function Budget:stats_module(mod_id)
    local st = ffi.new("sk_budget_stats")
    checked(C.sk_budget_stats_module(assert(self._ptr, "budget is closed"), integer(mod_id, 0, 5), st))
    return budget_stats_tbl(st)
end

local Prefetch = {}
Prefetch.__index = Prefetch
function kit.prefetch(capacity)
    local ptr = C.sk_prefetch_create(uint(capacity))
    assert(ptr ~= nil, "invalid prefetch capacity")
    return setmetatable({ _ptr = ffi.gc(ptr, C.sk_prefetch_destroy) }, Prefetch)
end
function Prefetch:close()
    if self._ptr then C.sk_prefetch_destroy(ffi.gc(self._ptr, nil)); self._ptr = nil end
end
function Prefetch:enqueue(page, priority)
    return C.sk_prefetch_enqueue(assert(self._ptr, "prefetch is closed"), uint(page), integer(priority, -2147483648, 2147483647))
end
function Prefetch:next()
    local id, page = ffi.new("uint64_t[1]"), ffi.new("uint32_t[1]")
    if checked(C.sk_prefetch_next(assert(self._ptr, "prefetch is closed"), id, page)) == kit.IDLE then return nil end
    return id[0], page[0]
end
function Prefetch:cancel(id)
    return checked(C.sk_prefetch_cancel(assert(self._ptr, "prefetch is closed"), uint64(id)))
end
function Prefetch:cancel_all()
    local ptr = assert(self._ptr, "prefetch is closed")
    C.sk_prefetch_cancel_all(ptr)
end
function Prefetch:is_cancelled(id)
    local ptr = assert(self._ptr, "prefetch is closed")
    return C.sk_prefetch_is_cancelled(ptr, uint64(id)) ~= 0
end
function Prefetch:plan(current, total, dir)
    local ptr = assert(self._ptr, "prefetch is closed")
    C.sk_prefetch_plan(ptr, uint(current), uint(total), integer(dir, -1, 1))
end

local Power = {}
Power.__index = Power
function kit.power_sim()
    local ptr = C.sk_power_create_sim(nil)
    assert(ptr ~= nil, "could not allocate simulated power")
    return setmetatable({ _ptr = ffi.gc(ptr, C.sk_power_destroy) }, Power)
end
function kit.power_sysfs(root)
    if root ~= nil then assert(type(root) == "string" and not root:find("\0", 1, true), "invalid sysfs root") end
    local ptr = C.sk_power_create_sysfs(root, nil)
    assert(ptr ~= nil, "no supported sysfs power nodes found")
    return setmetatable({ _ptr = ffi.gc(ptr, C.sk_power_destroy) }, Power)
end
function Power:close()
    if self._ptr then C.sk_power_destroy(ffi.gc(self._ptr, nil)); self._ptr = nil end
end
function Power:state()
    local ptr = assert(self._ptr, "power is closed")
    return C.sk_power_state(ptr)
end
function Power:battery()
    local b = ffi.new("sk_battery_info")
    checked(C.sk_power_battery(assert(self._ptr, "power is closed"), b))
    return { percent = b.percent, charging = b.charging ~= 0, present = b.present ~= 0, critical = b.critical ~= 0 }
end
function Power:thermal()
    local t = ffi.new("sk_thermal_info")
    checked(C.sk_power_thermal(assert(self._ptr, "power is closed"), t))
    return { panel_millic = t.panel_millic, battery_millic = t.battery_millic }
end
function Power:frontlight_get()
    local fl = ffi.new("sk_frontlight")
    checked(C.sk_power_frontlight_get(assert(self._ptr, "power is closed"), fl))
    return { level = fl.level, warmth = fl.warmth }
end
function Power:frontlight_set(level, warmth)
    local fl = ffi.new("sk_frontlight", integer(level, 0, 100), integer(warmth, 0, 100))
    return checked(C.sk_power_frontlight_set(assert(self._ptr, "power is closed"), fl))
end
function Power:suspend()
    local ptr = assert(self._ptr, "power is closed")
    return checked(C.sk_power_suspend(ptr))
end
function Power:resume()
    local ptr = assert(self._ptr, "power is closed")
    return checked(C.sk_power_resume(ptr))
end
function Power:recover()
    local ptr = assert(self._ptr, "power is closed")
    return checked(C.sk_power_recover(ptr))
end

local function make_grid(g)
    return ffi.new("sk_grid",
        ffi.new("sk_rect", uint(g.viewport.x), uint(g.viewport.y), uint(g.viewport.width), uint(g.viewport.height)),
        uint(g.columns), uint(g.row_height), uint(g.count), uint64(g.scroll or 0))
end
function kit.grid_range(g)
    local f, e = ffi.new("uint32_t[1]"), ffi.new("uint32_t[1]")
    checked(C.sk_grid_range(make_grid(g), f, e))
    return f[0], e[0]
end
function kit.grid_cell(g, index)
    local r = ffi.new("sk_rect")
    if checked(C.sk_grid_cell(make_grid(g), uint(index), r)) == kit.IDLE then return nil end
    return { x = r.x, y = r.y, width = r.width, height = r.height }
end
function kit.grid_hit(g, x, y)
    local idx = ffi.new("uint32_t[1]")
    if checked(C.sk_grid_hit(make_grid(g), coord(x), coord(y), idx)) == kit.IDLE then return nil end
    return idx[0]
end

local function make_rect(r)
    return ffi.new("sk_rect", uint(r.x), uint(r.y), uint(r.width), uint(r.height))
end
kit.ui = {
    theme_light = function() return C.sk_theme_light() end,
    theme_high_contrast = function() return C.sk_theme_high_contrast() end,
    theme_dark = function() return C.sk_theme_dark() end,
    frame = function(s, t, r, fill, border)
        return checked(C.sk_ui_frame(handle(s), t, make_rect(r), integer(fill, 0, 255), uint(border)))
    end,
    label = function(s, t, r, text, align, gray)
        return checked(C.sk_ui_label(handle(s), t, make_rect(r), text, integer(align, 0, 2), integer(gray, 0, 255)))
    end,
    button = function(s, t, r, text, state)
        return checked(C.sk_ui_button(handle(s), t, make_rect(r), text, uint(state or 0)))
    end,
    slider_draw = function(s, t, r, val, max, focused)
        return checked(C.sk_ui_slider_draw(handle(s), t, make_rect(r), uint(val), uint(max), focused and 1 or 0))
    end,
    slider_hit = function(r, x, y, max)
        local out = ffi.new("uint32_t[1]")
        if checked(C.sk_ui_slider_hit(make_rect(r), coord(x), coord(y), uint(max), out)) == kit.IDLE then return nil end
        return out[0]
    end,
    dialog_draw = function(s, t, r, title, body, primary, secondary, focused)
        return checked(C.sk_ui_dialog_draw(handle(s), t, make_rect(r), title, body, primary, secondary, integer(focused or 0, 0, 2)))
    end,
    dialog_hit = function(r, has_sec, x, y)
        return checked(C.sk_ui_dialog_hit(make_rect(r), has_sec and 1 or 0, coord(x), coord(y)))
    end,
    keyboard_draw = function(s, t, r, symbols, pressed)
        return checked(C.sk_ui_keyboard_draw(handle(s), t, make_rect(r), symbols and 1 or 0, integer(pressed or -1, -1, 64)))
    end,
    keyboard_hit = function(r, symbols, x, y)
        local ch, idx = ffi.new("char[1]"), ffi.new("int[1]")
        if checked(C.sk_ui_keyboard_hit(make_rect(r), symbols and 1 or 0, coord(x), coord(y), ch, idx)) == kit.IDLE then return nil end
        return string.char(ffi.cast("uint8_t", ch[0])), idx[0]
    end,
}

return kit
