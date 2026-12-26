// SPDX-License-Identifier: AGPL-3.0-only
//! pocket-netfs: one-shot SMB / FTP client for Files -> network
//! (docs/ux/02-content-and-utility-apps.md §3.4). Never a daemon: the UI
//! starts one subcommand per user action and reads tab-separated lines from
//! stdout (see out.rs, xfer.rs, serve.rs). Nothing runs in the background.
//!
//!   save                      stdin: id= proto= name= host= share= user= password= keep_password=1
//!                             -> ok <id>
//!   forget <id>               -> ok
//!   ls <id> <path>            -> e <d|f> <size> <mtime> <name> ... ok <count>
//!                             (smb without a share: "/" lists the shares, "/<share>/..." is inside one)
//!   test <id>                 -> ok <count>
//!   test                      stdin: proto= host= share= user= password= (or id= keep_password=1)
//!                             -> ok <count>  (the form's values, nothing saved; check.rs)
//!   get <id> <remote dir> <card dir> [--dry-run] [--policy p] -- <names...>
//!   put <id> <card dir> <remote dir> [--dry-run] [--policy p] -- <names...>
//!   serve <id> <path>         -> url <http://127.0.0.1:port/...> (see serve.rs)
//!   discover [--secs n]       -> srv <proto> <ipv4> <port> <name> <kind> ... ok <count>
//!                             (only on request; discover.rs)
//!   shares                    stdin: host= user= password= (or id= keep_password=1)
//!                             -> s <name> <comment> ... ok <count>
//!
//! Errors: `err <code> <message>`, codes: auth nopass noshare notfound denied
//! refused timeout unreachable lost nospace exists proto io noserver cancel.
//! Exit: 0 ok, 1 usage, 3 failed, 7 not enough space, 130 cancelled.
//! The saved list: $POCKET_NETFS_CONF (conf.rs); passwords: secret.rs.

mod check;
mod conf;
mod discover;
mod ftp;
mod mdns;
mod netbios;
mod out;
mod remote;
mod secret;
mod serve;
mod smb;
mod smb_root;
mod smb_shares;
mod xfer;

use out::emit;
use remote::{clean, NetErr};

fn usage() -> i32 {
    eprintln!("usage: pocket-netfs save | forget <id> | ls <id> <path> | test [<id>] | get|put <id> <from> <to> [--dry-run] [--policy p] -- <names...> | serve <id> <path> | discover [--secs n] | shares");
    1
}

fn open(id: &str) -> Result<(conf::Server, String), NetErr> {
    let s = conf::find(id)?;
    let pw = secret::open(&s.secret)?;
    Ok((s, pw))
}

fn shares() -> i32 {
    let kv = check::Kv::read();
    let host = kv.get("host").trim().to_string();
    if host.is_empty() {
        return xfer::fatal(&NetErr::new("proto", "no address"));
    }
    // Editing a saved server without retyping the password: use the saved one.
    let mut pw = match kv.password() {
        Ok(pw) => pw,
        Err(e) => return xfer::fatal(&e),
    };
    let res = smb_shares::shares(&host, kv.get("user").trim(), &pw);
    check::wipe(&mut pw);
    match res {
        Ok(v) => {
            for (name, comment) in &v {
                emit(&["s", name, comment]);
            }
            emit(&["ok", &v.len().to_string()]);
            0
        }
        Err(e) => xfer::fatal(&e),
    }
}

fn save() -> i32 {
    let kv = check::Kv::read();
    let get = |k: &str| kv.get(k);
    let proto = get("proto");
    if proto != "smb" && proto != "ftp" {
        return xfer::fatal(&NetErr::new("proto", "protocol must be smb or ftp"));
    }
    if get("host").trim().is_empty() {
        return xfer::fatal(&NetErr::new("proto", "no address"));
    }
    let mut list = conf::load();
    let id = get("id");
    let pos = list.iter().position(|s| !id.is_empty() && s.id == id);
    let secret = if get("keep_password") == "1" {
        pos.map(|i| list[i].secret.clone()).unwrap_or_default()
    } else {
        let mut pw = get("password");
        let sealed = secret::seal(&pw);
        check::wipe(&mut pw);
        match sealed {
            Ok(s) => s,
            Err(e) => return xfer::fatal(&e),
        }
    };
    let mut s = conf::Server {
        id: String::new(),
        proto,
        name: get("name"),
        host: get("host").trim().to_string(),
        share: get("share").trim().to_string(),
        user: get("user").trim().to_string(),
        secret,
    };
    if s.name.trim().is_empty() {
        s.name = s.host.clone();
    }
    match pos {
        Some(i) => {
            s.id = list[i].id.clone();
            list[i] = s;
        }
        None => {
            s.id = conf::next_id(&list);
            list.push(s);
        }
    }
    let id = list.last().map(|x| x.id.clone()).unwrap_or_default();
    let id = pos.map(|i| list[i].id.clone()).unwrap_or(id);
    match conf::store(&list) {
        Ok(()) => {
            emit(&["ok", &id]);
            0
        }
        Err(e) => xfer::fatal(&e),
    }
}

fn forget(id: &str) -> i32 {
    let mut list = conf::load();
    let n = list.len();
    list.retain(|s| s.id != id);
    if list.len() == n {
        return xfer::fatal(&NetErr::new("noserver", "no such server"));
    }
    match conf::store(&list) {
        Ok(()) => {
            emit(&["ok"]);
            0
        }
        Err(e) => xfer::fatal(&e),
    }
}

fn ls(id: &str, path: &str, quiet: bool) -> i32 {
    let res = open(id).and_then(|(s, pw)| remote::connect(&s, &pw)).and_then(|mut r| r.list(&clean(path)));
    match res {
        Ok(v) => {
            if !quiet {
                for e in &v {
                    emit(&["e", if e.dir { "d" } else { "f" }, &e.size.to_string(), &e.mtime.to_string(), &e.name]);
                }
            }
            emit(&["ok", &v.len().to_string()]);
            0
        }
        Err(e) => xfer::fatal(&e),
    }
}

fn transfer(up: bool, args: &[String]) -> i32 {
    if args.len() < 3 {
        return usage();
    }
    let (id, from, to) = (&args[0], &args[1], &args[2]);
    let mut o = xfer::Opts { dry: false, policy: None };
    let mut i = 3;
    while i < args.len() && args[i] != "--" {
        match args[i].as_str() {
            "--dry-run" => o.dry = true,
            "--policy" if i + 1 < args.len() => {
                o.policy = Some(args[i + 1].clone());
                i += 1;
            }
            _ => return usage(),
        }
        i += 1;
    }
    let names: Vec<String> = args.get(i + 1..).unwrap_or(&[]).iter().filter(|n| !n.is_empty() && !n.contains('/') && *n != "..").cloned().collect();
    if names.is_empty() {
        return usage();
    }
    let mut r = match open(id).and_then(|(s, pw)| remote::connect(&s, &pw)) {
        Ok(r) => r,
        Err(e) => return xfer::fatal(&e),
    };
    if up {
        xfer::put(r.as_mut(), from, &clean(to), &names, &o)
    } else {
        xfer::get(r.as_mut(), &clean(from), to, &names, &o)
    }
}

fn main() {
    out::install_signals();
    let args: Vec<String> = std::env::args().skip(1).collect();
    let a = |i: usize| args.get(i).map(String::as_str).unwrap_or("");
    let code = match a(0) {
        "save" => save(),
        "forget" if args.len() == 2 => forget(a(1)),
        "ls" if args.len() == 3 => ls(a(1), a(2), false),
        "test" if args.len() == 2 => ls(a(1), "/", true),
        "test" if args.len() == 1 => check::test_form(),
        "get" => transfer(false, &args[1..]),
        "put" => transfer(true, &args[1..]),
        "serve" if args.len() == 3 => match open(a(1)) {
            Ok((s, pw)) => serve::serve(s, pw, &clean(a(2))),
            Err(e) => xfer::fatal(&e),
        },
        "discover" => match (args.len(), a(1), a(2).parse::<u64>()) {
            (1, _, _) => discover::discover(4),
            (3, "--secs", Ok(n)) => discover::discover(n.clamp(1, 15)),
            _ => usage(),
        },
        "shares" if args.len() == 1 => shares(),
        "--version" => {
            println!("pocket-netfs {}", env!("CARGO_PKG_VERSION"));
            0
        }
        _ => usage(),
    };
    std::process::exit(code);
}
