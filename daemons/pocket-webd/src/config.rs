// SPDX-License-Identifier: AGPL-3.0-only
//! Runtime configuration, read once from the environment at startup.
//!
//! Device defaults match the rootfs layout (`/mnt/SD1/...`); every path can be
//! overridden with the same variables `scripts/run-desktop.sh` exports.

use std::env;
use std::path::PathBuf;
use std::time::Duration;

#[derive(Clone, Debug)]
pub struct Config {
    pub port: u16,
    pub control_sock: PathBuf,
    pub music_sock: PathBuf,
    pub state_file: PathBuf,
    /// Paired browser sessions (tokens): kept across restarts and reboots.
    pub sessions_file: PathBuf,
    /// Forced bind address (desktop testing). `None` = auto-detect the LAN IPv4.
    pub bind_override: Option<std::net::Ipv4Addr>,
    /// Preferred interface name for auto-detection.
    pub iface: String,
    /// Extra accepted `Host` header values (comma separated env).
    pub extra_hosts: Vec<String>,
    /// Allowed roots: (id, absolute path). Order is the display order.
    pub roots: Vec<(String, PathBuf)>,
    pub files_base: PathBuf,
    pub max_upload: u64,
    pub free_reserve: u64,
    pub max_concurrent_uploads: usize,
    pub session_idle: Duration,
    pub session_max: Duration,
    pub max_sessions: usize,
    pub qr_ttl: Duration,
    pub version_file: PathBuf,
    /// Root ids that count only while they are a mount point (sd2: an empty
    /// /mnt/SD2 directory on the rootfs must never be written to).
    pub mount_roots: Vec<String>,
    /// The handheld's settings dir (`<card>/.pocketos`): art / thumb / reader caches.
    pub prefs_dir: PathBuf,
    /// The UI's recent-activity file (core/recents.c).
    pub recents_file: PathBuf,
    /// What the handheld's UI says about itself (core/companion.h).
    pub ui_state: PathBuf,
    /// The program that repacks films (film.rs), with leading arguments in tests.
    pub ffmpeg: Vec<String>,
}

fn var(name: &str) -> Option<String> {
    env::var(name).ok().filter(|v| !v.trim().is_empty())
}

fn num<T: std::str::FromStr>(name: &str, default: T) -> T {
    var(name).and_then(|v| v.trim().parse().ok()).unwrap_or(default)
}

impl Config {
    pub fn from_env() -> Config {
        let base = PathBuf::from(var("POCKET_FILES_ROOT").unwrap_or_else(|| "/mnt/SD1".into()));
        // Root ids are the on-card folder names so web paths match what users
        // see on the handheld and in a card reader.
        let overrides = [
            ("roms", "POCKET_ROMS_DIR"),
            ("musics", "POCKET_MUSIC_DIR"),
            ("videos", "POCKET_VIDEO_DIR"),
            ("books", "POCKET_BOOKS_ROOT"),
            ("photos", "POCKET_PHOTOS_DIR"),
            ("bios", "POCKET_BIOS_DIR"),
            ("saves", "POCKET_SAVES_DIR"),
        ];
        // "card" is the whole card (the explorer's default view, so folders can be
        // made at the top level); the named roots stay as API ids (uploads, music).
        // Dot names (.pocketos: settings, Wi-Fi, sessions) are never reachable (sandbox).
        let mut roots: Vec<(String, PathBuf)> = std::iter::once(("card".to_string(), base.clone()))
            .chain(overrides.iter().map(|(id, envname)| {
                let p = var(envname).map(PathBuf::from).unwrap_or_else(|| base.join(id));
                (id.to_string(), p)
            }))
            .collect();
        // Second card (files_priv.h fs_sd2_root): $POCKET_SD2_ROOT, else /mnt/SD2 while mounted.
        let sd2_env = var("POCKET_SD2_ROOT");
        roots.push(("sd2".to_string(), sd2_env.clone().map(PathBuf::from).unwrap_or_else(|| "/mnt/SD2".into())));
        let mount_roots = if sd2_env.is_some() { Vec::new() } else { vec!["sd2".to_string()] };
        // Same rules as core/prefs.c (POCKETOS_PREFS) and core/recents.c (POCKETOS_RECENTS, $HOME).
        let prefs_dir = var("POCKETOS_PREFS")
            .and_then(|p| PathBuf::from(p).parent().map(|d| d.to_path_buf()))
            .unwrap_or_else(|| base.join(".pocketos"));
        let recents_file = var("POCKETOS_RECENTS").map(PathBuf::from).unwrap_or_else(|| {
            PathBuf::from(var("HOME").unwrap_or_else(|| "/root".into())).join(".config/pocketos/recents.tsv")
        });
        let state_default = base.join(".pocketos").join("webd.state");
        let qr_secs: u64 = num("POCKET_WEBD_QR_TTL", 60u64).clamp(30, 300);
        Config {
            port: num("POCKET_WEBD_PORT", 8080u16),
            control_sock: var("POCKET_WEBD_SOCK").unwrap_or_else(|| "/tmp/pocket-webd.sock".into()).into(),
            music_sock: var("POCKET_MUSIC_SOCK").unwrap_or_else(|| "/run/pocket-musicd.sock".into()).into(),
            sessions_file: var("POCKET_WEBD_SESSIONS")
                .map(PathBuf::from)
                .unwrap_or_else(|| state_default.with_file_name("webd.sessions")),
            state_file: var("POCKET_WEBD_STATE").map(PathBuf::from).unwrap_or(state_default),
            bind_override: var("POCKET_WEBD_BIND").and_then(|v| v.parse().ok()),
            iface: var("POCKET_WEBD_IFACE").unwrap_or_else(|| "wlan0".into()),
            extra_hosts: var("POCKET_WEBD_EXTRA_HOSTS")
                .map(|v| v.split(',').map(|s| s.trim().to_ascii_lowercase()).filter(|s| !s.is_empty()).collect())
                .unwrap_or_default(),
            roots,
            files_base: base,
            max_upload: num("POCKET_WEBD_MAX_UPLOAD_MB", 8192u64).saturating_mul(1024 * 1024),
            free_reserve: num("POCKET_WEBD_FREE_RESERVE_MB", 64u64).saturating_mul(1024 * 1024),
            max_concurrent_uploads: num("POCKET_WEBD_MAX_UPLOADS", 3usize).clamp(1, 8),
            session_idle: Duration::from_secs(num("POCKET_WEBD_SESSION_IDLE_MIN", 14 * 24 * 60u64).clamp(1, 30 * 24 * 60) * 60),
            session_max: Duration::from_secs(num("POCKET_WEBD_SESSION_MAX_H", 30 * 24u64).clamp(1, 24 * 30) * 3600),
            max_sessions: num("POCKET_WEBD_MAX_SESSIONS", 8usize).clamp(1, 64),
            qr_ttl: Duration::from_secs(qr_secs),
            version_file: "/etc/pocketos/version".into(),
            mount_roots,
            prefs_dir,
            recents_file,
            ui_state: var("POCKET_UI_STATE").unwrap_or_else(|| "/tmp/pocket-ui.state".into()).into(),
            ffmpeg: var("POCKET_FFMPEG").unwrap_or_else(|| "/usr/bin/ffmpeg".into()).split_whitespace().map(String::from).collect(),
        }
    }
}
