// SPDX-License-Identifier: GPL-3.0-only
use crate::status;
use std::ffi::{c_char, c_int, c_void, CString};
use std::io;
use std::ptr::NonNull;

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum PowerState {
    Active = 0,
    Idle = 1,
    Suspended = 2,
    Fault = 3,
}

#[repr(C)]
#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
pub struct BatteryInfo {
    pub percent: u8,
    pub charging: c_int,
    pub present: c_int,
    pub critical: c_int,
}

#[repr(C)]
#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
pub struct Frontlight {
    pub level: u8,
    pub warmth: u8,
}

#[repr(C)]
#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
pub struct ThermalInfo {
    pub panel_millic: i32,
    pub battery_millic: i32,
}

extern "C" {
    fn sk_power_create_sim(cbs: *const c_void) -> *mut c_void;
    fn sk_power_create_sysfs(root: *const c_char, cbs: *const c_void) -> *mut c_void;
    fn sk_power_destroy(p: *mut c_void);
    fn sk_power_state(p: *const c_void) -> c_int;
    fn sk_power_battery(p: *const c_void, out: *mut BatteryInfo) -> c_int;
    fn sk_power_thermal(p: *const c_void, out: *mut ThermalInfo) -> c_int;
    fn sk_power_frontlight_get(p: *const c_void, out: *mut Frontlight) -> c_int;
    fn sk_power_frontlight_set(p: *mut c_void, fl: Frontlight) -> c_int;
    fn sk_power_suspend(p: *mut c_void) -> c_int;
    fn sk_power_resume(p: *mut c_void) -> c_int;
    fn sk_power_recover(p: *mut c_void) -> c_int;
}

pub struct Power(NonNull<c_void>);

impl Power {
    pub fn simulated() -> io::Result<Self> {
        let raw = NonNull::new(unsafe { sk_power_create_sim(std::ptr::null()) })
            .ok_or(io::ErrorKind::OutOfMemory)?;
        Ok(Self(raw))
    }

    pub fn sysfs(root: Option<&str>) -> io::Result<Self> {
        let c_root = match root {
            Some(s) => Some(CString::new(s)?),
            None => None,
        };
        let ptr = c_root.as_ref().map_or(std::ptr::null(), |s| s.as_ptr());
        let raw = NonNull::new(unsafe { sk_power_create_sysfs(ptr, std::ptr::null()) })
            .ok_or(io::ErrorKind::NotFound)?;
        Ok(Self(raw))
    }

    pub fn state(&self) -> io::Result<PowerState> {
        match unsafe { sk_power_state(self.0.as_ptr()) } {
            0 => Ok(PowerState::Active),
            1 => Ok(PowerState::Idle),
            2 => Ok(PowerState::Suspended),
            3 => Ok(PowerState::Fault),
            _ => Err(io::ErrorKind::InvalidData.into()),
        }
    }

    pub fn battery(&self) -> io::Result<BatteryInfo> {
        let mut out = BatteryInfo::default();
        status(unsafe { sk_power_battery(self.0.as_ptr(), &mut out) })?;
        Ok(out)
    }

    pub fn thermal(&self) -> io::Result<ThermalInfo> {
        let mut out = ThermalInfo::default();
        status(unsafe { sk_power_thermal(self.0.as_ptr(), &mut out) })?;
        Ok(out)
    }

    pub fn frontlight(&self) -> io::Result<Frontlight> {
        let mut out = Frontlight::default();
        status(unsafe { sk_power_frontlight_get(self.0.as_ptr(), &mut out) })?;
        Ok(out)
    }

    pub fn set_frontlight(&mut self, fl: Frontlight) -> io::Result<bool> {
        status(unsafe { sk_power_frontlight_set(self.0.as_ptr(), fl) })
    }

    pub fn suspend(&mut self) -> io::Result<bool> {
        status(unsafe { sk_power_suspend(self.0.as_ptr()) })
    }

    pub fn resume(&mut self) -> io::Result<bool> {
        status(unsafe { sk_power_resume(self.0.as_ptr()) })
    }

    pub fn recover(&mut self) -> io::Result<bool> {
        status(unsafe { sk_power_recover(self.0.as_ptr()) })
    }
}

impl Drop for Power {
    fn drop(&mut self) {
        unsafe { sk_power_destroy(self.0.as_ptr()) }
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn suspend_and_restore_frontlight() -> io::Result<()> {
        let mut p = Power::simulated()?;
        assert_eq!(p.state()?, PowerState::Active);
        assert!(p.set_frontlight(Frontlight {
            level: 55,
            warmth: 30
        })?);
        assert!(p.suspend()?);
        assert_eq!(p.state()?, PowerState::Suspended);
        assert_eq!(p.frontlight()?.level, 0);
        assert!(p.resume()?);
        assert_eq!(
            p.frontlight()?,
            Frontlight {
                level: 55,
                warmth: 30
            }
        );
        Ok(())
    }
}
