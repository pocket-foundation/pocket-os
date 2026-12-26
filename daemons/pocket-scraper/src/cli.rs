// SPDX-License-Identifier: AGPL-3.0-only
//! Argument parsing, the progress line writer and signal handling.

use std::fs::File;
use std::io::{self, Write};
use std::os::fd::FromRawFd;
use std::path::PathBuf;
use std::sync::atomic::{AtomicBool, AtomicU8, Ordering};
use std::sync::{Arc, OnceLock};

const USAGE: &str = "\
usage: pocket-scraper [run|status|search|preview|fetch|set|accept-all|delete-art|job] --root <roms dir> [options]

Game art for PocketOS (docs/ux/scraper.md): box art, screenshots and title screens
from libretro-thumbnails, names and details from libretro-database. One-shot: run it when the
user asks. Progress goes to stdout or --progress-fd as tab-separated lines
(first line \"proto 2\").

common:
  --root DIR           ES-DE roms folder (e.g. /mnt/SD1/roms); repeatable
  --system NAME        ES-DE system folder (gba, snes, ...); repeatable for run
  --media-dir DIR      default: <root>/../ES-DE/downloaded_media
  --mirror URL         thumbnails.libretro.com-style server (images + listing)
  --index-url URL      art list template ({repo} = libretro system, e.g.
                       https://host/art-index-{repo}.tsv.gz); skips other lists
  --progress-fd N      write progress lines to fd N instead of stdout
  --lock FILE          default /run/pocketos/pocket-scraper.lock
  --dry-run            no downloads, no writes
run (default):
  --kinds LIST         covers,screenshots,titlescreens (default covers)
  --scope S            missing (default) | retry (also not found) | replace
                       | details (year, maker, genre, players where missing; no art)
                       | details-all (every game again, from a new game list; no art)
  --with-details       missing / retry: also games that only lack details
  --size S             compact (default)
  --exclude-system N   repeatable
  --no-metadata        do not touch gamelist.xml names / region / revision
  --job FILE           default <root>/../ES-DE/.pocket-scraper/job.txt
  --resume             continue the plan saved in the job file
  --only-file SYS/REL  one game through the normal matcher
  --no-stage-unsure    similar-name art goes straight to the wall (default: held back)
  legacy: --kind K, --force (= --scope replace), --retry-misses (= --scope retry)
status                 per-system counts (no network); writes summary.tsv
search --system S --query TEXT [--for REL] [--limit 60]
preview --system S --name ART --out FILE [--kinds K]
fetch --system S --file REL --name ART [--kinds LIST]
set --system S --file REL (--accept|--reject|--title T|--clear-title|--skip on|off|--remove-art)
accept-all --system S
delete-art --system S
job --clear            forget the saved job (art already downloaded is kept)
  scraper.conf: <root>/../.pocketos/scraper.conf (or $POCKET_SCRAPER_CONF), see conf.rs
  --version, --help";

#[derive(Clone, Copy, PartialEq, Eq, Debug)]
pub enum Cmd {
    Run,
    Status,
    Search,
    Preview,
    Fetch,
    Set,
    AcceptAll,
    DeleteArt,
    Job,
}

#[derive(Clone, Copy, PartialEq, Eq, Debug)]
pub enum Scope {
    Missing,
    Retry,
    Replace,
    /// Details only, where missing.
    Details,
    /// Details only, every game, overwriting older ones.
    DetailsAll,
}

impl Scope {
    pub fn as_str(self) -> &'static str {
        match self {
            Scope::Missing => "missing",
            Scope::Retry => "retry",
            Scope::Replace => "replace",
            Scope::Details => "details",
            Scope::DetailsAll => "details-all",
        }
    }
    pub fn parse(s: &str) -> Option<Scope> {
        [Scope::Missing, Scope::Retry, Scope::Replace, Scope::Details, Scope::DetailsAll].into_iter().find(|x| x.as_str() == s)
    }
    pub fn art(self) -> bool {
        !matches!(self, Scope::Details | Scope::DetailsAll)
    }
}

#[derive(Clone, Debug, PartialEq, Eq)]
pub enum SetOp {
    Accept,
    Reject,
    Title(String),
    ClearTitle,
    Skip(bool),
    RemoveArt,
}

pub struct Args {
    pub cmd: Cmd,
    pub roots: Vec<PathBuf>,
    pub systems: Vec<String>,
    pub exclude: Vec<String>,
    /// Bit set of crate::results::K_* kinds.
    pub kinds: u8,
    pub scope: Scope,
    pub with_details: bool,
    pub full_size: bool,
    pub no_metadata: bool,
    pub media_dir: Option<PathBuf>,
    pub mirror: Option<String>,
    pub index_url: Option<String>,
    pub progress_fd: Option<i32>,
    pub dry_run: bool,
    pub job: Option<PathBuf>,
    pub resume: bool,
    pub only_file: Option<String>,
    pub stage_unsure: bool,
    pub lock: Option<PathBuf>,
    pub query: String,
    pub for_file: Option<String>,
    pub limit: usize,
    pub name: String,
    pub out: Option<PathBuf>,
    pub file: String,
    pub set_op: Option<SetOp>,
    pub clear: bool,
}

fn kinds_of(list: &str) -> Result<u8, String> {
    let mut k = 0u8;
    for p in list.split(',').map(str::trim).filter(|p| !p.is_empty()) {
        k |= match p {
            "covers" | "boxart" => crate::results::K_COVER,
            "screenshots" | "snap" => crate::results::K_SNAP,
            "titlescreens" | "title" => crate::results::K_TITLE,
            x => return Err(format!("unknown kind {x}")),
        };
    }
    if k == 0 {
        return Err("--kinds needs at least one kind".into());
    }
    Ok(k)
}

pub fn parse() -> Result<Args, String> {
    parse_from(std::env::args().skip(1).collect())
}

pub fn parse_from(argv: Vec<String>) -> Result<Args, String> {
    let mut a = Args {
        cmd: Cmd::Run,
        roots: Vec::new(),
        systems: Vec::new(),
        exclude: Vec::new(),
        kinds: crate::results::K_COVER,
        scope: Scope::Missing,
        with_details: false,
        full_size: false,
        no_metadata: false,
        media_dir: None,
        mirror: None,
        index_url: None,
        progress_fd: None,
        dry_run: false,
        job: None,
        resume: false,
        only_file: None,
        stage_unsure: true,
        lock: None,
        query: String::new(),
        for_file: None,
        limit: 60,
        name: String::new(),
        out: None,
        file: String::new(),
        set_op: None,
        clear: false,
    };
    let mut it = argv.into_iter().peekable();
    if let Some(first) = it.peek() {
        let c = match first.as_str() {
            "run" => Some(Cmd::Run),
            "status" => Some(Cmd::Status),
            "search" => Some(Cmd::Search),
            "preview" => Some(Cmd::Preview),
            "fetch" => Some(Cmd::Fetch),
            "set" => Some(Cmd::Set),
            "accept-all" => Some(Cmd::AcceptAll),
            "delete-art" => Some(Cmd::DeleteArt),
            "job" => Some(Cmd::Job),
            _ => None,
        };
        if let Some(c) = c {
            a.cmd = c;
            it.next();
        }
    }
    while let Some(arg) = it.next() {
        let mut val = |name: &str| it.next().ok_or_else(|| format!("{name} needs a value\n\n{USAGE}"));
        match arg.as_str() {
            "--root" => a.roots.push(PathBuf::from(val("--root")?)),
            "--system" => a.systems.push(val("--system")?),
            "--exclude-system" => a.exclude.push(val("--exclude-system")?),
            "--kind" | "--kinds" => a.kinds = kinds_of(&val("--kinds")?)?,
            "--scope" => {
                let s = val("--scope")?;
                a.scope = Scope::parse(&s).ok_or_else(|| format!("unknown --scope {s}"))?;
            }
            "--size" => match val("--size")?.as_str() {
                "compact" => a.full_size = false,
                "full" if crate::art::FULL_SIZE_ENABLED => a.full_size = true,
                "full" => return Err("--size full is not part of this build".into()),
                s => return Err(format!("unknown --size {s}")),
            },
            "--with-details" => a.with_details = true,
            "--force" => a.scope = Scope::Replace,
            "--retry-misses" => a.scope = Scope::Retry,
            "--no-metadata" => a.no_metadata = true,
            "--media-dir" => a.media_dir = Some(PathBuf::from(val("--media-dir")?)),
            "--mirror" | "--index-url" => {
                let m = val(&arg)?;
                if !m.starts_with("https://") {
                    return Err(format!("{arg} must be an https:// url"));
                }
                if arg == "--mirror" {
                    a.mirror = Some(m);
                } else {
                    a.index_url = Some(m);
                }
            }
            "--progress-fd" => {
                let fd: i32 = val("--progress-fd")?.parse().map_err(|_| "--progress-fd needs a number".to_string())?;
                if fd < 0 {
                    return Err("--progress-fd needs a number".into());
                }
                a.progress_fd = Some(fd);
            }
            "--dry-run" => a.dry_run = true,
            "--job" => a.job = Some(PathBuf::from(val("--job")?)),
            "--resume" => a.resume = true,
            "--only-file" => a.only_file = Some(val("--only-file")?),
            "--stage-unsure" => a.stage_unsure = true,
            "--no-stage-unsure" => a.stage_unsure = false,
            "--lock" => a.lock = Some(PathBuf::from(val("--lock")?)),
            "--query" => a.query = val("--query")?,
            "--for" => a.for_file = Some(val("--for")?),
            "--limit" => a.limit = val("--limit")?.parse().map_err(|_| "--limit needs a number".to_string())?,
            "--name" => a.name = val("--name")?,
            "--out" => a.out = Some(PathBuf::from(val("--out")?)),
            "--file" => a.file = val("--file")?,
            "--accept" => a.set_op = Some(SetOp::Accept),
            "--reject" => a.set_op = Some(SetOp::Reject),
            "--title" => a.set_op = Some(SetOp::Title(val("--title")?)),
            "--clear-title" => a.set_op = Some(SetOp::ClearTitle),
            "--skip" => {
                a.set_op = Some(SetOp::Skip(match val("--skip")?.as_str() {
                    "on" | "1" => true,
                    "off" | "0" => false,
                    s => return Err(format!("--skip takes on or off, not {s}")),
                }))
            }
            "--remove-art" => a.set_op = Some(SetOp::RemoveArt),
            "--clear" => a.clear = true,
            "--version" | "-V" => return Err(format!("pocket-scraper {}", env!("CARGO_PKG_VERSION"))),
            "--help" | "-h" => return Err(format!("pocket-scraper {}\n{USAGE}", env!("CARGO_PKG_VERSION"))),
            x => return Err(format!("unknown argument {x}\n\n{USAGE}")),
        }
    }
    if a.roots.is_empty() {
        return Err(format!("--root is required\n\n{USAGE}"));
    }
    a.limit = a.limit.clamp(1, 200);
    let need_sys = matches!(a.cmd, Cmd::Search | Cmd::Preview | Cmd::Fetch | Cmd::Set | Cmd::AcceptAll | Cmd::DeleteArt);
    if need_sys && a.systems.len() != 1 {
        return Err(format!("this command needs exactly one --system\n\n{USAGE}"));
    }
    match a.cmd {
        Cmd::Search if a.query.trim().is_empty() => return Err("search needs --query".into()),
        Cmd::Preview if a.name.is_empty() || a.out.is_none() => return Err("preview needs --name and --out".into()),
        Cmd::Fetch if a.name.is_empty() || a.file.is_empty() => return Err("fetch needs --file and --name".into()),
        Cmd::Set if a.file.is_empty() || a.set_op.is_none() => return Err("set needs --file and one change".into()),
        Cmd::Job if !a.clear => return Err("job needs --clear".into()),
        _ => {}
    }
    Ok(a)
}

/// Line-buffered progress writer (stdout or an inherited fd). Fields are joined
/// with TAB; tabs and newlines inside a field become spaces.
pub struct Out {
    w: Box<dyn Write>,
    broken: bool,
}

impl Out {
    pub fn new(fd: Option<i32>) -> Out {
        let w: Box<dyn Write> = match fd {
            // SAFETY: the caller handed us this descriptor for exclusive use (--progress-fd).
            Some(fd) if fd > 2 => Box::new(unsafe { File::from_raw_fd(fd) }),
            Some(2) => Box::new(io::stderr()),
            _ => Box::new(io::stdout()),
        };
        Out { w, broken: false }
    }

    pub fn emit(&mut self, fields: &[&str]) {
        if self.broken {
            return;
        }
        let clean: Vec<String> = fields.iter().map(|f| f.chars().map(|c| if c == '\n' || c == '\r' || c == '\t' { ' ' } else { c }).collect()).collect();
        if writeln!(self.w, "{}", clean.join("\t")).and_then(|_| self.w.flush()).is_err() {
            self.broken = true;
        }
    }

    /// The reader (UI) closed its end.
    pub fn broken(&self) -> bool {
        self.broken
    }
}

static CANCEL: OnceLock<Arc<AtomicBool>> = OnceLock::new();
/// 1 = SIGINT (the user paused / stopped), 2 = SIGTERM / SIGHUP (the system paused).
static BY: AtomicU8 = AtomicU8::new(0);

extern "C" fn on_signal(sig: libc::c_int) {
    BY.store(if sig == libc::SIGINT { 1 } else { 2 }, Ordering::Relaxed);
    if let Some(c) = CANCEL.get() {
        c.store(true, Ordering::Relaxed);
    }
}

/// Who asked for the stop: "user" (SIGINT), "system" (SIGTERM / SIGHUP) or "".
pub fn stopped_by() -> &'static str {
    match BY.load(Ordering::Relaxed) {
        1 => "user",
        2 => "system",
        _ => "",
    }
}

/// SIGTERM / SIGINT / SIGHUP request a clean stop (in-flight files finish or are
/// discarded, results and names of finished games are still written). SIGPIPE is
/// ignored so a closed progress pipe shows up as a write error instead.
pub fn install_signals(cancel: Arc<AtomicBool>) {
    let _ = CANCEL.set(cancel);
    // SAFETY: plain sigaction with an async-signal-safe handler (atomic stores).
    unsafe {
        let mut sa: libc::sigaction = std::mem::zeroed();
        sa.sa_sigaction = on_signal as extern "C" fn(libc::c_int) as usize;
        sa.sa_flags = 0;
        libc::sigemptyset(&mut sa.sa_mask);
        for sig in [libc::SIGTERM, libc::SIGINT, libc::SIGHUP] {
            libc::sigaction(sig, &sa, std::ptr::null_mut());
        }
        libc::signal(libc::SIGPIPE, libc::SIG_IGN);
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    fn p(v: &[&str]) -> Result<Args, String> {
        parse_from(v.iter().map(|s| s.to_string()).collect())
    }

    #[test]
    fn subcommands() {
        let a = p(&["--root", "/r", "--force"]).unwrap();
        assert_eq!(a.cmd, Cmd::Run);
        assert_eq!(a.scope, Scope::Replace);
        let a = p(&["set", "--root", "/r", "--system", "snes", "--file", "A.sfc", "--skip", "on"]).unwrap();
        assert_eq!(a.set_op, Some(SetOp::Skip(true)));
        assert!(p(&["search", "--root", "/r", "--system", "snes"]).is_err());
        let a = p(&["run", "--root", "/r", "--kinds", "covers,titlescreens"]).unwrap();
        assert_eq!(a.kinds, crate::results::K_COVER | crate::results::K_TITLE);
        assert!(p(&["run", "--root", "/r", "--size", "full"]).is_err());
        let a = p(&["run", "--root", "/r", "--scope", "details-all"]).unwrap();
        assert!(a.scope == Scope::DetailsAll && !a.scope.art() && !a.with_details);
        assert!(p(&["run", "--root", "/r", "--scope", "all"]).is_err());
    }
}
