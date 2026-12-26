// SPDX-License-Identifier: AGPL-3.0-only
//! pocket-scraper: one-shot, user-started game art + names for PocketOS
//! (docs/ux/scraper.md). Never a daemon: the UI spawns one subcommand at a time
//! and reads tab-separated progress lines (protocol 2) from stdout / --progress-fd.
//!
//! Lines (first line `proto 2`): start, system, progress, result, wait, sys, job,
//! stat, cand, count, preview, ok, done, fatal (§12.2).
//! Exit codes: 0 done, 1 usage, 2 no ROM folder / game, 3 network, 4 secure
//! connection / clock, 5 card not writable or full, 6 art list / quota limit
//! (`wait` lines say until when), 7 not enough space, 8 busy (another
//! pocket-scraper holds the lock), 130 cancelled (SIGTERM / SIGINT).

mod arcade;
mod art;
mod cli;
mod cmds;
mod conf;
mod db;
mod details;
mod gamelist;
mod index;
mod job;
mod names;
mod net;
mod paths;
mod results;
mod romid;
mod run;
mod scan;
mod source;
mod systems;
mod worker;

use std::sync::atomic::AtomicBool;
use std::sync::Arc;

use cli::{Args, Cmd, Out};
use worker::Ctx;

/// 2024-01-01: an unset RTC (1970) makes every certificate "not yet valid".
const MIN_SANE_CLOCK: u64 = 1_704_067_200;

fn main() {
    let args = match cli::parse() {
        Ok(a) => a,
        Err(msg) => {
            eprintln!("{msg}");
            std::process::exit(if msg.starts_with("pocket-scraper ") { 0 } else { 1 });
        }
    };
    let mut out = Out::new(args.progress_fd);
    out.emit(&["proto", "2"]);
    let cancel = Arc::new(AtomicBool::new(false));
    cli::install_signals(cancel.clone());
    let code = dispatch(&args, &mut out, cancel);
    std::process::exit(code);
}

pub fn fatal(out: &mut Out, code: i32, msg: &str) -> i32 {
    out.emit(&["fatal", &code.to_string(), msg]);
    eprintln!("pocket-scraper: {msg}");
    code
}

fn make_ctx(args: &Args, cancel: Arc<AtomicBool>) -> Ctx {
    let conf = conf::Conf::load(&paths::conf_path(args));
    names::set_region_pref(conf.region_words());
    Ctx {
        net: net::Net::new(),
        src: source::Sources { index_url: args.index_url.clone(), mirror: args.mirror.clone() },
        cancel,
        dry_run: args.dry_run,
        kinds: args.kinds,
        fit: if args.full_size { art::FULL } else { art::COMPACT },
        stage_unsure: args.stage_unsure && conf.stage_unsure,
        details: if args.no_metadata { 0 } else { conf.details },
        hash: conf.hash,
    }
}

fn dispatch(args: &Args, out: &mut Out, cancel: Arc<AtomicBool>) -> i32 {
    if !args.roots.iter().any(|r| r.is_dir()) {
        return fatal(out, 2, "rom folder not found");
    }
    let lock_path = args.lock.clone().unwrap_or_else(job::default_lock_path);
    let needs_net = matches!(args.cmd, Cmd::Run | Cmd::Preview | Cmd::Fetch);
    let now = results::now();
    if needs_net && now < MIN_SANE_CLOCK && !args.dry_run {
        return fatal(out, 4, "clock not set: connect to wi-fi and wait for the time to sync");
    }
    let ctx = make_ctx(args, cancel.clone());
    match args.cmd {
        // Read-only (status may refresh `own` rows and the summary when nothing runs).
        Cmd::Status => {
            let lock = job::try_lock(&lock_path).ok().flatten();
            cmds::status(args, out, lock.is_some())
        }
        Cmd::Search => cmds::search(args, &ctx, out),
        Cmd::Preview => cmds::preview(args, &ctx, out),
        _ => {
            let _lock = match job::try_lock(&lock_path) {
                Ok(Some(l)) => l,
                Ok(None) => return fatal(out, 8, "busy"),
                Err(e) => return fatal(out, 5, &format!("can't take the lock: {e}")),
            };
            match args.cmd {
                Cmd::Run => run::run(args, out, ctx, cancel),
                Cmd::Job => {
                    let _ = std::fs::remove_file(paths::job_path(args));
                    out.emit(&["ok", "job", "cleared"]);
                    0
                }
                _ => cmds::edit(args, &ctx, out),
            }
        }
    }
}
