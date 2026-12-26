// SPDX-License-Identifier: AGPL-3.0-only
//! Client for pocket-musicd's Unix socket (one request line per connection,
//! the daemon writes its reply and closes). See daemons/pocket-musicd/main.c.

use serde::Serialize;
use std::path::Path;
use std::time::Duration;
use tokio::io::{AsyncReadExt, AsyncWriteExt};
use tokio::net::UnixStream;

const TIMEOUT: Duration = Duration::from_millis(1500);
/// musicd takes a line as long as a QUEUE of a full library (5000 songs).
pub const MAX_REQ: usize = 30_000;
/// LIBLIST of a full library (5000 tracks) is about 1 MiB.
const MAX_REPLY: u64 = 8 * 1024 * 1024;

pub async fn request(sock: &Path, line: &str) -> Option<String> {
    if line.len() > MAX_REQ || line.contains('\n') {
        return None;
    }
    let fut = async {
        let mut s = UnixStream::connect(sock).await.ok()?;
        s.write_all(format!("{line}\n").as_bytes()).await.ok()?;
        let mut buf = Vec::with_capacity(512);
        s.take(MAX_REPLY + 1).read_to_end(&mut buf).await.ok()?;
        if buf.len() as u64 > MAX_REPLY {
            return None; // never pass on a list cut in the middle
        }
        Some(String::from_utf8_lossy(&buf).into_owned())
    };
    tokio::time::timeout(TIMEOUT, fut).await.ok().flatten()
}

#[derive(Serialize, Default, Debug, PartialEq)]
pub struct Status {
    pub available: bool,
    pub playing: bool,
    pub idx: i64,
    pub count: i64,
    pub pos: i64,
    pub dur: i64,
    pub vol: i64,
    /// Bumps whenever the library / queue / likes / playlists change (refetch).
    pub gen: i64,
    /// 1 = the current item is a video (played by the handheld's UI).
    pub kind: i64,
    pub stopped: bool,
    pub shuffle: bool,
    /// 0 off, 1 all, 2 one.
    pub repeat: i64,
    /// Playing a file that is not a row of the queue.
    pub custom: bool,
    /// The queue is a folder (PLAYDIR), as from Files.
    pub folder_queue: bool,
    pub posms: i64,
    /// Queue row that follows, -1 = none, or not decided yet.
    pub next: i64,
    /// The sound comes out of a browser: which (`out_id`, `out_name`), the number
    /// of what it has to load or jump to (`oseq`), and why it doesn't play.
    pub out: bool,
    pub oseq: i64,
    /// "" | "blocked" (it wants a tap first) | "failed" (it can't play this file).
    pub out_err: &'static str,
    /// Bumps when a browser that was playing went away.
    pub out_lost: i64,
    /// The browser's own volume, 0..100.
    pub out_vol: i64,
    pub out_id: String,
    pub out_name: String,
    /// That browser really plays, or waits paused: the move worked.
    pub out_up: bool,
    /// A game has the handheld's sound: the music can't come back now.
    pub released: bool,
    /// The current item is a video, wherever it plays.
    pub video: bool,
    /// Bumps when the queue's rows change; `lrev` when the library, likes or playlists do.
    pub qrev: i64,
    pub lrev: i64,
    /// Random songs of the library follow when this list runs out.
    pub auto: bool,
    /// The switch: random songs follow what was started from the library.
    pub autoplay: bool,
    /// Another number = another list plays, not the same one edited.
    pub lid: i64,
    pub title: String,
    pub artist: String,
}

/// Parse `playing=1|idx=0|count=3|pos=12|dur=200|vol=80|title=..|artist=..`.
/// title/artist are free text (may contain '|'), so they are cut at the
/// *last* `|artist=`.
pub fn parse_status(line: &str) -> Status {
    let line = line.trim_end_matches(['\n', '\r']);
    let mut st = Status { available: true, ..Default::default() };
    let (head, artist) = match line.rfind("|artist=") {
        Some(i) => (&line[..i], &line[i + 8..]),
        None => (line, ""),
    };
    st.artist = artist.to_string();
    let (nums, title) = match head.find("|title=") {
        Some(i) => (&head[..i], &head[i + 7..]),
        None => (head, ""),
    };
    st.title = title.to_string();
    for kv in nums.split('|') {
        let Some((k, v)) = kv.split_once('=') else { continue };
        match k {
            "oid" => st.out_id = v.to_string(),
            "oname" => st.out_name = v.to_string(),
            _ => {}
        }
        let n: i64 = v.trim().parse().unwrap_or(0);
        match k {
            "playing" => st.playing = n != 0,
            "idx" => st.idx = n,
            "count" => st.count = n,
            "pos" => st.pos = n,
            "dur" => st.dur = n,
            "vol" => st.vol = n,
            "gen" => st.gen = n,
            "kind" => st.kind = n,
            "stop" => st.stopped = n != 0,
            "shuf" => st.shuffle = n != 0,
            "rep" => st.repeat = n,
            "cust" => st.custom = n != 0,
            "q" => st.folder_queue = n == 1,
            "posms" => st.posms = n,
            "next" => st.next = n,
            "out" => st.out = n != 0,
            "oseq" => st.oseq = n,
            "oerr" => st.out_err = ["", "blocked", "failed"].get(n as usize).copied().unwrap_or(""),
            "olost" => st.out_lost = n,
            "ovol" => st.out_vol = n,
            "oup" => st.out_up = n != 0,
            "rel" => st.released = n != 0,
            "vid" => st.video = n != 0,
            "qrev" => st.qrev = n,
            "lrev" => st.lrev = n,
            "auto" => st.auto = n != 0,
            "aplay" => st.autoplay = n != 0,
            "lid" => st.lid = n,
            _ => {}
        }
    }
    st
}

#[derive(Serialize, Debug, PartialEq)]
pub struct Track {
    pub idx: usize,
    pub dur: i64,
    pub title: String,
    pub artist: String,
    pub album: String,
    pub folder: String,
    pub track: i64,
    pub disc: i64,
    pub year: i64,
    pub albumartist: String,
    pub liked: bool,
    pub video: bool,
    /// File time (unix), 0 = unknown.
    pub added: i64,
    /// "mp3", "flac" ...
    pub format: String,
    /// A queue row's own number while it is in the queue; 0 in the library.
    pub uid: i64,
    /// Added by itself, not chosen.
    pub auto: bool,
    /// Its file is not on the card any more.
    pub gone: bool,
}

/// Parse LIST output, one line per track:
/// `dur|title|artist|album|folder|liked|track|disc|year|albumartist|video`
/// (older daemons stop after `folder`; artist / album may be empty = unknown).
pub fn parse_list(body: &str) -> Vec<Track> {
    body.lines()
        .filter(|l| !l.is_empty())
        .enumerate()
        .map(|(idx, l)| {
            let f: Vec<&str> = l.split('|').collect();
            let s = |i: usize| f.get(i).copied().unwrap_or("").to_string();
            let n = |i: usize| f.get(i).and_then(|v| v.trim().parse().ok()).unwrap_or(0);
            Track {
                idx,
                dur: n(0),
                title: s(1),
                artist: s(2),
                album: s(3),
                folder: s(4),
                track: n(6),
                disc: n(7),
                year: n(8),
                albumartist: s(9),
                liked: n(5) != 0,
                video: n(10) != 0,
                added: n(11),
                format: s(12),
                uid: n(13),
                auto: n(14) != 0,
                gone: n(15) != 0,
            }
        })
        .collect()
}

/// Map a web command to a musicd request line; `None` for anything not whitelisted.
pub fn command_line(cmd: &str, value: Option<i64>) -> Option<String> {
    let simple = match cmd {
        "play" => Some("PLAY"),
        "pause" => Some("PAUSE"),
        "stop" => Some("STOP"),
        "next" => Some("NEXT"),
        "prev" => Some("PREV"),
        _ => None,
    };
    if let Some(s) = simple {
        return Some(s.to_string());
    }
    let v = value?;
    let (name, lo, hi) = match cmd {
        "seek" => ("SEEK", -3600, 3600),
        "seek_to" => ("SEEKMS", 0, 86_400_000), // ms from the start
        "out_vol" => ("OVOL", 0, 100),
        "vol" => ("VOL", 0, 150),
        "select" => ("SELECT", 0, 100_000),
        "shuffle" => ("SHUFFLE", 0, 1),
        "repeat" => ("REPEAT", 0, 2),
        "autoplay" => ("AUTOPLAY", 0, 1),
        _ => return None,
    };
    if !(lo..=hi).contains(&v) {
        return None;
    }
    Some(format!("{name} {v}"))
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn status_parsing() {
        let s = parse_status("playing=1|idx=2|count=9|pos=31|dur=200|vol=80|title=A|B Song|artist=Some|One\n");
        assert!(s.available && s.playing);
        assert_eq!((s.idx, s.count, s.pos, s.dur, s.vol), (2, 9, 31, 200, 80));
        assert_eq!(s.title, "A|B Song");
        assert_eq!(s.artist, "Some|One");
        let idle = parse_status("playing=0|idx=0|count=0|pos=0|dur=0|vol=100|title=|artist=\n");
        assert!(!idle.playing && !idle.out && idle.out_id.is_empty());
        let o = parse_status(
            "playing=1|idx=2|count=9|pos=31|dur=200|vol=80|q=0|gen=4|more=0|kind=0|vseq=9|miss=0|stop=0|shuf=1|rep=2|cust=0|posms=31250|next=3|out=1|\
             oseq=700|oerr=1|olost=2|ovol=55|oup=1|rel=1|vid=1|oid=a1b2c3d4e5f60718|oname=safari on iphone|title=out=0|artist=x\n",
        );
        assert!(o.out_up && o.released && o.video && !idle.out_up && !idle.video);
        assert!(o.out && o.shuffle && !o.custom && o.out_err == "blocked");
        assert_eq!((o.repeat, o.posms, o.next, o.oseq, o.out_lost, o.out_vol), (2, 31250, 3, 700, 2, 55));
        assert_eq!((o.out_id.as_str(), o.out_name.as_str(), o.title.as_str()), ("a1b2c3d4e5f60718", "safari on iphone", "out=0"));
        assert_eq!(idle.title, "");
    }

    #[test]
    fn list_parsing() {
        let l = parse_list("200|Song|Artist|Album|Folder\n0|x|||\n180|T||Al|F|1|3|2|1999|AA|0|1700000000|flac\n");
        assert_eq!(l.len(), 3);
        assert_eq!(l[0].title, "Song");
        assert_eq!(l[0].folder, "Folder");
        assert_eq!(l[1].idx, 1);
        assert_eq!((l[2].folder.as_str(), l[2].track, l[2].disc, l[2].year), ("F", 3, 2, 1999));
        assert_eq!((l[2].artist.as_str(), l[2].albumartist.as_str()), ("", "AA"));
        assert_eq!((l[2].added, l[2].format.as_str(), l[0].added), (1_700_000_000, "flac", 0));
        assert!(l[2].liked && !l[2].video && !l[0].liked);
    }

    #[test]
    fn command_whitelist() {
        assert_eq!(command_line("pause", None).as_deref(), Some("PAUSE"));
        assert_eq!(command_line("toggle", None), None); // two sides pressing at once must not cancel out
        assert_eq!(command_line("seek_to", Some(61_500)).as_deref(), Some("SEEKMS 61500"));
        assert_eq!(command_line("seek_to", Some(-1)), None);
        assert_eq!(command_line("vol", Some(80)).as_deref(), Some("VOL 80"));
        assert_eq!(command_line("vol", Some(151)), None);
        assert_eq!(command_line("vol", None), None);
        assert_eq!(command_line("PLAYFILE", Some(1)), None);
        assert_eq!(command_line("seek", Some(-10)).as_deref(), Some("SEEK -10"));
    }
}
