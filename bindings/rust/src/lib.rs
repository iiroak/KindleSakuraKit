// SPDX-License-Identifier: GPL-3.0-only
//! Grayscale surfaces, simulated displays and input gestures for KindleSakuraKit ABI 1. Build the C library first.
//! Set SK_LIB_DIR to the absolute directory containing libsakurakit.a if needed.
use std::ffi::{c_int, c_void};
use std::io;
use std::panic::{catch_unwind, resume_unwind, AssertUnwindSafe};
use std::ptr::NonNull;
use std::slice;

mod device;
mod input;
mod mem;
mod panel;
mod power;
mod prefetch;
mod raster;
mod touch;
pub use device::{DeviceProfile, devices, find_device};
pub use input::{Action, Gesture, GestureKind, Input, InputConfig};
pub use mem::{Budget, BudgetStats, Module};
pub use panel::{Panel, Update};
pub use power::{BatteryInfo, Frontlight, Power, PowerState, ThermalInfo};
pub use prefetch::Prefetch;
pub use raster::{Gray8, Transform};
pub use touch::{Touch, TouchInfo};

#[repr(C)]
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct Rect {
    pub x: u32,
    pub y: u32,
    pub width: u32,
    pub height: u32,
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Mode {
    Ui = 0,
    Page = 1,
    Clean = 2,
}

impl Mode {
    fn from_native(code: c_int) -> io::Result<Self> {
        match code {
            0 => Ok(Self::Ui),
            1 => Ok(Self::Page),
            2 => Ok(Self::Clean),
            _ => Err(io::ErrorKind::InvalidData.into()),
        }
    }
}

/// The entire surface, including pixels outside the region to refresh.
pub struct Frame<'a> {
    pub pixels: &'a [u8],
    pub stride: u32,
    pub area: Rect,
    pub mode: Mode,
}

type Submit = unsafe extern "C" fn(*mut c_void, *const u8, u32, *const Rect, c_int) -> c_int;
extern "C" {
    fn sk_abi_version() -> u32;
    fn sk_create(w: u32, h: u32, interval: u32) -> *mut c_void;
    fn sk_destroy(s: *mut c_void);
    fn sk_pixels(s: *const c_void) -> *const u8;
    fn sk_fill(s: *mut c_void, x: i32, y: i32, w: u32, h: u32, gray: u8) -> c_int;
    fn sk_fill_diff(s: *mut c_void, x: i32, y: i32, w: u32, h: u32, gray: u8) -> c_int;
    fn sk_reset(s: *mut c_void, gray: u8) -> c_int;
    fn sk_blit(
        s: *mut c_void,
        x: i32,
        y: i32,
        w: u32,
        h: u32,
        data: *const u8,
        len: usize,
        stride: u32,
    ) -> c_int;
    fn sk_blit_diff(
        s: *mut c_void,
        x: i32,
        y: i32,
        w: u32,
        h: u32,
        data: *const u8,
        len: usize,
        stride: u32,
    ) -> c_int;
    fn sk_present(s: *mut c_void, intent: c_int, submit: Submit, user: *mut c_void) -> c_int;
}

fn status(code: c_int) -> io::Result<bool> {
    match code {
        0 => Ok(true),
        1 => Ok(false),
        -1 => Err(io::ErrorKind::InvalidInput.into()),
        -3 => Err(io::ErrorKind::WouldBlock.into()),
        -4 => Err(io::ErrorKind::OutOfMemory.into()),
        _ => Err(io::Error::other("KindleSakuraKit submission failed")),
    }
}

struct Submission<F> {
    submit: F,
    len: usize,
    result: std::thread::Result<io::Result<()>>,
}

unsafe extern "C" fn send_frame<F: FnMut(Frame<'_>) -> io::Result<()>>(
    user: *mut c_void,
    pixels: *const u8,
    stride: u32,
    area: *const Rect,
    mode: c_int,
) -> c_int {
    // sk_present synchronously borrows the matching Submission<F> once.
    let state = unsafe { &mut *user.cast::<Submission<F>>() };
    state.result = catch_unwind(AssertUnwindSafe(|| {
        let mode = Mode::from_native(mode)?;
        // ABI 1 supplies a tightly packed buffer and a valid rect for this call.
        (state.submit)(Frame {
            pixels: unsafe { slice::from_raw_parts(pixels, state.len) },
            stride,
            area: unsafe { *area },
            mode,
        })
    }));
    if matches!(state.result, Ok(Ok(()))) {
        0
    } else {
        -1
    }
}

/// A unique handle. Drawing requires exclusive access to its pixel storage.
pub struct Surface {
    raw: NonNull<c_void>,
    len: usize,
}

fn check_abi() -> io::Result<()> {
    if unsafe { sk_abi_version() } != 1 {
        return Err(io::ErrorKind::Unsupported.into());
    }
    Ok(())
}

fn surface_len(width: u32, height: u32) -> io::Result<usize> {
    check_abi()?;
    let size = u64::from(width) * u64::from(height);
    if size == 0 || size > 16 * 1024 * 1024 {
        return Err(io::ErrorKind::InvalidInput.into());
    }
    Ok(size as usize)
}

impl Surface {
    pub fn new(width: u32, height: u32, interval: u32) -> io::Result<Self> {
        let len = surface_len(width, height)?;
        let raw = NonNull::new(unsafe { sk_create(width, height, interval) })
            .ok_or(io::ErrorKind::OutOfMemory)?;
        Ok(Self { raw, len })
    }

    pub fn pixels(&self) -> &[u8] {
        // The surface owns this memory for the entire borrow of self.
        unsafe { slice::from_raw_parts(sk_pixels(self.raw.as_ptr()), self.len) }
    }

    /// Returns false when the rectangle lies outside the visible area.
    pub fn fill(&mut self, x: i32, y: i32, w: u32, h: u32, gray: u8) -> io::Result<bool> {
        status(unsafe { sk_fill(self.raw.as_ptr(), x, y, w, h, gray) })
    }

    /// Returns false when no visible pixel changed.
    pub fn fill_diff(&mut self, x: i32, y: i32, w: u32, h: u32, gray: u8) -> io::Result<bool> {
        status(unsafe { sk_fill_diff(self.raw.as_ptr(), x, y, w, h, gray) })
    }

    /// Reuse the surface buffer without reallocating.
    pub fn reset(&mut self, gray: u8) -> io::Result<()> {
        status(unsafe { sk_reset(self.raw.as_ptr(), gray) })?;
        Ok(())
    }

    pub fn blit(
        &mut self,
        x: i32,
        y: i32,
        w: u32,
        h: u32,
        data: &[u8],
        stride: u32,
    ) -> io::Result<bool> {
        status(unsafe {
            sk_blit(
                self.raw.as_ptr(),
                x,
                y,
                w,
                h,
                data.as_ptr(),
                data.len(),
                stride,
            )
        })
    }

    pub fn blit_diff(
        &mut self,
        x: i32,
        y: i32,
        w: u32,
        h: u32,
        data: &[u8],
        stride: u32,
    ) -> io::Result<bool> {
        status(unsafe {
            sk_blit_diff(
                self.raw.as_ptr(),
                x,
                y,
                w,
                h,
                data.as_ptr(),
                data.len(),
                stride,
            )
        })
    }

    /// Returns false when idle. A failed submission stays pending for retry.
    pub fn present<F>(&mut self, intent: Mode, submit: F) -> io::Result<bool>
    where
        F: FnMut(Frame<'_>) -> io::Result<()>,
    {
        let mut state = Submission {
            submit,
            len: self.len,
            result: Ok(Ok(())),
        };
        let user = std::ptr::addr_of_mut!(state).cast();
        let code = unsafe { sk_present(self.raw.as_ptr(), intent as c_int, send_frame::<F>, user) };
        // Propagate a panic only after control has returned from C.
        match state.result {
            Ok(result) => result?,
            Err(payload) => resume_unwind(payload),
        }
        status(code)
    }
}

impl Drop for Surface {
    fn drop(&mut self) {
        unsafe { sk_destroy(self.raw.as_ptr()) }
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn bounds_and_padding() {
        assert!(Surface::new(u32::MAX, u32::MAX, 0).is_err());
        let mut s = Surface::new(2, 2, 6).unwrap();
        assert!(s.blit(0, 0, 2, 2, &[0; 3], 2).is_err());
        s.blit(0, 0, 2, 2, &[1, 2, 0, 3, 4], 3).unwrap();
        assert_eq!(s.pixels(), [1, 2, 3, 4]);
        assert!(!s.fill(-3, 0, 2, 2, 0).unwrap());
    }

    #[test]
    fn retry_after_error_or_panic() {
        let mut s = Surface::new(8, 8, 6).unwrap();
        s.fill(1, 1, 3, 3, 0).unwrap();
        let err = s.present(Mode::Page, |_| Err(io::ErrorKind::BrokenPipe.into()));
        assert_eq!(err.unwrap_err().kind(), io::ErrorKind::BrokenPipe);
        let panic = catch_unwind(AssertUnwindSafe(|| {
            s.present(Mode::Page, |_| panic!("backend panicked"))
        }));
        assert!(panic.is_err());
        assert!(s
            .present(Mode::Page, |f| {
                assert_eq!(f.mode, Mode::Clean);
                assert_eq!(f.area.width, 8);
                assert_eq!(f.pixels[9], 0);
                Ok(())
            })
            .unwrap());
        assert!(!s.present(Mode::Page, |_| unreachable!()).unwrap());
    }
}
