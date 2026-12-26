// SPDX-License-Identifier: AGPL-3.0-only
//! Links libsmb2 (LGPL-2.1+, dynamically). Buildroot puts it in the target
//! sysroot, which the cross linker searches already; a desktop build can point
//! at a private install with POCKET_SMB2_LIB_DIR.
fn main() {
    println!("cargo:rerun-if-env-changed=POCKET_SMB2_LIB_DIR");
    if let Ok(dir) = std::env::var("POCKET_SMB2_LIB_DIR") {
        if !dir.is_empty() {
            println!("cargo:rustc-link-search=native={dir}");
            if std::env::var("CARGO_CFG_TARGET_OS").map(|o| o == "macos").unwrap_or(false) {
                println!("cargo:rustc-link-arg=-Wl,-rpath,{dir}");
            }
        }
    }
    println!("cargo:rustc-link-lib=dylib=smb2");
}
