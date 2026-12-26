// SPDX-License-Identifier: AGPL-3.0-only
//! Where art lists and images come from (libretro-thumbnails).
//!
//! Art list sources, first that works wins (per system, once per process):
//!   1. `--index-url` template ({repo} = libretro system repo name), if given;
//!   2. `--mirror` autoindex listing (thumbnails.libretro.com layout), if given;
//!   3. the per-system index file published with each PocketOS release
//!      (RELEASE_INDEX; release downloads are not API rate limited);
//!   4. the GitHub tree API (about 60 requests an hour without an account:
//!      1 root call + 1 per kind; a used-up quota becomes `Wait(reset time)`).
//! Lists are cached on the card for 14 days; a stale cache is still used when
//! every source fails.
//!
//! Images: GitHub raw (`libretro-github`) by default, or the mirror (`libretro`).

use std::path::Path;
use std::sync::atomic::Ordering;

use crate::index::{self, Index, CACHE_TTL};
use crate::net::{encode_segment, Net, NetErr};
use crate::results::KINDS;
use crate::systems::System;

pub const RELEASE_INDEX: &str = "https://github.com/pocket-foundation/pocket-os-releases/releases/latest/download/art-index-{repo}.tsv.gz";
const API: &str = "https://api.github.com/repos/libretro-thumbnails";

pub struct Sources {
    pub index_url: Option<String>,
    pub mirror: Option<String>,
}

pub enum Got {
    Index(Index),
    /// No list: the API quota is used up until this unix time.
    Wait(u64),
    None,
}

impl Sources {
    /// Source id stored in results rows for images fetched with these settings.
    pub fn image_source_id(&self) -> &'static str {
        if self.mirror.is_some() {
            "libretro"
        } else {
            "libretro-github"
        }
    }

    pub fn image_url(&self, sys: &System, kind_dir: &str, name: &str) -> String {
        let file = format!("{}.png", encode_segment(name));
        match &self.mirror {
            Some(base) => format!("{}/{}/{}/{file}", base.trim_end_matches('/'), encode_segment(sys.libretro), kind_dir),
            None => format!("https://raw.githubusercontent.com/libretro-thumbnails/{}/HEAD/{}/{file}", sys.repo(), kind_dir),
        }
    }

    /// Cached list if fresh and covering `kinds`, else the network (when `net`), else
    /// a stale cache.
    pub fn load(&self, n: &Net, sys: &System, cache: &Path, kinds: u8, net: bool, dry_run: bool, cancel: &std::sync::atomic::AtomicBool) -> Got {
        let covers = |i: &Index| -> bool {
            let k: u8 = i.meta("kinds").parse().unwrap_or(7);
            k & kinds == kinds
        };
        if let Some(i) = Index::load_file(cache, Some(CACHE_TTL)) {
            if covers(&i) {
                return Got::Index(i);
            }
        }
        let stale = Index::load_file(cache, None);
        if !net || cancel.load(Ordering::Relaxed) {
            return stale.map(Got::Index).unwrap_or(Got::None);
        }
        let etag = stale.as_ref().map(|i| i.meta("etag").to_string()).unwrap_or_default();
        let mut wait = None;
        let mut got: Option<(Index, &'static str, String, u8)> = None;
        if let Some(t) = &self.index_url {
            got = from_index_file(n, &t.replace("{repo}", &sys.repo()), "").map(|(i, e)| (i, "index-url", e, 7));
        } else {
            if let Some(m) = &self.mirror {
                got = from_autoindex(n, m, sys, kinds).map(|i| (i, "mirror", String::new(), kinds));
            }
            if got.is_none() {
                match from_index_file_cond(n, &RELEASE_INDEX.replace("{repo}", &sys.repo()), &etag) {
                    Cond::Fresh(i, e) => got = Some((i, "release", e, 7)),
                    Cond::NotModified => {
                        if let Some(i) = stale {
                            if !dry_run {
                                let _ = resave(&i, cache);
                            }
                            return Got::Index(i);
                        }
                    }
                    Cond::Failed => {}
                }
            }
            if got.is_none() {
                match from_api(n, sys, kinds) {
                    Ok(i) => got = Some((i, "github-api", String::new(), kinds)),
                    Err(NetErr::Quota(t)) => wait = Some(t.unwrap_or_else(|| crate::results::now() + 3600)),
                    Err(_) => {}
                }
            }
        }
        if let Some((i, src, etag, k)) = got {
            if !dry_run {
                let gen = crate::results::now().to_string();
                let ks = k.to_string();
                let _ = i.save(cache, &[("repo", &sys.repo()), ("source", src), ("etag", &etag), ("kinds", &ks), ("fetched", &gen)]);
            }
            return Got::Index(i);
        }
        let stale = Index::load_file(cache, None);
        match (stale, wait) {
            (Some(i), _) => Got::Index(i),
            (None, Some(t)) => Got::Wait(t),
            _ => Got::None,
        }
    }
}

fn resave(i: &Index, cache: &Path) -> std::io::Result<()> {
    let meta: Vec<(String, String)> = i.meta.iter().filter(|(k, _)| k != "fetched").cloned().collect();
    let gen = crate::results::now().to_string();
    let mut m: Vec<(&str, &str)> = meta.iter().map(|(k, v)| (k.as_str(), v.as_str())).collect();
    m.push(("fetched", &gen));
    i.save(cache, &m)
}

enum Cond {
    Fresh(Index, String),
    NotModified,
    Failed,
}

fn from_index_file_cond(n: &Net, url: &str, etag: &str) -> Cond {
    let hdr = [("If-None-Match", etag)];
    let r = n.get_with(url, "application/gzip, text/plain, */*", if etag.is_empty() { &[] } else { &hdr });
    match r {
        Ok(resp) if resp.status() == 304 => Cond::NotModified,
        Ok(resp) => {
            let e = resp.header("ETag").unwrap_or("").to_string();
            match index::parse_tsv(resp.into_reader()) {
                Ok(i) if i.len() > 0 => Cond::Fresh(i, e),
                _ => Cond::Failed,
            }
        }
        Err(_) => Cond::Failed,
    }
}

fn from_index_file(n: &Net, url: &str, etag: &str) -> Option<(Index, String)> {
    match from_index_file_cond(n, url, etag) {
        Cond::Fresh(i, e) => Some((i, e)),
        _ => None,
    }
}

/// Apache autoindex of `<base>/<System Name>/<Named_*>/` for each wanted kind.
fn from_autoindex(n: &Net, base: &str, sys: &System, kinds: u8) -> Option<Index> {
    let mut entries = Vec::new();
    for (bit, _, lib) in KINDS {
        if kinds & bit == 0 {
            continue;
        }
        let url = format!("{}/{}/{}/", base.trim_end_matches('/'), encode_segment(sys.libretro), lib);
        let Ok(resp) = n.get(&url, "text/html") else { continue };
        if let Ok(names) = index::parse_autoindex(resp.into_reader()) {
            entries.extend(names.into_iter().map(|nm| (nm, bit)));
        }
    }
    let i = Index::from_entries(entries.into_iter());
    (i.len() > 0).then_some(i)
}

/// GitHub tree API: 1 root call (all three folder ids) + 1 call per wanted kind.
fn from_api(n: &Net, sys: &System, kinds: u8) -> Result<Index, NetErr> {
    let api = format!("{API}/{}/git/trees", sys.repo());
    let accept = "application/vnd.github+json";
    let root = n.get(&format!("{api}/HEAD"), accept)?;
    let dirs = index::parse_tree(root.into_reader(), |p, t| t == "tree" && p.starts_with("Named_")).map_err(|e| NetErr::Transport(e.to_string()))?;
    let mut entries = Vec::new();
    for (bit, _, lib) in KINDS {
        if kinds & bit == 0 {
            continue;
        }
        let Some((_, sha)) = dirs.iter().find(|(p, _)| p == lib) else { continue };
        let tree = n.get(&format!("{api}/{sha}"), accept)?;
        let names = index::parse_tree(tree.into_reader(), |p, t| t == "blob" && p.ends_with(".png")).map_err(|e| NetErr::Transport(e.to_string()))?;
        entries.extend(names.into_iter().map(|(p, _)| (p[..p.len() - 4].to_string(), bit)));
    }
    let i = Index::from_entries(entries.into_iter());
    if i.len() == 0 {
        return Err(NetErr::NotFound);
    }
    Ok(i)
}
