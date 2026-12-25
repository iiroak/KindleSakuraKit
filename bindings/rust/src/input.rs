// SPDX-License-Identifier: GPL-3.0-only
use crate::{check_abi, status};
use std::ffi::{c_int, c_void};
use std::io;
use std::ptr::NonNull;

/// Pixel thresholds and monotonic time limits for one input stream.
#[repr(C)]
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct InputConfig {
    pub slop_px: u32,
    pub hold_ms: u32,
    pub swipe_px: u32,
    pub swipe_ms: u32,
}

impl Default for InputConfig {
    fn default() -> Self {
        Self {
            slop_px: 12,
            hold_ms: 500,
            swipe_px: 64,
            swipe_ms: 450,
        }
    }
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Action {
    Down = 1,
    Move = 2,
    Up = 3,
    Tick = 4,
    Cancel = 5,
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum GestureKind {
    Tap,
    Hold,
    Pan,
    Swipe,
    PanEnd,
    Pinch,
    PinchEnd,
    Cancelled,
}

/// Coordinates in pixels, total displacement and pinch ratio (1000 = 1x).
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct Gesture {
    pub kind: GestureKind,
    pub x: i32,
    pub y: i32,
    pub dx: i32,
    pub dy: i32,
    pub scale_milli: u32,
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
    fn sk_input_create(config: *const InputConfig) -> *mut c_void;
    fn sk_input_destroy(input: *mut c_void);
    fn sk_input_feed(
        input: *mut c_void,
        action: c_int,
        id: u64,
        x: i32,
        y: i32,
        ms: u64,
        out: *mut NativeGesture,
    ) -> c_int;
    fn sk_input_timeout(input: *const c_void, ms: u64) -> u32;
}

/// Recognizer for one independent stream with up to two contacts.
pub struct Input(NonNull<c_void>);

impl Input {
    pub fn new() -> io::Result<Self> {
        Self::with_config(InputConfig::default())
    }

    pub fn with_config(config: InputConfig) -> io::Result<Self> {
        check_abi()?;
        if config.slop_px >= config.swipe_px
            || config.swipe_px > u16::MAX.into()
            || [config.hold_ms, config.swipe_ms]
                .iter()
                .any(|&n| n == 0 || n == u32::MAX)
        {
            return Err(io::ErrorKind::InvalidInput.into());
        }
        // sk_input_create copies the configuration before returning.
        let raw =
            NonNull::new(unsafe { sk_input_create(&config) }).ok_or(io::ErrorKind::OutOfMemory)?;
        Ok(Self(raw))
    }

    pub(crate) fn raw_ptr(&mut self) -> *mut c_void {
        self.0.as_ptr()
    }

    /// Number of milliseconds until tick, or None to wait for an external event.
    pub fn timeout(&self, ms: u64) -> Option<u32> {
        let delay = unsafe { sk_input_timeout(self.0.as_ptr(), ms) };
        (delay != u32::MAX).then_some(delay)
    }

    pub fn tick(&mut self, ms: u64) -> io::Result<Option<Gesture>> {
        self.feed(Action::Tick, 0, 0, 0, ms)
    }

    pub fn cancel(&mut self, ms: u64) -> io::Result<Option<Gesture>> {
        self.feed(Action::Cancel, 0, 0, 0, ms)
    }

    /// Feed a contact in screen coordinates, with a monotonic timestamp in ms.
    pub fn feed(
        &mut self,
        action: Action,
        id: u64,
        x: i32,
        y: i32,
        ms: u64,
    ) -> io::Result<Option<Gesture>> {
        let mut out = NativeGesture::default();
        if !status(unsafe {
            sk_input_feed(self.0.as_ptr(), action as c_int, id, x, y, ms, &mut out)
        })? {
            return Ok(None);
        }
        // Never interpret an unvalidated C integer as a Rust enum.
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
        Ok(Some(Gesture {
            kind,
            x: out.x,
            y: out.y,
            dx: out.dx,
            dy: out.dy,
            scale_milli: out.scale_milli,
        }))
    }
}

impl Drop for Input {
    fn drop(&mut self) {
        unsafe { sk_input_destroy(self.0.as_ptr()) }
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn timed_hold_and_error_recovery() -> io::Result<()> {
        assert!(Input::with_config(InputConfig {
            hold_ms: 0,
            ..Default::default()
        })
        .is_err());
        let mut input = Input::with_config(InputConfig {
            hold_ms: 77,
            ..Default::default()
        })?;
        assert_eq!(input.timeout(0), None);
        assert_eq!(input.feed(Action::Down, u64::MAX, 10, 20, 50)?, None);
        assert_eq!(input.timeout(70), Some(57));
        assert!(input.feed(Action::Move, u64::MAX, 10, 20, 49).is_err());
        assert_eq!(input.tick(126)?, None);
        assert_eq!(input.tick(127)?.unwrap().kind, GestureKind::Hold);
        assert_eq!(input.timeout(127), None);
        assert_eq!(input.feed(Action::Up, u64::MAX, 10, 20, 130)?, None);
        Ok(())
    }

    #[test]
    fn pinch_cancel_and_swipe() -> io::Result<()> {
        let mut input = Input::new()?;
        assert!(input.feed(Action::Down, 1, -1, 0, 0).is_err());
        input.feed(Action::Down, 1, 0, 0, 0)?;
        let start = input.feed(Action::Down, 2, 10, 0, 1)?.unwrap();
        assert_eq!((start.kind, start.scale_milli), (GestureKind::Pinch, 1000));
        let g = input.feed(Action::Move, 2, 5, 0, 2)?.unwrap();
        assert_eq!((g.x, g.scale_milli), (2, 500));
        assert_eq!(input.cancel(3)?.unwrap().kind, GestureKind::Cancelled);
        assert_eq!(input.cancel(4)?, None);
        input.feed(Action::Down, 1, 130, 50, 5)?;
        let swipe = input.feed(Action::Up, 1, 20, 50, 35)?.unwrap();
        assert_eq!(
            (swipe.kind, swipe.dx, swipe.dy),
            (GestureKind::Swipe, -110, 0)
        );
        Ok(())
    }
}
