// SPDX-License-Identifier: GPL-3.0-only
use crate::status;
use std::ffi::{c_int, c_void};
use std::io;
use std::ptr::NonNull;

#[repr(C)]
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Module {
    Surface = 0,
    Image = 1,
    Text = 2,
    Cache = 3,
    Ui = 4,
    Other = 5,
}

#[repr(C)]
#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
pub struct BudgetStats {
    pub limit: usize,
    pub used: usize,
    pub peak: usize,
    pub allocs: u64,
    pub releases: u64,
    pub denials: u64,
}

extern "C" {
    fn sk_budget_create(limit: usize) -> *mut c_void;
    fn sk_budget_destroy(b: *mut c_void);
    fn sk_budget_reserve(b: *mut c_void, module_id: c_int, bytes: usize) -> c_int;
    fn sk_budget_release(b: *mut c_void, module_id: c_int, bytes: usize) -> c_int;
    fn sk_budget_stats_total(b: *const c_void, out: *mut BudgetStats) -> c_int;
    fn sk_budget_stats_module(b: *const c_void, module_id: c_int, out: *mut BudgetStats) -> c_int;
}

pub struct Budget(NonNull<c_void>);

impl Budget {
    pub fn new(limit_bytes: usize) -> io::Result<Self> {
        let raw = NonNull::new(unsafe { sk_budget_create(limit_bytes) })
            .ok_or(io::ErrorKind::OutOfMemory)?;
        Ok(Self(raw))
    }

    pub fn reserve(&mut self, module: Module, bytes: usize) -> io::Result<()> {
        status(unsafe { sk_budget_reserve(self.0.as_ptr(), module as c_int, bytes) })?;
        Ok(())
    }

    pub fn release(&mut self, module: Module, bytes: usize) -> io::Result<()> {
        status(unsafe { sk_budget_release(self.0.as_ptr(), module as c_int, bytes) })?;
        Ok(())
    }

    pub fn stats_total(&self) -> io::Result<BudgetStats> {
        let mut out = BudgetStats::default();
        status(unsafe { sk_budget_stats_total(self.0.as_ptr(), &mut out) })?;
        Ok(out)
    }

    pub fn stats_module(&self, module: Module) -> io::Result<BudgetStats> {
        let mut out = BudgetStats::default();
        status(unsafe { sk_budget_stats_module(self.0.as_ptr(), module as c_int, &mut out) })?;
        Ok(out)
    }
}

impl Drop for Budget {
    fn drop(&mut self) {
        unsafe { sk_budget_destroy(self.0.as_ptr()) }
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn budget_tracks_and_limits() -> io::Result<()> {
        let mut b = Budget::new(1000)?;
        b.reserve(Module::Surface, 600)?;
        assert_eq!(
            b.reserve(Module::Cache, 500).unwrap_err().kind(),
            io::ErrorKind::OutOfMemory
        );
        b.release(Module::Surface, 200)?;
        assert_eq!(b.stats_total()?.used, 400);
        assert_eq!(b.stats_module(Module::Surface)?.peak, 600);
        assert_eq!(b.stats_module(Module::Cache)?.denials, 1);
        Ok(())
    }
}
