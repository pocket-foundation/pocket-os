// SPDX-License-Identifier: AGPL-3.0-only
//! Per-game lookup + download from libretro-thumbnails (crate::source). The
//! libretro-database list (crate::db) first gives the official name of a file by
//! its CRC32 / disc serial, so an oddly named file still finds its art.

use std::io;
use std::path::{Path, PathBuf};
use std::collections::HashMap;
use std::sync::atomic::{AtomicBool, AtomicU64, Ordering};
use std::sync::{Arc, Mutex};

use crate::art::{self, Fit};
use crate::index::Index;
use crate::names::{self, CHECK, FOUND};
use crate::net::{Net, NetErr};
use crate::results::{State, F_PENDING, KINDS};
use crate::source::{Got, Sources};
use crate::db::{self, Db, Meta};
use crate::systems::System;

pub struct Ctx {
    pub net: Net,
    pub src: Sources,
    pub cancel: Arc<AtomicBool>,
    pub dry_run: bool,
    pub kinds: u8,
    pub fit: Fit,
    pub stage_unsure: bool,
    /// crate::conf::D_* bits written to gamelist.xml (0 = --no-metadata).
    pub details: u8,
    /// Read files (<= romid::HASH_MAX) for their CRC32 ("match by file").
    pub hash: bool,
}

enum Slot {
    NotTried,
    Loaded(Arc<Index>),
    Failed,
}

/// One system being processed: its art list is fetched at most once.
pub struct SysJob {
    pub sys: &'static System,
    /// `<media>/<folder>` (default media root).
    pub media: PathBuf,
    pub cache: PathBuf,
    index: Mutex<Slot>,
    /// Unix time the art list may be fetched again (API quota), 0 = none.
    pub wait: AtomicU64,
    /// libretro-database list of this system (loaded by `run` before the first game).
    pub db: Option<Db>,
    /// Details of the games the list knows, by rel path (art found or not).
    pub metas: Mutex<HashMap<String, Meta>>,
}

#[derive(Debug, Clone)]
pub struct Hit {
    pub state: State,
    pub score: u8,
    pub flags: u8,
    pub art: String,
    pub kinds: u8,
    pub bytes: u64,
    pub source: String,
    /// Cover written to the wall's folder (not pending).
    pub cover: Option<PathBuf>,
}

pub enum Outcome {
    Hit(Hit),
    /// Nothing close. `no_list`: the art list is missing (quota): not recorded, retried later.
    Miss { no_list: bool },
    /// Details only (no art was asked for): whether the game list has any.
    Info(bool),
    Err(NetErr),
    /// Could not write to the card (fatal for the run).
    WriteErr(io::Error),
}

impl SysJob {
    pub fn new(sys: &'static System, media: PathBuf) -> SysJob {
        let cache = media.join(".pocket-scraper").join("art-index.tsv");
        let slot = match Index::load_file(&cache, Some(crate::index::CACHE_TTL)) {
            Some(i) => Slot::Loaded(Arc::new(i)),
            None => Slot::NotTried,
        };
        SysJob { sys, media, cache, index: Mutex::new(slot), wait: AtomicU64::new(0), db: None, metas: Mutex::new(HashMap::new()) }
    }

    pub fn loaded(&self) -> Option<Arc<Index>> {
        match &*self.index.lock().unwrap_or_else(|e| e.into_inner()) {
            Slot::Loaded(i) => Some(i.clone()),
            _ => None,
        }
    }

    /// Loads the list (network allowed) once; other workers wait on the lock meanwhile.
    pub fn ensure(&self, ctx: &Ctx, net: bool) -> Option<Arc<Index>> {
        let mut g = self.index.lock().unwrap_or_else(|e| e.into_inner());
        if let Slot::NotTried = *g {
            *g = match ctx.src.load(&ctx.net, self.sys, &self.cache, ctx.kinds, net, ctx.dry_run, &ctx.cancel) {
                Got::Index(i) => Slot::Loaded(Arc::new(i)),
                Got::Wait(t) => {
                    self.wait.store(t, Ordering::Relaxed);
                    Slot::Failed
                }
                Got::None => Slot::Failed,
            };
        }
        match &*g {
            Slot::Loaded(i) => Some(i.clone()),
            _ => None,
        }
    }

    /// Where art of `kind_dir` for `rel_stem` goes (pending = held back for review).
    pub fn dst(&self, kind_dir: &str, rel_stem: &str, pending: bool) -> PathBuf {
        if pending {
            self.media.join(".pocket-scraper").join("pending").join(kind_dir).join(rel_stem)
        } else {
            self.media.join(kind_dir).join(rel_stem)
        }
    }
}

/// Downloads `name` of one libretro kind; Ok(None) when the server has no such file.
fn try_name(ctx: &Ctx, sys: &System, lib: &str, name: &str, dst: &Path) -> Result<Option<(PathBuf, u64)>, Outcome> {
    if ctx.dry_run {
        return Ok(Some((art::with_ext(dst, "jpg"), 0)));
    }
    match ctx.net.get(&ctx.src.image_url(sys, lib, name), "image/png") {
        Ok(resp) => save(resp.into_reader(), dst, ctx.fit).map(Some),
        Err(NetErr::NotFound) => Ok(None),
        Err(e) => Err(Outcome::Err(e)),
    }
}

pub fn save<R: io::Read>(r: R, dst: &Path, fit: Fit) -> Result<(PathBuf, u64), Outcome> {
    match art::save_fit(r, dst, fit) {
        Ok(path) => {
            let n = std::fs::metadata(&path).map(|m| m.len()).unwrap_or(0);
            Ok((path, n))
        }
        Err(e) if e.kind() == io::ErrorKind::InvalidData => Err(Outcome::Err(NetErr::Transport(e.to_string()))),
        Err(e) => Err(Outcome::WriteErr(e)),
    }
}

fn primary_kind(kinds: u8) -> (u8, &'static str, &'static str) {
    KINDS.iter().copied().find(|(b, _, _)| kinds & b != 0).unwrap_or(KINDS[0])
}

/// Downloads every wanted kind of art name `name` (the primary must exist).
pub fn download_all(ctx: &Ctx, job: &SysJob, rel_stem: &str, name: &str, mask: u8, pending: bool) -> Result<Option<(u8, u64, Option<PathBuf>)>, Outcome> {
    let (pbit, _, _) = primary_kind(ctx.kinds);
    let (mut got, mut bytes, mut cover) = (0u8, 0u64, None);
    for (bit, dir, lib) in KINDS {
        if ctx.kinds & bit == 0 || (mask != 0 && mask & bit == 0) {
            continue;
        }
        match try_name(ctx, job.sys, lib, name, &job.dst(dir, rel_stem, pending))? {
            Some((p, n)) => {
                got |= bit;
                bytes += n;
                if bit == crate::results::K_COVER && !pending {
                    cover = Some(p);
                }
            }
            None if bit == pbit => return Ok(None),
            None => {}
        }
    }
    Ok((got != 0).then_some((got, bytes, cover)))
}

/// For a name that has none of the wanted kinds: the first other picture it has
/// (box art, screenshot, title screen), so a hand-picked match is never empty.
pub fn download_other(ctx: &Ctx, job: &SysJob, rel_stem: &str, name: &str) -> Result<Option<(u8, u64, Option<PathBuf>)>, Outcome> {
    for (bit, dir, lib) in KINDS.iter() {
        if ctx.kinds & bit != 0 {
            continue;
        }
        if let Some((p, n)) = try_name(ctx, job.sys, lib, name, &job.dst(dir, rel_stem, false))? {
            return Ok(Some((*bit, n, (*bit == crate::results::K_COVER).then_some(p))));
        }
    }
    Ok(None)
}

/// The game list's entry for a file; its details are kept for gamelist.xml. Matched
/// by title only (`false`): another release, so its official name is not this file's.
fn look_up<'a>(ctx: &Ctx, job: &'a SysJob, rom: &crate::scan::Rom, rom_path: &Path, alt: Option<&str>) -> Option<(&'a db::Entry, bool)> {
    let (e, exact) = db::find(job.db.as_ref()?, job.sys, rom_path, &rom.stem, alt, ctx.hash && !ctx.dry_run)?;
    let mut m = e.meta();
    if !exact {
        m.name = None;
    }
    job.metas.lock().unwrap_or_else(|x| x.into_inner()).insert(rom.rel.clone(), m);
    Some((e, exact))
}

/// Details of one game, no art.
pub fn details(ctx: &Ctx, job: &SysJob, rom: &crate::scan::Rom, rom_path: &Path, alt: Option<&str>) -> Outcome {
    if job.db.is_none() {
        return Outcome::Err(NetErr::Transport("no game list".into()));
    }
    Outcome::Info(look_up(ctx, job, rom, rom_path, alt).map(|(e, _)| !e.meta().fields.is_empty()).unwrap_or(false))
}

/// Finds and saves art for one game (`alt` = a gamelist or arcade title). A file
/// the game list knows (CRC32, disc serial or exact name) is looked up under its
/// official name first, then under its own file name.
pub fn fetch(ctx: &Ctx, job: &SysJob, rom: &crate::scan::Rom, rom_path: &Path, alt: Option<&str>) -> Outcome {
    let Some((e, exact)) = look_up(ctx, job, rom, rom_path, alt) else { return libretro(ctx, job, rom, alt) };
    if !exact || e.name.eq_ignore_ascii_case(&rom.stem) {
        return libretro(ctx, job, rom, alt);
    }
    let official = crate::scan::Rom { rel: rom.rel.clone(), rel_stem: rom.rel_stem.clone(), stem: e.name.clone() };
    match libretro(ctx, job, &official, None) {
        Outcome::Miss { .. } => libretro(ctx, job, rom, alt),
        o => o,
    }
}

fn libretro(ctx: &Ctx, job: &SysJob, rom: &crate::scan::Rom, alt: Option<&str>) -> Outcome {
    let src = ctx.src.image_source_id().to_string();
    let hit = |score: u8, flags: u8, state: State, art: &str, r: (u8, u64, Option<PathBuf>)| {
        Outcome::Hit(Hit { state, score, flags, art: art.to_string(), kinds: r.0, bytes: r.1, source: src.clone(), cover: r.2 })
    };
    let exact = names::libretro_sanitize(&rom.stem);
    // With a list everything is decided locally: one request per hit, none per miss.
    let idx = match job.loaded() {
        Some(i) => Some(i),
        None => match download_all(ctx, job, &rom.rel_stem, &exact, 0, false) {
            Ok(Some(r)) => return hit(100, 0, State::Found, &exact, r),
            Ok(None) => job.ensure(ctx, true),
            Err(o) => return o,
        },
    };
    if let Some(idx) = idx {
        let m = match names::best_match(&rom.stem, alt, &idx, ctx.kinds, true) {
            Some(m) if m.score >= CHECK => m,
            _ if ctx.dry_run => return Outcome::Miss { no_list: false },
            // A miss is kept for two weeks: never on the word of the saved list alone.
            _ => return match ctx.net.reach(&ctx.src.image_url(job.sys, KINDS[0].2, &exact)) {
                Ok(()) => Outcome::Miss { no_list: false },
                Err(e) => Outcome::Err(e),
            },
        };
        let unsure = m.score < FOUND;
        let pending = unsure && ctx.stage_unsure;
        let mask = idx.mask_of(m.name);
        return match download_all(ctx, job, &rom.rel_stem, m.name, mask, pending) {
            Ok(Some(r)) => hit(m.score, m.flags | if pending { F_PENDING } else { 0 }, if unsure { State::Check } else { State::Found }, m.name, r),
            Ok(None) => Outcome::Miss { no_list: false },
            Err(o) => o,
        };
    }
    // No list (quota, or offline mirror): a few blind variants, most likely first.
    let mut tried = vec![exact];
    let variants = [names::strip_revision(&tried[0]), names::title_with_region(&tried[0]), alt.map(names::libretro_sanitize)];
    for v in variants.into_iter().flatten() {
        if tried.contains(&v) {
            continue;
        }
        match download_all(ctx, job, &rom.rel_stem, &v, 0, false) {
            Ok(Some(r)) => return hit(95, 0, State::Found, &v, r),
            Ok(None) => tried.push(v),
            Err(o) => return o,
        }
    }
    Outcome::Miss { no_list: job.wait.load(Ordering::Relaxed) > 0 }
}
