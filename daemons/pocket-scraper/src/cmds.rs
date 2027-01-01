// SPDX-License-Identifier: AGPL-3.0-only
//! Short subcommands (docs/ux/scraper.md §12.2): status, search, preview, fetch,
//! set, accept-all, delete-art, job --clear. Every change to media,
//! names or results the UI asks for goes through these; the UI writes none of it.

use std::collections::HashMap;
use std::fs;
use std::path::{Path, PathBuf};

use crate::arcade;
use crate::art;
use crate::cli::{Args, Out, SetOp};
use crate::gamelist;
use crate::index::Index;
use crate::job::Job;
use crate::names;
use crate::paths;
use crate::net::NetErr;
use crate::results::{self, Results, Row, State, F_NAME_USER, F_PENDING, F_SKIP, KINDS};
use crate::scan::{ArtCatalog, Rom, SystemDir};
use crate::source::Got;
use crate::worker::{self, Ctx, Outcome, SysJob};

fn sys_of(args: &Args) -> Option<(PathBuf, SystemDir)> {
    crate::run::systems(args, &args.systems, &[]).into_iter().next()
}

fn find_rom<'a>(sd: &'a SystemDir, rel: &str) -> Option<&'a Rom> {
    sd.roms.iter().find(|r| r.rel == rel)
}

// ---- status -----------------------------------------------------------------

/// Rows left by older versions for disc files that belong to a playlist game
/// ("Game/Game - Disc 1.chd" named by "Game.m3u"): art we downloaded for the disc moves
/// to the game when it has none (else it is removed), pending art is dropped, the row
/// goes. Art the user put there (not ours) is never touched.
fn adopt_disc_rows(media: &Path, folder: &str, discs: &HashMap<String, String>) {
    if discs.is_empty() {
        return;
    }
    let sysdir = paths::sys_dir(media, folder);
    let mut res = Results::load(&sysdir);
    let art = media.join(folder);
    const EXTS: [&str; 3] = ["png", "jpg", "jpeg"];
    let mut moved = 0;
    for (disc, owner) in discs {
        let Some(row) = res.get(disc).cloned() else { continue };
        let stem = disc.rsplit_once('.').map(|(s, _)| s).unwrap_or(disc);
        if row.state.ours() || row.flags & F_PENDING != 0 {
            for (_, dir, _) in KINDS {
                for ext in EXTS {
                    let pend = sysdir.join("pending").join(dir).join(format!("{stem}.{ext}"));
                    let _ = fs::remove_file(&pend);
                    let src = art.join(dir).join(format!("{stem}.{ext}"));
                    if !src.is_file() || !row.state.ours() {
                        continue;
                    }
                    let has = EXTS.iter().any(|e| art.join(dir).join(format!("{owner}.{e}")).is_file());
                    let dst = art.join(dir).join(format!("{owner}.{ext}"));
                    if !has {
                        if let Some(d) = dst.parent() {
                            let _ = fs::create_dir_all(d);
                        }
                        if fs::rename(&src, &dst).is_ok() {
                            moved += 1;
                            continue;
                        }
                    }
                    let _ = fs::remove_file(&src);
                }
            }
        }
        res.remove(disc);
    }
    if res.dirty() {
        let _ = res.save();
        eprintln!("pocket-scraper: {folder}: {moved} disc pictures given to their games");
    }
}

pub fn status(args: &Args, out: &mut Out, can_write: bool) -> i32 {
    let mut lines: Vec<Vec<String>> = Vec::new();
    let (mut all_bytes, mut all_files) = (0u64, 0u64);
    for (root, sd) in crate::run::systems(args, &args.systems, &[]) {
        let media = paths::media_of(args, &root);
        let folder = sd.sys.folder;
        if can_write && !args.dry_run {
            adopt_disc_rows(&media, folder, &sd.discs);   /* before the catalog: moved art counts at once */
        }
        let cat = ArtCatalog::build(&paths::media_roots(args, &root), &sd);
        let gls = gamelist::candidates(&root, &sd.dir, folder);
        let stems: HashMap<String, String> = sd.roms.iter().map(|r| (r.rel.clone(), r.stem.clone())).collect();
        let known = gamelist::known_fields(&gls, &stems);
        let sysdir = paths::sys_dir(&media, folder);
        let mut res = Results::load(&sysdir);
        let log = crate::details::Log::load(&sysdir);
        let (mut with_details, mut no_info) = (0u64, 0u64);
        let (mut with_art, mut new, mut check, mut miss, mut skip, mut own, mut bytes, mut files) = (0, 0, 0, 0, 0, 0, 0u64, 0u64);
        for r in &sd.roms {
            let has_art = cat.has_art(r) || paths::gl_image_ok(&sd.dir, known.get(&r.rel).and_then(|k| k.image.as_deref()));
            if known.get(&r.rel).map(|k| k.year || k.maker).unwrap_or(false) {
                with_details += 1;
            } else if log.recent(&r.rel, results::now()) {
                no_info += 1;
            }
            let row = res.get(&r.rel).cloned();
            if let Some(x) = &row {
                if x.state.ours() || x.flags & F_PENDING != 0 {
                    bytes += x.bytes;
                    files += x.kinds.count_ones() as u64;
                }
            }
            let st = row.as_ref().map(|x| x.state).unwrap_or(State::New);
            if has_art {
                with_art += 1;
                if !st.ours() && st != State::Own && cat.our_kinds(r) == 0 {
                    let mut o = row.clone().unwrap_or_else(|| Row::new(State::Own));
                    o.state = State::Own;
                    res.set(&r.rel, o);
                    own += 1;
                } else if st == State::Own {
                    own += 1;
                }
                continue;
            }
            match (row.as_ref().map(|x| x.flags & F_SKIP != 0).unwrap_or(false), st) {
                (true, _) => skip += 1,
                (_, State::Check) => check += 1,
                (_, State::Miss) => miss += 1,
                _ => new += 1,
            }
        }
        if can_write && res.dirty() && !args.dry_run {
            let _ = res.save();
        }
        all_bytes += bytes;
        all_files += files;
        let has_list = sysdir.join("art-index.tsv").is_file() as u8;
        lines.push(
            ["sys", folder]
                .iter()
                .map(|s| s.to_string())
                .chain([sd.roms.len(), with_art, new, check, miss, skip, own].iter().map(|n| n.to_string()))
                .chain([bytes.to_string(), files.to_string(), has_list.to_string(), with_details.to_string(), no_info.to_string()])
                .collect(),
        );
    }
    let jp = paths::job_path(args);
    if let Some(j) = Job::load(&jp) {
        let same = (!j.get("boot_id").is_empty() && j.get("boot_id") == crate::job::boot_id()) as u8;
        lines.push(
            ["job", "1", j.get("done"), j.get("total"), j.get("paused_by"), &same.to_string(), j.get("wait_until"), j.get("current_system"), j.get("found"), j.get("check"), j.get("miss"), j.get("systems"), j.get("kinds"), j.get("scope")]
                .iter()
                .map(|s| s.to_string())
                .collect(),
        );
    }
    let card = paths::card_dir(args);
    let rate = fs::read_to_string(card.join("rate.txt")).ok().and_then(|s| s.trim().parse::<u64>().ok()).unwrap_or(0);
    let mean = if all_files >= 50 { all_bytes / all_files } else { 0 };
    lines.push(vec!["stat".into(), mean.to_string(), all_files.to_string(), rate.to_string(), paths::free_bytes(&args.roots[0]).to_string()]);
    let mut body = String::from("proto\t2\n");
    for l in &lines {
        out.emit(&l.iter().map(String::as_str).collect::<Vec<_>>());
        body.push_str(&l.join("\t"));
        body.push('\n');
    }
    if can_write && !args.dry_run && args.systems.is_empty() {
        let _ = fs::create_dir_all(&card);
        let tmp = card.join("summary.tsv.tmp");
        if fs::write(&tmp, body).is_ok() {
            let _ = fs::rename(tmp, card.join("summary.tsv"));
        }
    }
    0
}

// ---- search / preview ----------------------------------------------------------

fn list_for(args: &Args, ctx: &Ctx, sd: &SystemDir, media: &Path, out: &mut Out) -> Result<Index, i32> {
    let job = SysJob::new(sd.sys, media.join(sd.sys.folder));
    if let Some(i) = Index::load_file(&job.cache, None) {
        return Ok(i);
    }
    match ctx.src.load(&ctx.net, sd.sys, &job.cache, 7, true, args.dry_run, &ctx.cancel) {
        Got::Index(i) => Ok(i),
        Got::Wait(t) => {
            out.emit(&["wait", "list", &t.to_string(), sd.sys.folder]);
            Err(crate::fatal(out, 6, &format!("wait {t}")))
        }
        Got::None => Err(crate::fatal(out, 3, "can't get the art list")),
    }
}

pub fn search(args: &Args, ctx: &Ctx, out: &mut Out) -> i32 {
    let Some((root, sd)) = sys_of(args) else { return crate::fatal(out, 2, "no games for this system") };
    let media = paths::media_of(args, &root);
    let idx = match list_for(args, ctx, &sd, &media, out) {
        Ok(i) => i,
        Err(c) => return c,
    };
    let mine = args.for_file.as_deref().map(|f| {
        let stem = Path::new(f).file_stem().and_then(|s| s.to_str()).unwrap_or("");
        names::regions_of(&names::split_tags(stem).1)
    });
    let mine = mine.unwrap_or_default();
    let (hits, total) = names::search(&idx, &args.query, &mine, 7, args.limit);
    if hits.is_empty() && !args.dry_run {
        match ctx.net.reach(&ctx.src.image_url(sd.sys, KINDS[0].2, &args.query)) {
            Err(NetErr::Tls(_)) => return crate::fatal(out, 4, "clock"),
            Err(_) => return crate::fatal(out, 3, "offline"),
            Ok(()) => {}
        }
    }
    for (i, tier) in &hits {
        let n = idx.name(*i);
        let tags = names::split_tags(n).1;
        let regs = names::regions_of(&tags);
        let same = (!mine.is_empty() && regs.iter().any(|r| mine.contains(r))) as u8;
        let score = 100 - tier * 20;
        out.emit(&["cand", &score.to_string(), n, &regs.join(", "), &names::other_tags(&tags).join(" · "), &same.to_string()]);
    }
    out.emit(&["count", &hits.len().to_string(), &total.to_string()]);
    0
}

pub fn preview(args: &Args, ctx: &Ctx, out: &mut Out) -> i32 {
    let Some(sys) = crate::systems::find(&args.systems[0]) else { return crate::fatal(out, 2, "unknown system") };
    let Some(o) = &args.out else { return 1 };
    let stem = o.with_extension("");
    // Search lists every name with any picture: show the wanted kind, else the
    // next one this name has (box art, screenshot, title screen). The message of
    // a `fatal` line is a keyword for the UI: noart, offline, busy, down, clock.
    let first = KINDS.iter().position(|(b, _, _)| args.kinds & b != 0).unwrap_or(0);
    let order = [first, 0, 1, 2];
    let mut tried = Vec::new();
    for k in order {
        if tried.contains(&k) {
            continue;
        }
        tried.push(k);
        let (_, dir, lib) = KINDS[k];
        match ctx.net.get(&ctx.src.image_url(sys, lib, &args.name), "image/png") {
            Ok(r) => {
                return match art::save_fit(r.into_reader(), &stem, art::PREVIEW) {
                    Ok(p) => {
                        out.emit(&["preview", &p.to_string_lossy(), dir]);
                        0
                    }
                    Err(_) => crate::fatal(out, 2, "noart"),
                }
            }
            Err(NetErr::NotFound) => continue,
            Err(NetErr::Limited(_)) | Err(NetErr::Quota(_)) => return crate::fatal(out, 6, "busy"),
            Err(NetErr::Tls(_)) => return crate::fatal(out, 4, "clock"),
            Err(NetErr::Transport(_)) => return crate::fatal(out, 3, "offline"),
            Err(_) => return crate::fatal(out, 3, "down"),
        }
    }
    crate::fatal(out, 2, "noart")
}

// ---- edits (hold the lock) ---------------------------------------------------

fn art_files(media_sys: &Path, kinds: u8, rel_stem: &str, pending: bool) -> Vec<PathBuf> {
    let mut v = Vec::new();
    for (bit, dir, _) in KINDS {
        if kinds & bit == 0 {
            continue;
        }
        let base = if pending { media_sys.join(".pocket-scraper").join("pending").join(dir) } else { media_sys.join(dir) };
        for ext in ["png", "jpg", "jpeg"] {
            let p = art::with_ext(&base.join(rel_stem), ext);
            if p.is_file() {
                v.push(p);
            }
        }
    }
    v
}

fn remove_files(files: &[PathBuf], dry: bool) -> (u64, u64) {
    let (mut n, mut b) = (0, 0);
    for f in files {
        b += fs::metadata(f).map(|m| m.len()).unwrap_or(0);
        n += 1;
        if !dry {
            let _ = fs::remove_file(f);
        }
    }
    (n, b)
}

/// Moves pending art to the wall's folders; returns the cover's extension.
fn accept_one(media_sys: &Path, kinds: u8, rel_stem: &str, dry: bool) -> Option<String> {
    let mut cover_ext = None;
    for (bit, dir, _) in KINDS {
        if kinds & bit == 0 {
            continue;
        }
        for src in art_files(media_sys, bit, rel_stem, true) {
            let ext = src.extension().and_then(|e| e.to_str()).unwrap_or("jpg").to_string();
            let dst_stem = media_sys.join(dir).join(rel_stem);
            if !dry {
                if let Some(d) = dst_stem.parent() {
                    let _ = fs::create_dir_all(d);
                }
                for old in ["png", "jpg", "jpeg"] {
                    let _ = fs::remove_file(art::with_ext(&dst_stem, old));
                }
                if fs::rename(&src, art::with_ext(&dst_stem, &ext)).is_err() {
                    continue;
                }
            }
            if bit == results::K_COVER {
                cover_ext = Some(ext);
            }
        }
    }
    cover_ext
}

fn auto_name(folder: &str, stem: &str) -> String {
    if arcade::is_arcade(folder) {
        if let Some(t) = arcade::Names::load().and_then(|n| n.title(stem).map(str::to_string)) {
            return names::move_article(&names::split_tags(&t).0);
        }
    }
    names::parse_meta(stem).title
}

pub fn edit(args: &Args, ctx: &Ctx, out: &mut Out) -> i32 {
    let Some((root, sd)) = sys_of(args) else { return crate::fatal(out, 2, "no games for this system") };
    let folder = sd.sys.folder;
    let media = paths::media_of(args, &root);
    let media_sys = media.join(folder);
    let mut res = Results::load(&paths::sys_dir(&media, folder));
    let gl = gamelist::primary(&gamelist::candidates(&root, &sd.dir, folder));
    let dry = args.dry_run;
    let mut gl_edits: Vec<(String, &str, Option<String>)> = Vec::new();
    let default_media = args.media_dir.is_none();
    let msg: String;
    match args.cmd {
        crate::cli::Cmd::AcceptAll | crate::cli::Cmd::DeleteArt => {
            let all = args.cmd == crate::cli::Cmd::AcceptAll;
            let (mut n, mut bytes) = (0u64, 0u64);
            let rels: Vec<String> = res.rows.keys().cloned().collect();
            for rel in rels {
                let Some(mut row) = res.get(&rel).cloned() else { continue };
                let rel_stem = rel.rsplit_once('.').map(|(s, _)| s.to_string()).unwrap_or(rel.clone());
                if all {
                    if row.state != State::Check {
                        continue;
                    }
                    if let Some(ext) = accept_one(&media_sys, row.kinds, &rel_stem, dry) {
                        if default_media {
                            gl_edits.push((rel.clone(), "image", Some(paths::our_image_value(folder, &rel_stem, &ext))));
                        }
                    }
                    row.state = State::Found;
                    row.flags &= !F_PENDING;
                    res.set(&rel, row);
                    n += 1;
                } else {
                    if !row.state.ours() {
                        continue;
                    }
                    let (c, b) = remove_files(&[art_files(&media_sys, row.kinds, &rel_stem, false), art_files(&media_sys, row.kinds, &rel_stem, true)].concat(), dry);
                    n += c;
                    bytes += b;
                    if default_media {
                        gl_edits.push((rel.clone(), "image", None));
                    }
                    let keep = row.flags & (F_SKIP | F_NAME_USER);
                    if keep == 0 {
                        res.remove(&rel);
                    } else {
                        let mut r = Row::new(State::New);
                        r.flags = keep;
                        res.set(&rel, r);
                    }
                }
            }
            msg = if all { format!("accepted\t{n}") } else { format!("deleted\t{n}\t{bytes}") };
            if !all && default_media {
                // Only images that point at our own covers are cleared.
                let known = gamelist::known_fields(&[gl.clone()], &HashMap::new());
                gl_edits.retain(|(rel, _, _)| known.get(rel).and_then(|k| k.image.as_deref()).map(|v| v.starts_with(&format!("./../../ES-DE/downloaded_media/{folder}/covers/"))).unwrap_or(false));
            }
        }
        crate::cli::Cmd::Fetch => {
            let Some(rom) = find_rom(&sd, &args.file) else { return crate::fatal(out, 2, "no such game") };
            let job = SysJob::new(sd.sys, media_sys.clone());
            let mask = job.loaded().map(|i| i.mask_of(&args.name)).unwrap_or(0);
            // A name without the wanted kinds still gives the picture it has (the wall shows it).
            let got = match worker::download_all(ctx, &job, &rom.rel_stem, &args.name, mask, false) {
                Ok(None) => worker::download_other(ctx, &job, &rom.rel_stem, &args.name),
                o => o,
            };
            match got {
                Ok(Some((kinds, bytes, cover))) => {
                    let mut r = Row::new(State::Manual);
                    r.flags = res.get(&rom.rel).map(|o| o.flags & (F_NAME_USER)).unwrap_or(0);
                    (r.score, r.source, r.art, r.kinds, r.bytes) = (100, ctx.src.image_source_id().into(), args.name.clone(), kinds, bytes);
                    // Earlier pending art for this game is no longer needed.
                    remove_files(&art_files(&media_sys, 7, &rom.rel_stem, true), dry);
                    res.set(&rom.rel, r);
                    if let (Some(p), true) = (cover, default_media) {
                        let ext = p.extension().and_then(|e| e.to_str()).unwrap_or("jpg").to_string();
                        gl_edits.push((rom.rel.clone(), "image", Some(paths::our_image_value(folder, &rom.rel_stem, &ext))));
                    }
                    msg = format!("fetched\t{bytes}");
                }
                Ok(None) => return crate::fatal(out, 2, "noart"),
                Err(Outcome::WriteErr(e)) => return crate::fatal(out, 5, &format!("the card can't be written: {e}")),
                Err(Outcome::Err(e)) => return crate::fatal(out, 3, &e.to_string()),
                Err(_) => return crate::fatal(out, 3, "download failed"),
            }
        }
        _ => {
            let Some(rom) = find_rom(&sd, &args.file) else { return crate::fatal(out, 2, "no such game") };
            let mut row = res.get(&rom.rel).cloned().unwrap_or_else(|| Row::new(State::New));
            let op = args.set_op.clone().unwrap_or(SetOp::Skip(false));
            match op {
                SetOp::Accept => {
                    if row.state != State::Check {
                        return crate::fatal(out, 1, "nothing to accept");
                    }
                    if let Some(ext) = accept_one(&media_sys, row.kinds, &rom.rel_stem, dry) {
                        if default_media {
                            gl_edits.push((rom.rel.clone(), "image", Some(paths::our_image_value(folder, &rom.rel_stem, &ext))));
                        }
                    }
                    row.state = State::Found;
                    row.flags &= !F_PENDING;
                    msg = "accepted\t1".into();
                }
                SetOp::Reject => {
                    remove_files(&art_files(&media_sys, 7, &rom.rel_stem, true), dry);
                    row.state = State::Miss;
                    row.flags &= !(F_PENDING | results::F_REGION | results::F_VERSION);
                    (row.kinds, row.bytes, row.time) = (0, 0, results::now());
                    msg = "rejected\t1".into();
                }
                SetOp::Title(t) if !t.trim().is_empty() => {
                    let t: String = t.trim().chars().take(80).collect();
                    gl_edits.push((rom.rel.clone(), "name", Some(t)));
                    row.flags |= F_NAME_USER;
                    msg = "title\tset".into();
                }
                SetOp::Title(_) | SetOp::ClearTitle => {
                    gl_edits.push((rom.rel.clone(), "name", Some(auto_name(folder, &rom.stem))));
                    row.flags &= !F_NAME_USER;
                    msg = "title\treset".into();
                }
                SetOp::Skip(on) => {
                    if on {
                        row.flags |= F_SKIP;
                    } else {
                        row.flags &= !F_SKIP;
                    }
                    msg = format!("skip\t{}", on as u8);
                }
                SetOp::RemoveArt => {
                    if !row.state.ours() {
                        return crate::fatal(out, 1, "this art was not downloaded by PocketOS");
                    }
                    let (n, b) = remove_files(&[art_files(&media_sys, row.kinds, &rom.rel_stem, false), art_files(&media_sys, row.kinds, &rom.rel_stem, true)].concat(), dry);
                    let known = gamelist::known_fields(&[gl.clone()], &HashMap::new());
                    if known.get(&rom.rel).and_then(|k| k.image.as_deref()).map(|v| v.starts_with(&format!("./../../ES-DE/downloaded_media/{folder}/covers/"))).unwrap_or(false) {
                        gl_edits.push((rom.rel.clone(), "image", None));
                    }
                    row = Row { flags: (row.flags & F_NAME_USER) | F_SKIP, ..Row::new(State::New) };
                    msg = format!("removed\t{n}\t{b}");
                }
            }
            res.set(&rom.rel, row);
        }
    }
    if !dry {
        if let Err(e) = res.save() {
            return crate::fatal(out, 5, &format!("the card can't be written: {e}"));
        }
        if !gl_edits.is_empty() {
            if let Err(e) = gamelist::edit_many(&gl, &gl_edits, false) {
                eprintln!("pocket-scraper: {}: {e}", gl.display());
            }
        }
    }
    let parts: Vec<&str> = std::iter::once("ok").chain(msg.split('\t')).collect();
    out.emit(&parts);
    0
}
