// SPDX-License-Identifier: AGPL-3.0-only
//! `run`: the batch job (docs/ux/scraper.md §6, §12.2). Resumable: games finished in
//! this job are skipped by their results rows (time >= job start), every file is
//! written atomically, results are appended as games finish and each system's
//! names are saved as soon as that system is done.

use std::collections::{HashMap, VecDeque};
use std::path::PathBuf;
use std::sync::atomic::{AtomicBool, Ordering};
use std::sync::{mpsc, Arc, Mutex};

use crate::arcade;
use crate::cli::{self, Args, Out, Scope};
use crate::gamelist;
use crate::job::{self, Job};
use crate::names;
use crate::net::NetErr;
use crate::paths;
use crate::results::{self, Results, Row, State, F_SKIP, MISS_TTL};
use crate::scan::{self, ArtCatalog, SystemDir};
use crate::conf::{D_DATE, D_GENRE, D_NAMES, D_PLAYERS, D_TIDY};
use crate::db::Meta;
use crate::details::Log;
use crate::worker::{self, Ctx, Hit, Outcome, SysJob};

/// Minimum free space kept on the card while downloading.
const MIN_FREE: u64 = 50 * 1024 * 1024;

pub struct Planned {
    pub sd: SystemDir,
    pub root: PathBuf,
    pub media: PathBuf,
    /// (rom, art wanted): false = details only.
    pub todo: Vec<(usize, bool)>,
    pub known: HashMap<String, gamelist::Known>,
    pub results: Results,
    pub log: Log,
    pub done_before: usize,
}

/// Systems of all roots selected by `--system` / `--exclude-system` (or the job).
pub fn systems(args: &Args, only: &[String], exclude: &[String]) -> Vec<(PathBuf, SystemDir)> {
    let one = if only.len() == 1 { Some(only[0].as_str()) } else { None };
    let mut v = Vec::new();
    for root in &args.roots {
        for sd in scan::systems_in(root, one) {
            let name = sd.dir.file_name().and_then(|n| n.to_str()).unwrap_or("").to_string();
            let hit = |l: &[String]| l.iter().any(|s| s.eq_ignore_ascii_case(sd.sys.folder) || s.eq_ignore_ascii_case(&name));
            if (only.is_empty() || hit(only)) && !hit(exclude) {
                v.push((root.clone(), sd));
            }
        }
    }
    v
}

fn wanted(scope: Scope, kinds: u8, row: Option<&Row>, has_art: bool, our_kinds: u8, now: u64, started: u64) -> (bool, bool) {
    let Some(r) = row else {
        let missing = (kinds & results::K_COVER != 0 && !has_art) || (kinds & !results::K_COVER & !our_kinds) != 0;
        return (missing || scope == Scope::Replace && !has_art, false);
    };
    if started > 0 && r.time >= started && r.state != State::New {
        return (false, true); // finished in this job
    }
    if r.flags & F_SKIP != 0 || matches!(r.state, State::Manual | State::Own | State::Check) {
        return (false, false);
    }
    let own_art = has_art && !r.state.ours();
    let missing = (kinds & results::K_COVER != 0 && !has_art) || (kinds & !results::K_COVER & !(our_kinds | r.kinds)) != 0;
    let w = match scope {
        Scope::Missing => missing && (r.state != State::Miss || now.saturating_sub(r.time) > MISS_TTL),
        Scope::Retry => missing,
        Scope::Replace => !own_art && matches!(r.state, State::Found | State::Error | State::Miss | State::New),
        Scope::Details | Scope::DetailsAll => false,
    };
    (w, false)
}

/// A chosen detail the game lists do not have yet.
fn lacks(k: Option<&gamelist::Known>, details: u8) -> bool {
    let Some(k) = k else { return details & (D_DATE | D_GENRE | D_PLAYERS) != 0 };
    details & D_DATE != 0 && !(k.year && k.maker) || details & D_GENRE != 0 && !k.genre || details & D_PLAYERS != 0 && !k.players
}

/// What a run covers (from the arguments, or the saved job).
#[derive(Clone, Copy)]
pub struct What {
    pub scope: Scope,
    pub with_details: bool,
    pub kinds: u8,
    pub details: u8,
    /// Start of the job being resumed, 0 = a new one.
    pub started: u64,
}

pub fn plan(args: &Args, only: &[String], exclude: &[String], what: What) -> Vec<Planned> {
    let What { scope, with_details, kinds, details, started } = what;
    let now = results::now();
    let mut plans = Vec::new();
    for (root, sd) in systems(args, only, exclude) {
        if let Some(of) = &args.only_file {
            let Some((sys, _)) = of.split_once('/') else { continue };
            if !sys.eq_ignore_ascii_case(sd.sys.folder) {
                continue;
            }
        }
        let media = paths::media_of(args, &root);
        let cat = ArtCatalog::build(&paths::media_roots(args, &root), &sd);
        let gls = gamelist::candidates(&root, &sd.dir, sd.sys.folder);
        let stems: HashMap<String, String> = sd.roms.iter().map(|r| (r.rel.clone(), r.stem.clone())).collect();
        let known = gamelist::known_fields(&gls, &stems);
        let mut res = Results::load(&paths::sys_dir(&media, sd.sys.folder));
        let log = Log::load(&paths::sys_dir(&media, sd.sys.folder));
        let (mut todo, mut before) = (Vec::new(), 0);
        for (i, r) in sd.roms.iter().enumerate() {
            let has_art = cat.has_art(r) || paths::gl_image_ok(&sd.dir, known.get(&r.rel).and_then(|k| k.image.as_deref()));
            let row = res.get(&r.rel).cloned();
            if has_art && row.as_ref().map(|x| x.state == State::New).unwrap_or(true) && cat.our_kinds(r) == 0 {
                let mut o = row.clone().unwrap_or_else(|| Row::new(State::Own));
                o.state = State::Own;
                res.set(&r.rel, o);
            }
            if let Some(of) = &args.only_file {
                if of.split_once('/').map(|(_, rel)| rel) == Some(r.rel.as_str()) {
                    todo.push((i, scope.art()));
                }
                continue;
            }
            let (w, mut done) = if scope.art() { wanted(scope, kinds, res.get(&r.rel), has_art, cat.our_kinds(r), now, started) } else { (false, false) };
            if w {
                todo.push((i, true));
            } else if !done && (with_details || !scope.art()) {
                done = log.since(&r.rel, started);
                let again = details != 0 && scope == Scope::DetailsAll;
                if !done && (again || lacks(known.get(&r.rel), details) && !log.recent(&r.rel, now)) {
                    todo.push((i, false));
                }
            }
            before += done as usize;
        }
        plans.push(Planned { sd, root, media, todo, known, results: res, log, done_before: before });
    }
    plans
}

struct Tally {
    done: usize,
    found: usize,
    check: usize,
    miss: usize,
    err: usize,
    info: usize,
    noinfo: usize,
}

pub fn run(args: &Args, out: &mut Out, ctx: Ctx, cancel: Arc<AtomicBool>) -> i32 {
    let jp = paths::job_path(args);
    let mut jobf = if args.resume {
        match Job::load(&jp) {
            Some(j) => j,
            None => return crate::fatal(out, 1, "no saved job to resume"),
        }
    } else {
        Job::default()
    };
    let split = |s: &str| s.split(',').filter(|x| !x.is_empty()).map(str::to_string).collect::<Vec<_>>();
    let (only, exclude, scope, kinds, started) = if args.resume {
        let scope = Scope::parse(jobf.get("scope")).unwrap_or(Scope::Missing);
        let kinds = jobf.num("kinds") as u8;
        (split(jobf.get("systems")), split(jobf.get("exclude")), scope, if kinds == 0 { args.kinds } else { kinds }, jobf.num("started"))
    } else {
        (args.systems.clone(), args.exclude.clone(), args.scope, args.kinds, 0)
    };
    let ctx = Ctx { kinds, ..ctx };
    let base = [jobf.num("found"), jobf.num("check"), jobf.num("miss"), jobf.num("error"), jobf.num("info"), jobf.num("noinfo")];
    let with_details = if args.resume { jobf.num("with_details") != 0 } else { args.with_details };
    let mut plans = plan(args, &only, &exclude, What { scope, with_details, kinds, details: ctx.details, started });
    // "details again" wants a list saved in this job; otherwise 14 days old will do.
    let began = if started > 0 { started } else { results::now() };
    // One game at a time: a list from the last day is new enough.
    let list_from = if scope == Scope::DetailsAll { if args.only_file.is_some() { began.saturating_sub(86_400) } else { began } } else { results::now().saturating_sub(crate::index::CACHE_TTL.as_secs()) };
    let before: usize = plans.iter().map(|p| p.done_before).sum();
    let total: usize = before + plans.iter().map(|p| p.todo.len()).sum::<usize>();
    let keep_job = args.only_file.is_none() && !args.dry_run;
    if keep_job && !args.resume {
        jobf.set("version", job::VERSION);
        jobf.set("systems", only.join(","));
        jobf.set("exclude", exclude.join(","));
        jobf.set("kinds", kinds);
        jobf.set("scope", scope.as_str());
        jobf.set("with_details", with_details as u8);
        jobf.set("size", if args.full_size { "full" } else { "compact" });
        jobf.set("source", ctx.src.image_source_id());
        jobf.set("started", began);
        jobf.set("total", total);
    }
    if keep_job {
        jobf.set("boot_id", job::boot_id());
        jobf.set("paused_by", "none");
        jobf.set("total", total);
        let _ = jobf.save(&jp);
    }
    out.emit(&["start", &total.to_string()]);
    // Every system up front, so the progress page can show what comes next.
    for p in plans.iter().filter(|p| p.todo.len() + p.done_before > 0) {
        out.emit(&["plan", p.sd.sys.folder, &p.todo.len().to_string(), &p.done_before.to_string()]);
    }
    let t0 = std::time::Instant::now();
    let workers = 2;
    let arcade_names = if plans.iter().any(|p| arcade::is_arcade(p.sd.sys.folder)) { arcade::Names::load() } else { None };
    let mut t = Tally { done: before, found: 0, check: 0, miss: 0, err: 0, info: 0, noinfo: 0 };
    let mut net_fail_streak = 0usize;
    let mut fatal_code: Option<(i32, String)> = None;
    let mut waits: Vec<(u64, String)> = Vec::new();

    for p in plans.iter_mut() {
        if cancel.load(Ordering::Relaxed) || fatal_code.is_some() {
            break;
        }
        let folder = p.sd.sys.folder;
        out.emit(&["system", folder, &p.todo.len().to_string(), &p.done_before.to_string()]);
        if !args.dry_run && !p.todo.is_empty() && paths::free_bytes(&p.media) < MIN_FREE {
            fatal_code = Some((7, "not enough space on the card".into()));
            break;
        }
        if keep_job {
            jobf.set("current_system", folder);
            let _ = jobf.save(&jp);
        }
        let mut job = SysJob::new(p.sd.sys, p.media.join(folder));
        if !p.todo.is_empty() && (ctx.hash || ctx.details != 0) {
            job.db = crate::db::load(&ctx.net, p.sd.sys, &job.media.join(".pocket-scraper").join("game-db.tsv"), !args.dry_run, list_from);
        }
        let queue = Mutex::new(p.todo.iter().copied().collect::<VecDeque<(usize, bool)>>());
        let (tx, rx) = mpsc::channel::<(usize, bool, Outcome)>();
        let mut hits: HashMap<usize, Hit> = HashMap::new();
        let titles: HashMap<usize, String> = if arcade::is_arcade(folder) {
            arcade_names.as_ref().map(|n| p.todo.iter().filter_map(|&(i, _)| n.title(&p.sd.roms[i].stem).map(|t| (i, t.to_string()))).collect()).unwrap_or_default()
        } else {
            HashMap::new()
        };
        std::thread::scope(|s| {
            for _ in 0..workers.min(p.todo.len()) {
                let tx = tx.clone();
                let (ctx, job, queue, sd, known, titles) = (&ctx, &job, &queue, &p.sd, &p.known, &titles);
                s.spawn(move || loop {
                    if ctx.cancel.load(Ordering::Relaxed) {
                        break;
                    }
                    let Some((i, art)) = queue.lock().unwrap_or_else(|e| e.into_inner()).pop_front() else { break };
                    let rom = &sd.roms[i];
                    let alt = known.get(&rom.rel).and_then(|k| k.name.as_deref()).or_else(|| titles.get(&i).map(String::as_str));
                    let path = sd.dir.join(&rom.rel);
                    let o = if art { worker::fetch(ctx, job, rom, &path, alt) } else { worker::details(ctx, job, rom, &path, alt) };
                    if tx.send((i, art, o)).is_err() {
                        break;
                    }
                });
            }
            drop(tx);
            while let Ok((i, art, o)) = rx.recv() {
                let rom = &p.sd.roms[i];
                t.done += 1;
                if job.db.is_some() && !args.dry_run && !matches!(o, Outcome::WriteErr(_)) {
                    let known = job.metas.lock().unwrap_or_else(|e| e.into_inner()).get(&rom.rel).map(|m| !m.fields.is_empty()).unwrap_or(false);
                    let _ = p.log.append(&rom.rel, results::now(), known);
                }
                let mut row: Option<Row> = None;
                match o {
                    Outcome::Hit(h) => {
                        net_fail_streak = 0;
                        if h.state == State::Check {
                            t.check += 1;
                        } else {
                            t.found += 1;
                        }
                        let mut r = Row::new(h.state);
                        let old = p.results.get(&rom.rel);
                        r.flags = h.flags | old.map(|o| o.flags & results::F_NAME_USER).unwrap_or(0);
                        (r.score, r.source, r.art, r.kinds, r.bytes) = (h.score, h.source.clone(), h.art.clone(), h.kinds, h.bytes);
                        if scope != Scope::Replace {
                            if let Some(o) = old.filter(|o| o.state.ours()) {
                                r.kinds |= o.kinds;
                            }
                        }
                        out.emit(&["result", r.state.as_str(), &r.score.to_string(), &results::flags_str(r.flags), folder, &rom.rel, &r.art, &r.bytes.to_string()]);
                        row = Some(r);
                        hits.insert(i, h);
                    }
                    Outcome::Info(known) => {
                        net_fail_streak = 0;
                        if known {
                            t.info += 1;
                        } else {
                            t.noinfo += 1;
                        }
                        out.emit(&["result", if known { "info" } else { "noinfo" }, "0", "-", folder, &rom.rel, "", "0"]);
                    }
                    Outcome::Miss { no_list: true } => {}
                    Outcome::Miss { no_list: false } => {
                        net_fail_streak = 0;
                        t.miss += 1;
                        let mut r = Row::new(State::Miss);
                        r.source = ctx.src.image_source_id().into();
                        r.flags = p.results.get(&rom.rel).map(|o| o.flags & results::F_NAME_USER).unwrap_or(0);
                        out.emit(&["result", "miss", "0", "-", folder, &rom.rel, "", "0"]);
                        row = Some(r);
                    }
                    Outcome::Err(e) => {
                        eprintln!("pocket-scraper: {}: {e}", rom.rel);
                        match &e {
                            NetErr::Quota(at) => {
                                let at = at.unwrap_or(results::now() + 3600);
                                fatal_code = Some((6, format!("wait {at}")));
                                waits.push((at, folder.to_string()));
                            }
                            NetErr::Tls(m) => fatal_code = Some((4, format!("secure connection failed: {m}"))),
                            NetErr::Transport(_) | NetErr::Limited(_) => {
                                net_fail_streak += 1;
                                if net_fail_streak >= 3 && t.found + t.miss + t.check + t.info + t.noinfo == 0 {
                                    fatal_code = Some((3, "can't reach the art server".into()));
                                } else if net_fail_streak >= 6 {
                                    fatal_code = Some((3, "connection lost".into()));
                                }
                            }
                            _ => {}
                        }
                        if !matches!(e, NetErr::Quota(_)) {
                            t.err += 1;
                            let mut r = Row::new(State::Error);
                            r.source = ctx.src.image_source_id().into();
                            out.emit(&["result", "error", "0", "-", folder, &rom.rel, "", "0"]);
                            row = art.then_some(r);   // a failed look-up says nothing about the art
                        }
                    }
                    Outcome::WriteErr(e) => {
                        t.err += 1;
                        let full = e.raw_os_error() == Some(libc::ENOSPC);
                        fatal_code = Some((5, if full { "the card is full".into() } else { format!("the card can't be written: {e}") }));
                    }
                }
                if fatal_code.is_some() {
                    cancel.store(true, Ordering::Relaxed);
                }
                if let Some(r) = row {
                    if !args.dry_run {
                        let _ = p.results.append(&rom.rel, r);
                    }
                }
                out.emit(&["progress", &t.done.to_string(), &total.to_string(), folder, &rom.stem]);
                if out.broken() {
                    cancel.store(true, Ordering::Relaxed); // UI went away: never keep running unattended
                }
                if keep_job && t.done % 25 == 0 {
                    save_counts(&mut jobf, &t, &base);
                    let _ = jobf.save(&jp);
                }
            }
        });
        let w = job.wait.load(Ordering::Relaxed);
        if w > 0 && !waits.iter().any(|(_, f)| f == folder) {
            waits.push((w, folder.to_string()));
        }
        let metas = std::mem::take(&mut *job.metas.lock().unwrap_or_else(|e| e.into_inner()));
        if !args.dry_run && !p.todo.is_empty() {
            let _ = p.log.save();
        }
        finish_system(args, ctx.details, scope, p, &hits, &metas, &titles);
        if keep_job {
            save_counts(&mut jobf, &t, &base);
            let _ = jobf.save(&jp);
        }
    }
    out.emit(&["done", &t.found.to_string(), &t.check.to_string(), &t.miss.to_string(), &t.err.to_string(), &t.info.to_string(), &t.noinfo.to_string()]);
    let processed = t.done - before;
    if processed >= 20 && t.info + t.noinfo == 0 && !args.dry_run {
        // Measured time per game for the next estimate (docs/ux/scraper.md §5.3).
        let ms = t0.elapsed().as_millis() as u64 / processed as u64;
        let card = paths::card_dir(args);
        let _ = std::fs::create_dir_all(&card);
        let _ = std::fs::write(card.join("rate.txt"), format!("{ms}\n"));
    }
    let cancelled = cancel.load(Ordering::Relaxed) && fatal_code.is_none();
    if !cancelled && fatal_code.is_none() && !waits.is_empty() {
        let at = waits.iter().map(|w| w.0).min().unwrap_or(0);
        for (w, f) in &waits {
            out.emit(&["wait", "list", &w.to_string(), f]);
        }
        fatal_code = Some((6, format!("wait {at}")));
    }
    if keep_job {
        match &fatal_code {
            None if !cancelled => {
                let _ = std::fs::remove_file(&jp);
            }
            Some((6, m)) => {
                jobf.set("paused_by", "list");
                jobf.set("wait_until", m.trim_start_matches("wait "));
                let _ = jobf.save(&jp);
            }
            Some(_) => {
                jobf.set("paused_by", "error");
                let _ = jobf.save(&jp);
            }
            None => {
                jobf.set("paused_by", match cli::stopped_by() {
                    "user" => "user",
                    "system" => "system",
                    _ => "ui",
                });
                let _ = jobf.save(&jp);
            }
        }
    }
    if let Some((code, msg)) = fatal_code {
        return crate::fatal(out, code, &msg);
    }
    if cancelled {
        return crate::fatal(out, 130, "cancelled");
    }
    0
}

/// The "details" choice a gamelist field belongs to.
fn detail_bit(tag: &str) -> u8 {
    match tag {
        "genre" => D_GENRE,
        "players" => D_PLAYERS,
        _ => D_DATE, // releasedate, developer, publisher
    }
}

fn save_counts(j: &mut Job, t: &Tally, base: &[u64; 6]) {
    let n = [("found", t.found), ("check", t.check), ("miss", t.miss), ("error", t.err), ("info", t.info), ("noinfo", t.noinfo)];
    j.set("done", t.done);
    for ((k, v), b) in n.into_iter().zip(base) {
        j.set(k, b + v as u64);
    }
}

/// Compacts the results file and merges names / images / metadata of one system.
fn finish_system(args: &Args, details: u8, scope: Scope, p: &mut Planned, hits: &HashMap<usize, Hit>, metas: &HashMap<String, Meta>, titles: &HashMap<usize, String>) {
    let (folder, replace) = (p.sd.sys.folder, scope == Scope::Replace);
    if !args.dry_run && (p.results.dirty() || !hits.is_empty() || !p.todo.is_empty()) {
        if let Err(e) = p.results.save() {
            eprintln!("pocket-scraper: {folder}: results not saved: {e}");
        }
    }
    let gls = gamelist::candidates(&p.root, &p.sd.dir, folder);
    let primary = gamelist::primary(&gls);
    let default_media = args.media_dir.is_none();
    let mut ups = Vec::new();
    for &(i, _) in &p.todo {
        let rom = &p.sd.roms[i];
        let known = p.known.get(&rom.rel).cloned().unwrap_or_default();
        let meta = names::parse_meta(&rom.stem);
        let ours_prefix = format!("./../../ES-DE/downloaded_media/{folder}/covers/{}.", rom.rel_stem);
        let image_ours = default_media && known.image.as_deref().map(|v| v.starts_with(&ours_prefix)).unwrap_or(false);
        let hit = hits.get(&i);
        let image = match hit.and_then(|h| h.cover.as_ref()) {
            Some(path) if known.image.is_none() || image_ours => Some(if default_media {
                let ext = path.extension().and_then(|e| e.to_str()).unwrap_or("png");
                paths::our_image_value(folder, &rom.rel_stem, ext)
            } else {
                path.to_string_lossy().into_owned()
            }),
            _ => None,
        };
        let user_name = p.results.get(&rom.rel).map(|r| r.flags & results::F_NAME_USER != 0).unwrap_or(false);
        let mut name = None;
        let mut extra = Vec::new();
        let db = metas.get(&rom.rel);
        if !user_name && (known.name.is_none() || replace) {
            // "game names": the official title (game list, arcade list); "tidy file
            // names": the file name without its tags.
            let named = if details & D_NAMES != 0 {
                db.and_then(|m| m.name.as_deref()).map(|n| names::move_article(&names::split_tags(n).0)).or_else(|| titles.get(&i).map(|t| names::move_article(&names::split_tags(t).0)))
            } else {
                None
            };
            name = named.or_else(|| (details & D_TIDY != 0).then(|| meta.title.clone())).filter(|n| *n != rom.stem && known.name.as_deref() != Some(n.as_str()));
        }
        if let Some(m) = db {
            extra = m.fields.iter().filter(|(tag, _)| details & detail_bit(tag) != 0).cloned().collect();
        }
        let (region, revision) = if details & (D_NAMES | D_TIDY) == 0 { (None, None) } else { (meta.region, meta.revision) };
        if name.is_none() && region.is_none() && revision.is_none() && image.is_none() && extra.is_empty() {
            continue;
        }
        ups.push(gamelist::Update { rel: rom.rel.clone(), stem: rom.stem.clone(), name, region, revision, image, image_ours, extra, replace, refresh: scope == Scope::DetailsAll });
    }
    if ups.is_empty() {
        return;
    }
    match gamelist::merge(&primary, &ups, args.dry_run) {
        Ok(0) => {}
        Ok(n) => eprintln!("pocket-scraper: {}: {n} game(s) {}", primary.display(), if args.dry_run { "would change" } else { "updated" }),
        Err(e) => eprintln!("pocket-scraper: {}: not updated: {e}", primary.display()),
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    /// A game with its own cover still gets details, once; asking again covers every game.
    #[test]
    fn details_plan() {
        let dir = std::env::temp_dir().join(format!("pocket-scraper-plan-{}", std::process::id()));
        let _ = std::fs::remove_dir_all(&dir);
        let roms = dir.join("roms");
        std::fs::create_dir_all(roms.join("gba/images")).unwrap();
        for g in ["Full", "Bare", "Asked"] {
            std::fs::write(roms.join(format!("gba/{g}.gba")), b"x").unwrap();
            std::fs::write(roms.join(format!("gba/images/{g}.png")), b"x").unwrap();
        }
        std::fs::write(roms.join("gba/gamelist.xml"), "<gameList><game><path>./Full.gba</path><releasedate>20010101T000000</releasedate><publisher>P</publisher><genre>G</genre><players>1</players></game></gameList>").unwrap();
        let root = roms.to_string_lossy().into_owned();
        let args = cli::parse_from(["run", "--root", root.as_str()].iter().map(|s| s.to_string()).collect()).unwrap();
        let media = paths::media_of(&args, &roms);
        Log::load(&paths::sys_dir(&media, "gba")).append("Asked.gba", results::now(), false).unwrap();
        let go = |scope, with_details, started| {
            let p = plan(&args, &[], &[], What { scope, with_details, kinds: 1, details: crate::conf::D_ALL, started });
            (p[0].todo.iter().map(|&(i, art)| (p[0].sd.roms[i].stem.clone(), art)).collect::<Vec<_>>(), p[0].done_before)
        };
        let bare = vec![("Bare".to_string(), false)];
        assert_eq!(go(Scope::Missing, false, 0), (vec![], 0));
        assert_eq!(go(Scope::Missing, true, 0), (bare.clone(), 0));
        assert_eq!(go(Scope::Details, false, 0), (bare, 0));
        assert_eq!(go(Scope::DetailsAll, false, 0).0.len(), 3);
        let (todo, before) = go(Scope::DetailsAll, false, results::now() - 60);   // resumed: Asked is done
        assert_eq!((todo.len(), before), (2, 1));
        let _ = std::fs::remove_dir_all(dir);
    }

    #[test]
    fn scope_rules() {
        let now = 2_000_000_000u64;
        let row = |s: State, age: u64| {
            let mut r = Row::new(s);
            r.time = now - age;
            r
        };
        let k = results::K_COVER;
        assert!(wanted(Scope::Missing, k, None, false, 0, now, 0).0);
        assert!(!wanted(Scope::Missing, k, None, true, 0, now, 0).0);
        assert!(!wanted(Scope::Missing, k, Some(&row(State::Miss, 3600)), false, 0, now, 0).0);
        assert!(wanted(Scope::Missing, k, Some(&row(State::Miss, MISS_TTL + 1)), false, 0, now, 0).0);
        assert!(wanted(Scope::Retry, k, Some(&row(State::Miss, 3600)), false, 0, now, 0).0);
        assert!(!wanted(Scope::Retry, k, Some(&row(State::Check, 3600)), false, 0, now, 0).0);
        assert!(wanted(Scope::Replace, k, Some(&row(State::Found, 3600)), true, 1, now, 0).0);
        assert!(!wanted(Scope::Replace, k, Some(&row(State::Own, 3600)), true, 0, now, 0).0);
        assert!(!wanted(Scope::Replace, k, Some(&row(State::Manual, 3600)), true, 1, now, 0).0);
        let mut skip = row(State::Miss, MISS_TTL * 2);
        skip.flags = F_SKIP;
        assert!(!wanted(Scope::Retry, k, Some(&skip), false, 0, now, 0).0);
        // Resume: a game finished in this job is skipped and counted.
        assert_eq!(wanted(Scope::Missing, k, Some(&row(State::Miss, 10)), false, 0, now, now - 100), (false, true));
        // Screenshots asked for a game that already has a cover.
        assert!(wanted(Scope::Missing, k | results::K_SNAP, Some(&row(State::Found, 10)), true, 1, now, 0).0);
    }
}
