// SPDX-License-Identifier: GPL-3.0-only
use crate::status;
use std::ffi::{c_int, c_void};
use std::io;
use std::ptr::NonNull;

extern "C" {
    fn sk_prefetch_create(capacity: usize) -> *mut c_void;
    fn sk_prefetch_destroy(pf: *mut c_void);
    fn sk_prefetch_enqueue(pf: *mut c_void, page: u32, priority: c_int) -> u64;
    fn sk_prefetch_next(pf: *mut c_void, job_id: *mut u64, page: *mut u32) -> c_int;
    fn sk_prefetch_cancel(pf: *mut c_void, job_id: u64) -> c_int;
    fn sk_prefetch_cancel_all(pf: *mut c_void);
    fn sk_prefetch_is_cancelled(pf: *const c_void, job_id: u64) -> c_int;
    fn sk_prefetch_plan(pf: *mut c_void, current_page: u32, total_pages: u32, direction: c_int);
}

pub struct Prefetch(NonNull<c_void>);

impl Prefetch {
    pub fn new(capacity: usize) -> io::Result<Self> {
        let raw = NonNull::new(unsafe { sk_prefetch_create(capacity) })
            .ok_or(io::ErrorKind::InvalidInput)?;
        Ok(Self(raw))
    }

    pub fn enqueue(&mut self, page: u32, priority: i32) -> Option<u64> {
        let id = unsafe { sk_prefetch_enqueue(self.0.as_ptr(), page, priority as c_int) };
        (id != 0).then_some(id)
    }

    pub fn next(&mut self) -> io::Result<Option<(u64, u32)>> {
        let mut id = 0u64;
        let mut page = 0u32;
        if !status(unsafe { sk_prefetch_next(self.0.as_ptr(), &mut id, &mut page) })? {
            return Ok(None);
        }
        Ok(Some((id, page)))
    }

    pub fn cancel(&mut self, job_id: u64) -> io::Result<bool> {
        status(unsafe { sk_prefetch_cancel(self.0.as_ptr(), job_id) })
    }

    pub fn cancel_all(&mut self) {
        unsafe { sk_prefetch_cancel_all(self.0.as_ptr()) }
    }

    pub fn is_cancelled(&self, job_id: u64) -> bool {
        unsafe { sk_prefetch_is_cancelled(self.0.as_ptr(), job_id) != 0 }
    }

    pub fn plan(&mut self, current_page: u32, total_pages: u32, direction: i32) {
        unsafe { sk_prefetch_plan(self.0.as_ptr(), current_page, total_pages, direction) }
    }
}

impl Drop for Prefetch {
    fn drop(&mut self) {
        unsafe { sk_prefetch_destroy(self.0.as_ptr()) }
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn plan_and_cancel() -> io::Result<()> {
        let mut pf = Prefetch::new(4)?;
        let old = pf.enqueue(1, 1).unwrap();
        assert!(!pf.is_cancelled(old));
        pf.plan(5, 10, 1);
        assert!(pf.is_cancelled(old));
        assert_eq!(pf.next()?.unwrap().1, 6);
        assert_eq!(pf.next()?.unwrap().1, 7);
        assert_eq!(pf.next()?.unwrap().1, 4);
        assert_eq!(pf.next()?, None);
        Ok(())
    }
}
