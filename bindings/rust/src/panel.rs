// SPDX-License-Identifier: GPL-3.0-only
use crate::{status, surface_len, Mode, Rect, Surface};
use std::ffi::{c_char, c_int, c_void, CString};
use std::io;
use std::path::Path;
use std::ptr::NonNull;
use std::slice;

extern "C" {
    fn sk_panel_create(w: u32, h: u32, ghost_percent: u32) -> *mut c_void;
    fn sk_panel_destroy(panel: *mut c_void);
    fn sk_panel_set_ghosting(panel: *mut c_void, percent: u32) -> c_int;
    fn sk_panel_present(panel: *mut c_void, surface: *mut c_void, intent: c_int) -> c_int;
    fn sk_panel_pixels(panel: *const c_void) -> *const u8;
    fn sk_panel_last(panel: *const c_void, area: *mut Rect, mode: *mut c_int) -> c_int;
    fn sk_panel_save(panel: *const c_void, path: *const c_char) -> c_int;
}

/// The region and mode accepted by the simulated panel.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct Update {
    pub area: Rect,
    pub mode: Mode,
}

/// Headless display with an independent, tightly packed grayscale buffer.
pub struct Panel {
    raw: NonNull<c_void>,
    len: usize,
}

impl Panel {
    /// Non-clean updates retain this percentage (0..=100) of the previous shade.
    pub fn new(width: u32, height: u32, ghost_percent: u32) -> io::Result<Self> {
        let len = surface_len(width, height)?;
        if ghost_percent > 100 {
            return Err(io::ErrorKind::InvalidInput.into());
        }
        let raw = NonNull::new(unsafe { sk_panel_create(width, height, ghost_percent) })
            .ok_or(io::ErrorKind::OutOfMemory)?;
        Ok(Self { raw, len })
    }

    pub fn set_ghosting(&mut self, percent: u32) -> io::Result<()> {
        status(unsafe { sk_panel_set_ghosting(self.raw.as_ptr(), percent) })?;
        Ok(())
    }

    /// Submit pending changes. Returns false when nothing needed updating.
    pub fn present(&mut self, surface: &mut Surface, intent: Mode) -> io::Result<bool> {
        status(unsafe {
            sk_panel_present(self.raw.as_ptr(), surface.raw.as_ptr(), intent as c_int)
        })
    }

    /// Includes simulated residue. This borrow prevents mutation until released.
    pub fn pixels(&self) -> &[u8] {
        // Every live panel owns exactly width * height readable bytes.
        unsafe { slice::from_raw_parts(sk_panel_pixels(self.raw.as_ptr()), self.len) }
    }

    pub fn last(&self) -> io::Result<Option<Update>> {
        let mut area = Rect {
            x: 0,
            y: 0,
            width: 0,
            height: 0,
        };
        let mut mode = 0;
        if !status(unsafe { sk_panel_last(self.raw.as_ptr(), &mut area, &mut mode) })? {
            return Ok(None);
        }
        Ok(Some(Update {
            area,
            mode: Mode::from_native(mode)?,
        }))
    }

    /// Save exactly the visible pixels as a binary PGM file.
    pub fn save(&self, path: impl AsRef<Path>) -> io::Result<()> {
        let path = CString::new(path.as_ref().as_os_str().as_encoded_bytes())?;
        status(unsafe { sk_panel_save(self.raw.as_ptr(), path.as_ptr()) })?;
        Ok(())
    }
}

impl Drop for Panel {
    fn drop(&mut self) {
        unsafe { sk_panel_destroy(self.raw.as_ptr()) }
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn save_binary_pgm() -> io::Result<()> {
        use std::time::{SystemTime, UNIX_EPOCH};
        use std::{env, fs, process};
        let mut p = Panel::new(2, 1, 0)?;
        let mut s = Surface::new(2, 1, 0)?;
        s.fill(1, 0, 1, 1, 0)?;
        p.present(&mut s, Mode::Page)?;
        let nonce = SystemTime::now()
            .duration_since(UNIX_EPOCH)
            .unwrap()
            .as_nanos();
        let dir = env::temp_dir().join(format!("sakurakit-panel-{}-{nonce}", process::id()));
        fs::create_dir(&dir)?;
        let file = dir.join("visible.pgm");
        let result = p.save(&file).and_then(|_| fs::read(&file));
        fs::remove_dir_all(&dir)?;
        assert_eq!(result?, b"P5\n2 1\n255\n\xff\x00");
        Ok(())
    }

    #[test]
    fn panel_preserves_regions_and_cleans_residue() -> io::Result<()> {
        assert!(Panel::new(u32::MAX, 64, 0).is_err());
        assert!(Panel::new(1, 1, 101).is_err());
        let mut p = Panel::new(2, 1, 50)?;
        assert!(p.set_ghosting(101).is_err());
        assert!(p.present(&mut Surface::new(1, 2, 6)?, Mode::Page).is_err());
        assert_eq!(p.last()?, None);
        let mut s = Surface::new(2, 1, 6)?;
        s.fill(1, 0, 1, 1, 0)?;
        assert!(p.present(&mut s, Mode::Page)?);
        assert_eq!(p.last()?.unwrap().mode, Mode::Clean);
        s.fill(1, 0, 1, 1, 255)?;
        assert!(p.present(&mut s, Mode::Ui)?);
        assert!(!p.present(&mut s, Mode::Page)?);
        assert_eq!(p.pixels(), &[255, 128]);
        assert_eq!(s.pixels(), &[255, 255]);
        assert_eq!(
            p.last()?,
            Some(Update {
                area: Rect {
                    x: 1,
                    y: 0,
                    width: 1,
                    height: 1
                },
                mode: Mode::Ui,
            })
        );
        assert_eq!(
            p.save("bad\0name").unwrap_err().kind(),
            io::ErrorKind::InvalidInput
        );
        p.set_ghosting(0)?;
        assert!(p.present(&mut s, Mode::Clean)?);
        assert_eq!(p.pixels(), s.pixels());
        Ok(())
    }
}
