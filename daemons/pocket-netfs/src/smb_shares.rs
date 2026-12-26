// SPDX-License-Identifier: AGPL-3.0-only
//! `shares`: lists the disk shares of an SMB server (srvsvc NetrShareEnum,
//! level 1, over IPC$) with the credentials typed in the add form. libsmb2
//! only has the async call for this, so it is driven with poll() here.
//! Printers, IPC$ and hidden / admin shares (name ending in '$') are left out.

use std::ffi::CStr;
use std::os::raw::{c_char, c_int, c_void};
use std::time::{Duration, Instant};

use crate::conf::Server;
use crate::out::cancelled;
use crate::remote::{NetErr, Res};
use crate::smb::Smb;

/// libsmb2-dcerpc.h struct dcerpc_utf16.
#[repr(C)]
struct Utf16 {
    max_count: u32,
    offset: u32,
    actual_count: u32,
    utf16: *mut c_void,
    utf8: *const c_char,
}

/// libsmb2-dcerpc-srvsvc.h: SHARE_INFO_1 and the containers around it.
#[repr(C)]
struct ShareInfo1 {
    netname: Utf16,
    kind: u32,
    remark: Utf16,
}

#[repr(C)]
struct Carray1 {
    max_count: u32,
    info: *mut ShareInfo1,
}

#[repr(C)]
struct Container1 {
    entries: u32,
    buffer: *mut Carray1,
}

#[repr(C)]
struct EnumUnion {
    level: u32,
    level1: Container1, // the union's members share this layout
}

#[repr(C)]
struct EnumStruct {
    level: u32,
    info: EnumUnion,
}

#[repr(C)]
struct EnumRep {
    status: u32,
    ses: EnumStruct,
    total_entries: u32,
    resume_handle: u32,
}

const SHARE_INFO_1: c_int = 1;
const SHARE_TYPE_DISKTREE: u32 = 0;
const SHARE_TYPE_HIDDEN: u32 = 0x8000_0000;

type Cb = extern "C" fn(*mut c_void, c_int, *mut c_void, *mut c_void);

extern "C" {
    fn smb2_share_enum_async(c: *mut c_void, level: c_int, cb: Cb, data: *mut c_void) -> c_int;
    fn smb2_get_fd(c: *mut c_void) -> c_int;
    fn smb2_which_events(c: *mut c_void) -> c_int;
    fn smb2_service(c: *mut c_void, revents: c_int) -> c_int;
    fn smb2_free_data(c: *mut c_void, p: *mut c_void);
}

#[derive(Default)]
struct Done {
    finished: bool,
    status: c_int,
    shares: Vec<(String, String)>,
}

unsafe fn text(u: &Utf16) -> String {
    if u.utf8.is_null() {
        String::new()
    } else {
        CStr::from_ptr(u.utf8).to_string_lossy().into_owned()
    }
}

extern "C" fn on_enum(ctx: *mut c_void, status: c_int, data: *mut c_void, me: *mut c_void) {
    // SAFETY: `me` is the Done owned by shares() below, alive until finished;
    // `data` is libsmb2's NetrShareEnum reply, freed here once.
    unsafe {
        let d = &mut *(me as *mut Done);
        d.finished = true;
        d.status = status;
        if data.is_null() {
            return;
        }
        let rep = &*(data as *const EnumRep);
        let c = &rep.ses.info.level1;
        if status == 0 && !c.buffer.is_null() && !(*c.buffer).info.is_null() {
            for i in 0..c.entries as usize {
                let s = &*(*c.buffer).info.add(i);
                let name = text(&s.netname);
                if s.kind & 3 != SHARE_TYPE_DISKTREE || s.kind & SHARE_TYPE_HIDDEN != 0 || name.ends_with('$') || name.is_empty() {
                    continue;
                }
                d.shares.push((name, text(&s.remark)));
            }
        }
        smb2_free_data(ctx, data);
    }
}

pub fn shares(host: &str, user: &str, password: &str) -> Res<Vec<(String, String)>> {
    let s = Server { proto: "smb".into(), host: host.into(), share: "IPC$".into(), user: user.into(), ..Default::default() };
    // Declared before the connection: dropping the context fails pending
    // calls through on_enum, which must still find `done` alive.
    let mut done = Box::<Done>::default();
    let smb = Smb::connect(&s, password)?;
    let ctx = smb.ctx();
    let me = &mut *done as *mut Done as *mut c_void;
    // SAFETY: ctx is connected; `done` outlives the context (see above).
    let rc = unsafe { smb2_share_enum_async(ctx, SHARE_INFO_1, on_enum, me) };
    if rc < 0 {
        return Err(smb.err(rc));
    }
    let deadline = Instant::now() + Duration::from_secs(15);
    while !done.finished {
        if cancelled() {
            return Err(NetErr::new("cancel", "cancelled"));
        }
        let now = Instant::now();
        if now >= deadline {
            return Err(NetErr::new("timeout", "no answer to the share list"));
        }
        let ms = (deadline - now).as_millis().min(1000) as c_int;
        let mut p = unsafe { libc::pollfd { fd: smb2_get_fd(ctx), events: smb2_which_events(ctx) as libc::c_short, revents: 0 } };
        // SAFETY: one valid pollfd.
        let n = unsafe { libc::poll(&mut p, 1, ms) };
        if n < 0 {
            continue; // EINTR: the cancel flag is checked above
        }
        if n > 0 && unsafe { smb2_service(ctx, p.revents as c_int) } < 0 {
            return Err(smb.err(-libc::EIO));
        }
    }
    if done.status != 0 {
        // A WERROR (5 = access denied) or a negative errno / NT status.
        let e = if done.status == 5 { NetErr::new("denied", "the server refused the share list") } else { smb.err(done.status) };
        return Err(e);
    }
    let mut v = std::mem::take(&mut done.shares);
    v.sort_by_key(|(n, _)| n.to_lowercase());
    drop(smb);
    Ok(v)
}

#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn layout() {
        // 64-bit libsmb2: dcerpc_utf16 is 32 bytes, SHARE_INFO_1 72, the reply 48.
        if std::mem::size_of::<usize>() == 8 {
            assert_eq!(std::mem::size_of::<Utf16>(), 32);
            assert_eq!(std::mem::size_of::<ShareInfo1>(), 72);
            assert_eq!(std::mem::size_of::<EnumRep>(), 48);
        }
    }
}
