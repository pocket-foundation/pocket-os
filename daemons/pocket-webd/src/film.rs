// SPDX-License-Identifier: AGPL-3.0-only
//! Films in the browser with another sound track or subtitles than the file
//! starts with (docs/web-companion.md "Films"). ffmpeg repacks the file while it
//! plays: the picture is copied, never converted; the sound is copied when that
//! browser can play it, else FLAC (cheap on this chip), else AAC with the fast
//! coder. The original is only read and nothing is written to the card. Which
//! tracks were chosen is the browser's own business, not kept here.
//!
//! One answer carries everything, so holding back is the browser's reading speed:
//! frames of `kind u8, length u32 (big endian), bytes`; 0 = fragmented mp4, 1 =
//! WebVTT text, 2 = the end as JSON. Times in both are the film's own.
//!
//! A film may be a hostile file: one ffmpeg at a time, low priority, limits on
//! memory and processor time, local files only, only the containers we serve, no
//! shell, no playlists. It ends with its request, with this daemon, with a game.

use crate::state::App;
use serde::Serialize;
use std::os::fd::{AsRawFd, FromRawFd, OwnedFd};
use std::path::{Path, PathBuf};
use std::process::Stdio;
use std::sync::atomic::{AtomicU64, Ordering};
use std::sync::{Arc, Mutex};
use std::time::{Duration, Instant};
use tokio::io::{AsyncReadExt, AsyncWriteExt, DuplexStream};
use tokio::net::unix::pipe::Receiver;
use tokio::process::{Child, Command};
use tokio::sync::Notify;

/// Nobody took anything for this long: paused for a while. The page asks again when it goes on.
const IDLE_MAX: Duration = Duration::from_secs(90);
/// ffmpeg says nothing for this long: stuck in a broken file.
const STUCK_MAX: Duration = Duration::from_secs(30);
const PROBE_MAX: Duration = Duration::from_secs(20);
const MEM_MAX: u64 = 640 << 20; // address space, not what it uses (about 80 MB)
const CPU_MAX: u64 = 3600;
const SUB_FILE_MAX: u64 = 4 << 20;
/// Containers this daemon serves as video; no playlist format may open other files.
const FORMATS: &str = "matroska,webm,mov,mp4,m4a,3gp,3g2,mj2,avi";

#[derive(Serialize, Clone, Debug, PartialEq)]
pub struct Audio {
    /// 1, 2, ... in the file's order.
    pub id: usize,
    pub lang: String,
    pub title: String,
    pub codec: String,
    pub channels: i64,
    pub default: bool,
    #[serde(skip)]
    index: u32,
}

#[derive(Serialize, Clone, Debug, PartialEq)]
pub struct Sub {
    /// "s1", "s2" (inside the film) or "f:<file name>".
    pub id: String,
    pub lang: String,
    pub title: String,
    pub external: bool,
    pub default: bool,
    pub forced: bool,
    /// "text", or "picture" (PGS, VobSub, DVB): only listed.
    pub kind: &'static str,
    #[serde(skip)]
    index: u32,
}

#[derive(Serialize, Clone, Debug, Default, PartialEq)]
pub struct Info {
    pub duration: f64,
    pub video: String,
    pub audio: Vec<Audio>,
    pub subs: Vec<Sub>,
    #[serde(skip)]
    video_index: Option<u32>,
}

struct Running {
    page: String,
    no: u64,
    stop: Arc<Notify>,
}

/// Clears `running` when this one is over, also when its browser left while it still waited for its turn.
struct Over(App, u64);

impl Drop for Over {
    fn drop(&mut self) {
        let mut g = held(&self.0.film.running);
        if g.as_ref().map_or(false, |r| r.no == self.1) {
            *g = None;
        }
    }
}

#[derive(Default)]
pub struct Film {
    running: Mutex<Option<Running>>,
    /// Held while an ffmpeg that repacks lives.
    turn: Arc<tokio::sync::Mutex<()>>,
    probing: tokio::sync::Mutex<()>,
    known: Mutex<Vec<(PathBuf, u64, i64, Info)>>,
    count: AtomicU64,
}

fn held<T>(m: &Mutex<T>) -> std::sync::MutexGuard<'_, T> {
    m.lock().unwrap_or_else(|e| e.into_inner())
}

// ------------------------------------------------------------------ the file

fn channels(s: &str) -> i64 {
    let s = s.trim();
    match s.split('(').next().unwrap_or(s) {
        "mono" => 1,
        "stereo" | "downmix" => 2,
        "quad" => 4,
        w => match w.split_once('.') {
            Some((a, b)) if a.len() == 1 && b.len() == 1 => a.parse::<i64>().unwrap_or(0) + b.parse::<i64>().unwrap_or(0),
            _ => s.strip_suffix(" channels").and_then(|n| n.parse().ok()).unwrap_or(0),
        },
    }
}

fn clock(s: &str) -> Option<f64> {
    s.trim().split(':').try_fold(0.0, |a, p| Some(a * 60.0 + p.replace(',', ".").parse::<f64>().ok().filter(|v| *v >= 0.0)?))
}

/// What `ffmpeg -i` prints about a file (the image has no ffprobe).
pub fn parse_info(text: &str) -> Info {
    let mut v = Info::default();
    let mut last = ' ';
    for l in text.lines() {
        let t = l.trim_start();
        if let Some(d) = t.strip_prefix("Duration: ") {
            v.duration = d.split(',').next().and_then(clock).unwrap_or(0.0);
            continue;
        }
        if let Some((k, val)) = t.split_once(':') {
            if k.trim() == "title" {
                let val: String = val.trim().chars().take(120).collect();
                match last {
                    'a' => v.audio.last_mut().into_iter().for_each(|a| a.title = val.clone()),
                    's' => v.subs.last_mut().into_iter().for_each(|s| s.title = val.clone()),
                    _ => {}
                }
                continue;
            }
        }
        let Some((head, rest)) = t.strip_prefix("Stream #0:").and_then(|r| r.split_once(": ")) else { continue };
        let Ok(index) = head.chars().take_while(char::is_ascii_digit).collect::<String>().parse::<u32>() else { continue };
        let lang = head.split_once('(').map_or("", |x| x.1.trim_end_matches(')')).to_string();
        let lang = if lang == "und" { String::new() } else { lang };
        let Some((kind, desc)) = rest.split_once(": ") else { continue };
        let codec = desc.split([' ', ',']).next().unwrap_or("").to_string();
        let (default, forced) = (desc.contains("(default)"), desc.contains("(forced)"));
        last = ' ';
        match kind {
            "Video" if v.video_index.is_none() && !desc.contains("(attached pic)") => (v.video, v.video_index) = (codec, Some(index)),
            "Audio" if v.audio.len() < 64 => {
                last = 'a';
                let ch = desc.split(", ").nth(2).map_or(0, channels);
                v.audio.push(Audio { id: v.audio.len() + 1, lang, title: String::new(), codec, channels: ch, default, index });
            }
            "Subtitle" if v.subs.len() < 64 => {
                last = 's';
                let text = ["subrip", "ass", "ssa", "webvtt", "mov_text", "text"].contains(&codec.as_str());
                let kind = if text { "text" } else { "picture" };
                v.subs.push(Sub { id: format!("s{}", v.subs.len() + 1), lang, title: String::new(), external: false, default, forced, kind, index });
            }
            _ => {}
        }
    }
    v
}

/// Subtitle files beside a film, by the handheld's rule (mpv sub-auto=fuzzy: the name holds the film's).
pub fn sidecars(film: &Path) -> Vec<Sub> {
    let (Some(dir), Some(stem)) = (film.parent(), film.file_stem()) else { return Vec::new() };
    let stem = stem.to_string_lossy().trim().to_lowercase();
    let mut names: Vec<String> = std::fs::read_dir(dir)
        .into_iter()
        .flatten()
        .flatten()
        .take(10_000)
        .filter_map(|e| e.file_name().into_string().ok())
        .filter(|n| !n.starts_with('.') && ["srt", "ass", "ssa", "vtt", "sub", "sup"].contains(&crate::media::ext_of(n).as_str()))
        .filter(|n| n.to_lowercase().contains(&stem))
        .collect();
    names.sort_by_key(|n| n.to_lowercase());
    let one = |n: String| {
        let (ext, low) = (crate::media::ext_of(&n), n.to_lowercase());
        let tail = low.find(&stem).map_or("", |i| &low[i + stem.len()..]);
        let parts: Vec<&str> = tail.split(['.', ' ', '_', '-', '(', ')', '[', ']']).filter(|p| !p.is_empty() && *p != ext).collect();
        let lang = parts.iter().find(|p| (2..=3).contains(&p.len()) && p.bytes().all(|b| b.is_ascii_lowercase())).map_or("", |p| *p);
        let kind = if ["sub", "sup"].contains(&ext.as_str()) { "picture" } else { "text" };
        Sub { id: format!("f:{n}"), lang: lang.into(), forced: parts.contains(&"forced"), title: n, external: true, default: false, kind, index: 0 }
    };
    names.into_iter().take(40).map(one).collect()
}

/// Start, end, text.
#[derive(Serialize, Clone, Debug, PartialEq)]
pub struct Cue(pub f64, pub f64, pub String);

fn text_of(b: &[u8]) -> String {
    let wide = |r: &[u8], f: fn([u8; 2]) -> u16| String::from_utf16_lossy(&r.chunks_exact(2).map(|c| f([c[0], c[1]])).collect::<Vec<_>>());
    match b {
        [0xef, 0xbb, 0xbf, r @ ..] => String::from_utf8_lossy(r).into_owned(),
        [0xff, 0xfe, r @ ..] => wide(r, u16::from_le_bytes),
        [0xfe, 0xff, r @ ..] => wide(r, u16::from_be_bytes),
        _ => String::from_utf8(b.to_vec()).unwrap_or_else(|_| b.iter().map(|c| *c as char).collect()), // latin 1
    }
}

fn no_braces(s: &str) -> String {
    let mut skip = false;
    s.chars()
        .filter(|c| {
            let was = skip;
            skip = *c == '{' || (skip && *c != '}');
            !skip && !was
        })
        .collect()
}

/// .srt and .vtt (a line with `-->`, then text up to an empty line), .ass and .ssa (Dialogue lines).
pub fn cues(bytes: &[u8], ass: bool) -> Vec<Cue> {
    let text = text_of(bytes).replace("\r\n", "\n").replace('\r', "\n");
    let mut out: Vec<Cue> = Vec::new();
    if ass {
        let mut cols: Vec<String> = Vec::new();
        for l in text.lines() {
            if let Some(f) = l.strip_prefix("Format:") {
                cols = f.split(',').map(|c| c.trim().to_lowercase()).collect();
            }
            let Some(d) = l.strip_prefix("Dialogue:") else { continue };
            let at = |n: &str, or: usize| cols.iter().position(|c| c == n).unwrap_or(or);
            let (s, e, t) = (at("start", 1), at("end", 2), at("text", 9));
            let f: Vec<&str> = d.splitn(t + 1, ',').collect();
            if let (Some(a), Some(b), Some(x)) = (f.get(s).and_then(|v| clock(v)), f.get(e).and_then(|v| clock(v)), f.get(t)) {
                out.push(Cue(a, b, no_braces(x).replace("\\N", "\n").replace("\\n", "\n").replace("\\h", " ")));
            }
        }
    } else {
        let mut it = text.lines();
        while let Some(l) = it.next() {
            let Some((a, b)) = l.split_once("-->") else { continue };
            let (Some(a), Some(b)) = (clock(a), b.split_whitespace().next().and_then(clock)) else { continue };
            let t: Vec<&str> = it.by_ref().take_while(|l| !l.trim().is_empty()).collect();
            out.push(Cue(a, b, t.join("\n")));
        }
    }
    out.retain(|c| c.1 > c.0 && !c.2.trim().is_empty());
    out.sort_by(|a, b| a.0.total_cmp(&b.0));
    out.truncate(20_000);
    out
}

pub fn read_cues(p: &Path) -> Option<Vec<Cue>> {
    let m = std::fs::metadata(p).ok()?;
    if !m.is_file() || m.len() > SUB_FILE_MAX {
        return None;
    }
    Some(cues(&std::fs::read(p).ok()?, ["ass", "ssa"].contains(&crate::media::ext_of(&p.to_string_lossy()).as_str())))
}

// ------------------------------------------------------------------- ffmpeg

/// `vtt` becomes its descriptor 3.
fn command(app: &App, vtt: Option<&OwnedFd>) -> Command {
    let ff = &app.cfg.ffmpeg;
    let mut c = Command::new(&ff[0]);
    c.args(&ff[1..]).args(["-hide_banner", "-nostdin", "-protocol_whitelist", "file,pipe", "-format_whitelist", FORMATS]);
    c.env_clear().env("MALLOC_ARENA_MAX", "2").current_dir("/").stdin(Stdio::null()).kill_on_drop(true);
    let (vtt, me) = (vtt.map(|f| f.as_raw_fd()), std::process::id() as i32);
    // SAFETY: only async-signal-safe calls between fork and exec.
    unsafe {
        c.pre_exec(move || {
            let lim = |what, v: u64| {
                let l = libc::rlimit { rlim_cur: v as libc::rlim_t, rlim_max: v as libc::rlim_t };
                libc::setrlimit(what, &l)
            };
            lim(libc::RLIMIT_AS, MEM_MAX);
            lim(libc::RLIMIT_CPU, CPU_MAX);
            lim(libc::RLIMIT_FSIZE, 0); // it never writes a file
            lim(libc::RLIMIT_CORE, 0);
            libc::setpriority(libc::PRIO_PROCESS, 0, 10);
            #[cfg(target_os = "linux")]
            libc::prctl(libc::PR_SET_PDEATHSIG, libc::SIGKILL);
            if libc::getppid() != me {
                return Err(std::io::ErrorKind::Other.into()); // this daemon died in between
            }
            match vtt {
                Some(3) => {
                    libc::fcntl(3, libc::F_SETFD, 0);
                }
                Some(fd) if libc::dup2(fd, 3) < 0 => return Err(std::io::Error::last_os_error()),
                _ => {}
            }
            Ok(())
        });
    }
    c
}

fn input(p: &Path) -> std::ffi::OsString {
    let mut s = std::ffi::OsString::from("file:");
    s.push(p);
    s
}

pub struct Want {
    pub page: String,
    pub at: f64,
    /// 0 = no sound.
    pub audio: usize,
    /// "" = none, else "s<n>".
    pub sub: String,
    /// Sound this browser plays inside mp4: "aac", "flac", "mp3", "ac3", "eac3", "opus".
    pub can: Vec<String>,
}

impl Film {
    /// The tracks inside a film. `None` = ffmpeg can't read it (or isn't there).
    pub async fn info(&self, app: &App, p: &Path) -> Option<Info> {
        let m = std::fs::metadata(p).ok()?;
        let key = (m.len(), std::os::unix::fs::MetadataExt::mtime(&m));
        let _one = self.probing.lock().await;
        if let Some(k) = held(&self.known).iter().find(|k| k.0 == p && (k.1, k.2) == key) {
            return Some(k.3.clone());
        }
        let mut c = command(app, None);
        c.arg("-i").arg(input(p)).stdout(Stdio::null()).stderr(Stdio::piped());
        let mut child = c.spawn().map_err(|e| eprintln!("pocket-webd: ffmpeg: {e}")).ok()?;
        let mut text = Vec::new();
        let err = child.stderr.take()?;
        let _ = tokio::time::timeout(PROBE_MAX, err.take(256 * 1024).read_to_end(&mut text)).await;
        let _ = child.kill().await;
        let v = parse_info(&String::from_utf8_lossy(&text));
        v.video_index?;
        let mut g = held(&self.known);
        g.retain(|k| k.0 != p);
        g.insert(0, (p.to_path_buf(), key.0, key.1, v.clone()));
        g.truncate(8);
        Some(v)
    }

    /// Repacks from `at` on. The answer's body, or why not. The same page asking
    /// again ends its older one; another page has to wait.
    pub async fn start(&self, app: &App, p: &Path, info: &Info, w: Want) -> Result<DuplexStream, &'static str> {
        if crate::presence::ui(app).game.is_some() {
            return Err("game_running");
        }
        let stop = Arc::new(Notify::new());
        let no = self.count.fetch_add(1, Ordering::Relaxed);
        {
            let mut g = held(&self.running);
            if let Some(r) = g.as_ref() {
                if r.page != w.page {
                    return Err("film_busy");
                }
                r.stop.notify_one();
            }
            *g = Some(Running { page: w.page.clone(), no, stop: stop.clone() });
        }
        let over = Over(app.clone(), no);
        let Ok(turn) = tokio::time::timeout(Duration::from_secs(5), self.turn.clone().lock_owned()).await else {
            return Err("film_busy");
        };
        let (child, vtt) = match run(app, p, info, &w) {
            Ok(x) => x,
            Err(e) => {
                eprintln!("pocket-webd: ffmpeg: {e}");
                return Err("no_ffmpeg");
            }
        };
        let (mut to, from) = tokio::io::duplex(256 * 1024);
        let app = app.clone();
        tokio::spawn(async move {
            let why = pump(&app, child, vtt, &mut to, &stop).await;
            // ffmpeg is gone: the next one may start before the goodbye is read, a full answer nobody reads would hold it up.
            drop(over);
            drop(turn);
            if why != "closed" {
                let end = frame(2, serde_json::json!({ "end": why }).to_string().as_bytes());
                let _ = tokio::time::timeout(Duration::from_secs(5), to.write_all(&end)).await;
            }
        });
        Ok(from)
    }
}

fn run(app: &App, p: &Path, info: &Info, w: &Want) -> std::io::Result<(Child, Option<Receiver>)> {
    let sub = info.subs.iter().find(|s| s.id == w.sub && s.kind == "text");
    let mut fds = None;
    if sub.is_some() {
        let mut f = [0; 2];
        // SAFETY: a plain pipe; both ends are owned right away.
        fds = unsafe {
            if libc::pipe(f.as_mut_ptr()) != 0 {
                return Err(std::io::Error::last_os_error());
            }
            let own = (OwnedFd::from_raw_fd(f[0]), OwnedFd::from_raw_fd(f[1]));
            f.iter().for_each(|x| { libc::fcntl(*x, libc::F_SETFD, libc::FD_CLOEXEC); });
            libc::fcntl(f[0], libc::F_SETFL, libc::O_NONBLOCK);
            Some(own)
        };
    }
    let mut c = command(app, fds.as_ref().map(|f| &f.1));
    c.args(["-loglevel", "error", "-fflags", "+genpts"]);
    if w.at > 0.5 {
        c.args(["-noaccurate_seek", "-ss", &format!("{:.3}", w.at)]);
    }
    c.args(["-copyts", "-start_at_zero", "-i"]).arg(input(p));
    c.args(["-map", &format!("0:{}", info.video_index.unwrap_or(0)), "-c:v", "copy"]);
    if info.video == "hevc" {
        c.args(["-tag:v", "hvc1"]);
    }
    if let Some(a) = info.audio.iter().find(|a| a.id == w.audio) {
        c.args(["-map", &format!("0:{}", a.index)]);
        let can = |k: &str| w.can.iter().any(|x| x == k);
        if can(&a.codec) {
            c.args(["-c:a", "copy"]);
        } else if can("flac") {
            c.args(["-c:a", "flac", "-compression_level", "0", "-sample_fmt", "s16", "-ac", "2"]);
        } else {
            c.args(["-c:a", "aac", "-aac_coder", "fast", "-b:a", "160k", "-ac", "2"]);
        }
    }
    // The picture starts at the key frame before `at`; every fragment carries its own time in the film.
    c.args(["-strict", "-2", "-map_metadata", "-1", "-map_chapters", "-1", "-max_muxing_queue_size", "4096", "-avoid_negative_ts", "disabled"]);
    c.args(["-movflags", "empty_moov+default_base_moof+frag_discont+frag_keyframe+negative_cts_offsets", "-f", "mp4", "pipe:1"]);
    if let Some(s) = sub {
        c.args(["-map", &format!("0:{}", s.index), "-c:s", "webvtt", "-flush_packets", "1", "-f", "webvtt", "pipe:3"]);
    }
    c.stdout(Stdio::piped()).stderr(Stdio::null());
    let child = c.spawn()?;
    drop(c); // with it our copy of what descriptor 3 was made from
    let vtt = match fds {
        Some((r, w)) => {
            drop(w); // only ffmpeg has it now: its end is our end
            Some(Receiver::from_owned_fd(r)?)
        }
        None => None,
    };
    Ok((child, vtt))
}

fn frame(kind: u8, b: &[u8]) -> Vec<u8> {
    let mut v = Vec::with_capacity(b.len() + 5);
    v.push(kind);
    v.extend_from_slice(&(b.len() as u32).to_be_bytes());
    v.extend_from_slice(b);
    v
}

/// Writes one frame, or says why nobody gets it any more.
async fn put(app: &App, to: &mut DuplexStream, stop: &Notify, f: Vec<u8>) -> Result<(), &'static str> {
    let t0 = Instant::now();
    let all = to.write_all(&f);
    tokio::pin!(all);
    loop {
        tokio::select! {
            r = &mut all => return r.map_err(|_| "closed"),
            _ = stop.notified() => return Err("replaced"),
            _ = tokio::time::sleep(Duration::from_secs(1)) => {
                if t0.elapsed() > IDLE_MAX { return Err("idle"); }
                if crate::presence::ui(app).game.is_some() { return Err("game_running"); }
            }
        }
    }
}

async fn read_some(v: &mut Option<Receiver>, b: &mut [u8]) -> std::io::Result<usize> {
    match v {
        Some(v) => v.read(b).await,
        None => std::future::pending().await,
    }
}

/// Until the film ends or nobody wants it any more; ffmpeg is gone then. Says how it ended.
async fn pump(app: &App, mut child: Child, mut vtt: Option<Receiver>, to: &mut DuplexStream, stop: &Notify) -> &'static str {
    let Some(mut out) = child.stdout.take() else { return "failed" };
    let (mut a, mut b) = (vec![0u8; 64 * 1024], vec![0u8; 8 * 1024]);
    let (mut mp4, mut sent, mut looked) = (true, 0usize, Instant::now());
    let mut why = loop {
        if !mp4 && vtt.is_none() {
            break if sent > 0 { "done" } else { "failed" };
        }
        let f = tokio::select! {
            r = out.read(&mut a), if mp4 => match r {
                Ok(n) if n > 0 => { sent += n; frame(0, &a[..n]) }
                _ => { mp4 = false; continue }
            },
            r = read_some(&mut vtt, &mut b) => match r {
                Ok(n) if n > 0 => frame(1, &b[..n]),
                _ => { vtt = None; continue }
            },
            _ = stop.notified() => break "replaced",
            _ = tokio::time::sleep(STUCK_MAX) => break "failed",
        };
        if looked.elapsed() > Duration::from_secs(1) {
            looked = Instant::now();
            if crate::presence::ui(app).game.is_some() {
                break "game_running";
            }
        }
        if let Err(e) = put(app, to, stop, f).await {
            break e;
        }
    };
    if why != "done" {
        let _ = child.start_kill();
    }
    let ok = tokio::time::timeout(Duration::from_secs(5), child.wait()).await;
    if ok.is_err() {
        let _ = child.kill().await;
    }
    if why == "done" && !matches!(ok, Ok(Ok(s)) if s.success()) {
        why = "failed";
    }
    why
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn reads_what_ffmpeg_says() {
        let v = parse_info(
            "Input #0, matroska,webm, from 'two.mkv':\n  Metadata:\n    title           : The Film\n  Duration: 01:01:30.02, start: -0.023000, bitrate: 2214 kb/s\n\
             \x20 Stream #0:0: Video: h264 (Main), yuv420p(tv, progressive), 640x360 [SAR 1:1 DAR 16:9], 25 fps\n    Metadata:\n      title           : not a track\n\
             \x20 Stream #0:1(eng): Audio: aac (LC), 44100 Hz, mono, fltp (default)\n  Stream #0:2(jpn): Audio: ac3, 44100 Hz, 5.1(side), fltp, 448 kb/s\n    Metadata:\n      title           : Commentary: one\n\
             \x20 Stream #0:3(und): Audio: dts (DTS), 48000 Hz, 7.1, s32p\n  Stream #0:4(eng): Subtitle: subrip (default)\n  Stream #0:5(ger): Subtitle: hdmv_pgs_subtitle (forced)\n\
             \x20 Stream #0:6: Video: mjpeg (Baseline), yuvj420p, 600x600, 90k tbr (attached pic)\n",
        );
        assert_eq!((v.duration, v.video.as_str(), v.video_index), (3690.02, "h264", Some(0)));
        let a: Vec<_> = v.audio.iter().map(|a| (a.id, a.lang.as_str(), a.codec.as_str(), a.channels, a.default, a.title.as_str(), a.index)).collect();
        assert_eq!(a, [(1, "eng", "aac", 1, true, "", 1), (2, "jpn", "ac3", 6, false, "Commentary: one", 2), (3, "", "dts", 8, false, "", 3)]);
        let s: Vec<_> = v.subs.iter().map(|s| (s.id.as_str(), s.kind, s.forced)).collect();
        assert_eq!(s, [("s1", "text", false), ("s2", "picture", true)]);
        assert_eq!(parse_info("nothing here").video_index, None);
    }

    #[test]
    fn subtitle_files() {
        let c = cues("\u{feff}1\r\n00:00:01,500 --> 00:00:03,000\r\n<i>one</i>\r\ntwo\r\n\r\n2\r\nbad --> x\r\n\r\n3\r\n01:00:00.000 --> 01:00:01.000 line:0\r\nend".as_bytes(), false);
        assert_eq!(c, [Cue(1.5, 3.0, "<i>one</i>\ntwo".into()), Cue(3600.0, 3601.0, "end".into())]);
        assert_eq!(cues(b"1\n00:01.000 --> 00:02.000\ncaf\xe9\n", false)[0].2, "café");
        let a = cues(b"[Events]\nFormat: Layer, Start, End, Style, Name, MarginL, MarginR, MarginV, Effect, Text\nDialogue: 0,0:00:02.00,0:00:04.50,Default,,0,0,0,,{\\i1}Hi, you\\N{\\i0}there\n", true);
        assert_eq!(a, [Cue(2.0, 4.5, "Hi, you\nthere".into())]);
    }

    #[test]
    fn files_beside_the_film() {
        let d = std::env::temp_dir().join(format!("pwd-film-{}", std::process::id()));
        std::fs::create_dir_all(&d).unwrap();
        for n in ["Fílm.mkv", "Fílm.srt", "fílm.de.forced.ass", "Other.srt", ".Fílm.srt", "Fílm.sup"] {
            std::fs::write(d.join(n), "x").unwrap();
        }
        let s = sidecars(&d.join("Fílm.mkv"));
        assert_eq!(s.iter().map(|s| (s.id.as_str(), s.lang.as_str(), s.forced, s.kind)).collect::<Vec<_>>(),
                   [("f:fílm.de.forced.ass", "de", true, "text"), ("f:Fílm.srt", "", false, "text"), ("f:Fílm.sup", "", false, "picture")]);
        std::fs::remove_dir_all(&d).unwrap();
    }
}
