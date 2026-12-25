// SPDX-License-Identifier: GPL-3.0-only
use std::ffi::{c_char, CStr, CString};

#[repr(C)]
struct NativeProfile {
    id: *const c_char,
    name: *const c_char,
    width: u32,
    height: u32,
    dpi: u32,
    ram_mib: u32,
    default_interval: u32,
}

extern "C" {
    fn sk_device_count() -> usize;
    fn sk_device_at(index: usize) -> *const NativeProfile;
    fn sk_device_find(id: *const c_char) -> *const NativeProfile;
}

#[derive(Clone, Debug, PartialEq, Eq)]
pub struct DeviceProfile {
    pub id: String,
    pub name: String,
    pub width: u32,
    pub height: u32,
    pub dpi: u32,
    pub ram_mib: u32,
    pub default_interval: u32,
}

fn convert(ptr: *const NativeProfile) -> Option<DeviceProfile> {
    if ptr.is_null() {
        return None;
    }
    let p = unsafe { &*ptr };
    let id = unsafe { CStr::from_ptr(p.id) }.to_str().ok()?.to_owned();
    let name = unsafe { CStr::from_ptr(p.name) }.to_str().ok()?.to_owned();
    Some(DeviceProfile {
        id,
        name,
        width: p.width,
        height: p.height,
        dpi: p.dpi,
        ram_mib: p.ram_mib,
        default_interval: p.default_interval,
    })
}

pub fn devices() -> Vec<DeviceProfile> {
    let n = unsafe { sk_device_count() };
    (0..n)
        .filter_map(|i| convert(unsafe { sk_device_at(i) }))
        .collect()
}

pub fn find_device(id: &str) -> Option<DeviceProfile> {
    let c = CString::new(id).ok()?;
    convert(unsafe { sk_device_find(c.as_ptr()) })
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn list_and_find() {
        assert_eq!(devices().len(), 5);
        let pw12 = find_device("pw12").unwrap();
        assert_eq!((pw12.width, pw12.height, pw12.dpi), (1272, 1696, 300));
        assert!(find_device("unknown").is_none());
    }
}
