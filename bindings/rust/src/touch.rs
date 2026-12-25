// SPDX-License-Identifier: GPL-3.0-only
use crate::input::{Gesture, GestureKind, Input};
use crate::status;
use std::ffi::{c_char, c_int, c_void, CString};
use std::io;
use std::ptr::NonNull;

#[repr(C)]
#[derive(Clone, Copy, Debug)]
pub struct TouchInfo {
    pub screen_w: u32,
    pub screen_h: u32,
    pub min_x: i32,
    pub max_x: i32,
    pub min_y: i32,
    pub max_y: i32,
    pub swap_xy: c_int,
    pub flip_x: c_int,
    pub flip_y: c_int,
    pub name: [c_char; 64],
    pub path: [c_char; 64],
}

impl Default for TouchInfo {
    fn default() -> Self {
        Self {
            screen_w: 0,
            screen_h: 0,
            min_x: 0,
            max_x: 0,
            min_y: 0,
            max_y: 0,
            swap_xy: 0,
            flip_x: 0,
            flip_y: 0,
            name: [0; 64],
            path: [0; 64],
        }
    }
}

#[derive(Default)]
#[repr(C)]
struct NativeGesture {
    kind: c_int,
    x: i32,
    y: i32,
    dx: i32,
    dy: i32,
    scale_milli: u32,
}

extern "C" {
    fn sk_touch_open(path: *const c_char, screen_w: u32, screen_h: u32) -> *mut c_void;
    fn sk_touch_create_virtual(info: *const TouchInfo) -> *mut c_void;
    fn sk_touch_close(t: *mut c_void);
    fn sk_touch_fd(t: *const c_void) -> c_int;
    fn sk_touch_info_get(t: *const c_void, out: *mut TouchInfo) -> c_int;
    fn sk_touch_set_transform(t: *mut c_void, swap_xy: c_int, flip_x: c_int, flip_y: c_int)
        -> c_int;
    fn sk_touch_feed_raw(
        t: *mut c_void,
        inp: *mut c_void,
        ev_type: u16,
        code: u16,
        value: i32,
        ms: u64,
        out: *mut NativeGesture,
    ) -> c_int;
    fn sk_touch_poll(
        t: *mut c_void,
        inp: *mut c_void,
        timeout_ms: u32,
        out: *mut NativeGesture,
    ) -> c_int;
}

fn convert_gesture(out: NativeGesture) -> io::Result<Gesture> {
    let kind = match out.kind {
        1 => GestureKind::Tap,
        2 => GestureKind::Hold,
        3 => GestureKind::Pan,
        4 => GestureKind::Swipe,
        5 => GestureKind::PanEnd,
        6 => GestureKind::Pinch,
        7 => GestureKind::PinchEnd,
        8 => GestureKind::Cancelled,
        _ => return Err(io::ErrorKind::InvalidData.into()),
    };
    Ok(Gesture {
        kind,
        x: out.x,
        y: out.y,
        dx: out.dx,
        dy: out.dy,
        scale_milli: out.scale_milli,
    })
}

pub struct Touch(NonNull<c_void>);

impl Touch {
    pub fn open(dev_path: Option<&str>, screen_w: u32, screen_h: u32) -> io::Result<Self> {
        let c_path = match dev_path {
            Some(s) => Some(CString::new(s)?),
            None => None,
        };
        let ptr = c_path.as_ref().map_or(std::ptr::null(), |s| s.as_ptr());
        let raw = NonNull::new(unsafe { sk_touch_open(ptr, screen_w, screen_h) })
            .ok_or(io::ErrorKind::NotFound)?;
        Ok(Self(raw))
    }

    pub fn virtual_device(info: &TouchInfo) -> io::Result<Self> {
        let raw = NonNull::new(unsafe { sk_touch_create_virtual(info) })
            .ok_or(io::ErrorKind::InvalidInput)?;
        Ok(Self(raw))
    }

    pub fn fd(&self) -> Option<c_int> {
        let fd = unsafe { sk_touch_fd(self.0.as_ptr()) };
        (fd >= 0).then_some(fd)
    }

    pub fn info(&self) -> io::Result<TouchInfo> {
        let mut out = TouchInfo::default();
        status(unsafe { sk_touch_info_get(self.0.as_ptr(), &mut out) })?;
        Ok(out)
    }

    pub fn set_transform(&mut self, swap_xy: bool, flip_x: bool, flip_y: bool) -> io::Result<()> {
        status(unsafe {
            sk_touch_set_transform(
                self.0.as_ptr(),
                c_int::from(swap_xy),
                c_int::from(flip_x),
                c_int::from(flip_y),
            )
        })?;
        Ok(())
    }

    pub fn feed_raw(
        &mut self,
        input: &mut Input,
        ev_type: u16,
        code: u16,
        value: i32,
        ms: u64,
    ) -> io::Result<Option<Gesture>> {
        let mut out = NativeGesture::default();
        if !status(unsafe {
            sk_touch_feed_raw(
                self.0.as_ptr(),
                input.raw_ptr(),
                ev_type,
                code,
                value,
                ms,
                &mut out,
            )
        })? {
            return Ok(None);
        }
        Ok(Some(convert_gesture(out)?))
    }

    pub fn poll(&mut self, input: &mut Input, timeout_ms: u32) -> io::Result<Option<Gesture>> {
        let mut out = NativeGesture::default();
        if !status(unsafe { sk_touch_poll(self.0.as_ptr(), input.raw_ptr(), timeout_ms, &mut out) })?
        {
            return Ok(None);
        }
        Ok(Some(convert_gesture(out)?))
    }
}

impl Drop for Touch {
    fn drop(&mut self) {
        unsafe { sk_touch_close(self.0.as_ptr()) }
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn virtual_mt_tap_and_transform() -> io::Result<()> {
        let info = TouchInfo {
            screen_w: 1272,
            screen_h: 1696,
            min_x: 0,
            max_x: 1271,
            min_y: 0,
            max_y: 1695,
            ..TouchInfo::default()
        };
        let mut t = Touch::virtual_device(&info)?;
        let mut inp = Input::new()?;
        assert_eq!(t.fd(), None);
        t.set_transform(false, true, true)?;
        assert_eq!(t.feed_raw(&mut inp, 0x03, 0x2f, 0, 10)?, None);
        assert_eq!(t.feed_raw(&mut inp, 0x03, 0x39, 1, 10)?, None);
        assert_eq!(t.feed_raw(&mut inp, 0x03, 0x35, 100, 10)?, None);
        assert_eq!(t.feed_raw(&mut inp, 0x03, 0x36, 200, 10)?, None);
        assert_eq!(t.feed_raw(&mut inp, 0x00, 0x00, 0, 10)?, None);
        assert_eq!(t.feed_raw(&mut inp, 0x03, 0x39, -1, 40)?, None);
        let g = t.feed_raw(&mut inp, 0x00, 0x00, 0, 40)?.unwrap();
        assert_eq!((g.kind, g.x, g.y), (GestureKind::Tap, 1171, 1495));
        Ok(())
    }
}
