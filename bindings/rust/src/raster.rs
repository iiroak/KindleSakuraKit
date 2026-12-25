// SPDX-License-Identifier: GPL-3.0-only
use crate::{status, Rect, Surface};
use std::ffi::{c_int, c_uint, c_void};
use std::io;

#[repr(C)]
struct Source {
    pixels: *const u8,
    size: usize,
    width: u32,
    height: u32,
    stride: u32,
}

extern "C" {
    fn sk_raster_fit(
        src: *const Source,
        crop: *const Rect,
        angle: c_int,
        width: u32,
        height: u32,
        out: *mut Rect,
    ) -> c_int;
    fn sk_raster_draw(
        s: *mut c_void,
        src: *const Source,
        crop: *const Rect,
        x: i32,
        y: i32,
        width: u32,
        height: u32,
        angle: c_int,
        flags: c_uint,
    ) -> c_int;
}

/// A borrowed image. Set stride to width for a tightly packed slice.
pub struct Gray8<'a> {
    pub pixels: &'a [u8],
    pub width: u32,
    pub height: u32,
    pub stride: u32,
}

#[derive(Clone, Copy, Default)]
pub struct Transform {
    pub crop: Option<Rect>,
    pub degrees: i32,
    pub bilinear: bool,
    pub dither: bool,
}

impl Gray8<'_> {
    fn source(&self) -> Source {
        Source {
            pixels: self.pixels.as_ptr(),
            size: self.pixels.len(),
            width: self.width,
            height: self.height,
            stride: self.stride,
        }
    }

    pub fn fit(&self, width: u32, height: u32, t: Transform) -> io::Result<Rect> {
        let mut out = Rect {
            x: 0,
            y: 0,
            width: 0,
            height: 0,
        };
        // All pointers refer to borrowed memory for this synchronous call.
        status(unsafe {
            sk_raster_fit(
                &self.source(),
                t.crop.as_ref().map_or(std::ptr::null(), |v| v),
                t.degrees,
                width,
                height,
                &mut out,
            )
        })?;
        Ok(out)
    }

    pub fn draw(
        &self,
        dst: &mut Surface,
        origin: (i32, i32),
        size: (u32, u32),
        t: Transform,
    ) -> io::Result<bool> {
        let flags = u32::from(t.bilinear) | (u32::from(t.dither) << 1);
        // Native code checks dimensions, source byte count and crop.
        status(unsafe {
            sk_raster_draw(
                dst.raw.as_ptr(),
                &self.source(),
                t.crop.as_ref().map_or(std::ptr::null(), |v| v),
                origin.0,
                origin.1,
                size.0,
                size.1,
                t.degrees,
                flags,
            )
        })
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn rotation_fit_and_buffer_validation() {
        let mut dst = Surface::new(2, 3, 6).unwrap();
        let src = Gray8 {
            pixels: &[1, 2, 3, 99, 4, 5, 6],
            width: 3,
            height: 2,
            stride: 4,
        };
        let t = Transform {
            degrees: 90,
            ..Transform::default()
        };
        assert_eq!(
            src.fit(4, 3, t).unwrap(),
            Rect {
                x: 1,
                y: 0,
                width: 2,
                height: 3
            }
        );
        assert!(src.draw(&mut dst, (0, 0), (2, 3), t).unwrap());
        assert_eq!(dst.pixels(), &[4, 1, 5, 2, 6, 3]);
        let short = Gray8 {
            pixels: &[0],
            ..src
        };
        assert!(short.draw(&mut dst, (0, 0), (2, 3), t).is_err());
    }
}
