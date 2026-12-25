// SPDX-License-Identifier: GPL-3.0-only
use std::{env, path::PathBuf};

fn main() {
    let root = PathBuf::from(env!("CARGO_MANIFEST_DIR"));
    let dir = env::var_os("SK_LIB_DIR").map_or_else(|| root.join("../../build"), PathBuf::from);
    println!("cargo:rerun-if-env-changed=SK_LIB_DIR");
    println!(
        "cargo:rerun-if-changed={}",
        dir.join("libsakurakit.a").display()
    );
    println!("cargo:rustc-link-search=native={}", dir.display());
    println!("cargo:rustc-link-lib=static=sakurakit");
}
