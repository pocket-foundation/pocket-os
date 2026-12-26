// SPDX-License-Identifier: AGPL-3.0-only
//! Shared daemon state and the HTTP listener lifecycle.
//!
//! The listener only exists while the companion is enabled *and* a LAN
//! address is available. `reconcile()` is the single place that starts,
//! rebinds (IP changed) or stops it; the control socket and a 3-second
//! supervisor tick both call it.

use crate::auth::{Pairing, RateLimiter, Session, Sessions};
use crate::config::Config;
use crate::sandbox::Roots;
use crate::uploads::Uploads;
use std::net::{Ipv4Addr, SocketAddr};
use std::sync::{Arc, Mutex, MutexGuard};
use std::time::{Duration, Instant};
use tokio::sync::oneshot;
use tokio::task::JoinHandle;

#[derive(Clone, Debug, PartialEq)]
pub enum NetState {
    Off,
    NoNetwork,
    PortBusy,
    Error(String),
    On,
}

impl NetState {
    pub fn code(&self) -> &'static str {
        match self {
            NetState::Off => "off",
            NetState::NoNetwork => "no_network",
            NetState::PortBusy => "port_busy",
            NetState::Error(_) => "error",
            NetState::On => "on",
        }
    }
}

pub struct Running {
    pub iface: String,
    pub ip: Ipv4Addr,
    pub gen: u64,
    shutdown: Option<oneshot::Sender<()>>,
    handle: JoinHandle<()>,
}

pub struct Inner {
    pub enabled: bool,
    pub state: NetState,
    pub pairing: Pairing,
    pub limiter: RateLimiter,
    pub sessions: Sessions,
    /// Increments on every successful pairing (UI shows "new browser connected").
    pub pair_seq: u64,
    pub running: Option<Running>,
    pub gen: u64,
    /// Per-IP request budget (simple fixed 1-second window).
    /// Counted apart per kind of request (http/mod.rs `budget`).
    pub req_window: std::collections::HashMap<(std::net::IpAddr, u32), (Instant, u32)>,
}

pub struct Shared {
    pub cfg: Config,
    pub roots: Roots,
    pub inner: Mutex<Inner>,
    pub uploads: Uploads,
    pub player: crate::player::Player,
    pub presence: crate::presence::Presence,
    pub film: crate::film::Film,
    /// Background copies wait for each other.
    pub job_turn: tokio::sync::Mutex<()>,
    reconcile_lock: tokio::sync::Mutex<()>,
    /// Wakes the supervisor (main.rs) when the companion is enabled or disabled:
    /// it only ticks while enabled.
    pub supervisor: tokio::sync::Notify,
}

pub type App = Arc<Shared>;

/// Requests per IP per second before 429 (listing/upload/API flood guard).
pub const REQ_PER_SEC: u32 = 40;

impl Shared {
    pub fn new(cfg: Config) -> App {
        let roots = Roots::new(cfg.roots.clone()).with_mount_only(cfg.mount_roots.clone());
        let inner = Inner {
            enabled: false,
            state: NetState::Off,
            pairing: Pairing::new(cfg.qr_ttl),
            limiter: RateLimiter::default(),
            sessions: Sessions::new(cfg.session_idle, cfg.session_max, cfg.max_sessions),
            pair_seq: 0,
            running: None,
            gen: 0,
            req_window: Default::default(),
        };
        let mut inner = inner;
        if let Ok(text) = std::fs::read_to_string(&cfg.sessions_file) {
            inner.sessions.import(&text, Instant::now());
        }
        let uploads = Uploads::new(cfg.max_concurrent_uploads);
        Arc::new(Shared { cfg, roots, inner: Mutex::new(inner), uploads, player: crate::player::Player::new(), presence: crate::presence::Presence::new(), film: Default::default(), job_turn: Default::default(), reconcile_lock: tokio::sync::Mutex::new(()), supervisor: tokio::sync::Notify::new() })
    }

    pub fn lock(&self) -> MutexGuard<'_, Inner> {
        // A poisoned lock would mean a panic while holding it; with panic=abort
        // in release that cannot happen, in tests recover the data.
        self.inner.lock().unwrap_or_else(|e| e.into_inner())
    }

    /// Generation of the live listener (requests from a stale one are refused).
    pub fn live_gen(&self) -> Option<u64> {
        self.lock().running.as_ref().map(|r| r.gen)
    }

    pub fn session(&self, token: &str) -> Option<Session> {
        self.lock().sessions.touch(token, Instant::now())
    }

    // ------------------------------------------------------- persistence

    /// Write the paired sessions if they changed (supervisor tick and exit).
    pub fn save_sessions(&self) {
        let text = {
            let mut g = self.lock();
            if !g.sessions.take_dirty() {
                return;
            }
            g.sessions.export()
        };
        let p = &self.cfg.sessions_file;
        if let Some(dir) = p.parent() {
            let _ = std::fs::create_dir_all(dir);
        }
        let tmp = p.with_extension("tmp");
        if std::fs::write(&tmp, text).is_err() || std::fs::rename(&tmp, p).is_err() {
            eprintln!("pocket-webd: cannot persist sessions to {}", p.display());
        }
    }

    pub fn load_enabled(&self) -> bool {
        std::fs::read_to_string(&self.cfg.state_file).map(|s| s.lines().any(|l| l.trim() == "enabled=1")).unwrap_or(false)
    }

    fn save_enabled(&self, on: bool) {
        let p = &self.cfg.state_file;
        if let Some(dir) = p.parent() {
            let _ = std::fs::create_dir_all(dir);
        }
        let tmp = p.with_extension("tmp");
        if std::fs::write(&tmp, if on { "enabled=1\n" } else { "enabled=0\n" }).is_ok() {
            let _ = std::fs::rename(&tmp, p);
        } else {
            eprintln!("pocket-webd: cannot persist state to {}", p.display());
        }
    }

    // ------------------------------------------------------- commands

    pub async fn set_enabled(self: &Arc<Self>, on: bool, persist: bool) {
        {
            let mut g = self.lock();
            if on && !g.enabled {
                // Fresh PIN per enable (§15.4); old QR tokens die with it.
                g.pairing.rotate();
            }
            if !on {
                g.sessions.revoke_all();
            }
            g.enabled = on;
        }
        self.supervisor.notify_one();
        if !on {
            self.uploads.cancel_all();
            crate::player::Player::check_owner(self).await;
        }
        if persist {
            self.save_enabled(on);
        }
        self.reconcile().await;
    }

    /// Bring the listener in line with `enabled` + current LAN address.
    pub async fn reconcile(self: &Arc<Self>) {
        let _serial = self.reconcile_lock.lock().await;
        let enabled = self.lock().enabled;
        let want = if enabled { self.desired_addr() } else { None };

        let cur = self.lock().running.as_ref().map(|r| (r.iface.clone(), r.ip));
        let keep = matches!((&cur, &want), (Some((_, a)), Some((_, b))) if a == b);
        if keep {
            return;
        }
        if cur.is_some() {
            self.stop_listener().await;
        }
        let Some((iface, ip)) = want else {
            let mut g = self.lock();
            g.state = if enabled { NetState::NoNetwork } else { NetState::Off };
            return;
        };
        self.start_listener(iface, ip).await;
    }

    fn desired_addr(&self) -> Option<(String, Ipv4Addr)> {
        match self.cfg.bind_override {
            Some(ip) => Some(("override".into(), ip)),
            None => crate::netif::pick(&self.cfg.iface),
        }
    }

    async fn start_listener(self: &Arc<Self>, iface: String, ip: Ipv4Addr) {
        let addr = SocketAddr::from((ip, self.cfg.port));
        let listener = match tokio::net::TcpListener::bind(addr).await {
            Ok(l) => l,
            Err(e) => {
                let mut g = self.lock();
                g.state =
                    if e.kind() == std::io::ErrorKind::AddrInUse { NetState::PortBusy } else { NetState::Error(e.to_string()) };
                eprintln!("pocket-webd: bind {addr} failed: {e}");
                return;
            }
        };
        let gen = {
            let mut g = self.lock();
            g.gen += 1;
            g.gen
        };
        let router = crate::http::router(self.clone(), gen, ip, self.cfg.port);
        let (tx, rx) = oneshot::channel::<()>();
        let handle = tokio::spawn(async move {
            let svc = router.into_make_service_with_connect_info::<SocketAddr>();
            let r = axum::serve(listener, svc)
                .with_graceful_shutdown(async move {
                    let _ = rx.await;
                })
                .await;
            if let Err(e) = r {
                eprintln!("pocket-webd: server error: {e}");
            }
        });
        eprintln!("pocket-webd: listening on http://{addr}/ ({iface})");
        let mut g = self.lock();
        g.state = NetState::On;
        g.running = Some(Running { iface, ip, gen, shutdown: Some(tx), handle });
    }

    async fn stop_listener(&self) {
        let run = self.lock().running.take();
        if let Some(mut r) = run {
            if let Some(tx) = r.shutdown.take() {
                let _ = tx.send(());
            }
            // Graceful drain is bounded: in-flight uploads were cancelled already.
            if tokio::time::timeout(Duration::from_secs(3), &mut r.handle).await.is_err() {
                r.handle.abort();
            }
            eprintln!("pocket-webd: listener stopped");
        }
    }

    pub fn status_snapshot(&self) -> Snapshot {
        let now = Instant::now();
        let mut g = self.lock();
        let sessions = g.sessions.list(now);
        let (iface, ip) = g.running.as_ref().map(|r| (r.iface.clone(), r.ip.to_string())).unwrap_or_default();
        let on = g.state == NetState::On;
        let (qr_token, qr_left) = if on { g.pairing.qr_token(now) } else { (String::new(), 0) };
        Snapshot {
            enabled: g.enabled,
            state: g.state.code(),
            error: if let NetState::Error(e) = &g.state { e.clone() } else { String::new() },
            iface,
            ip,
            pin: if on { g.pairing.pin().to_string() } else { String::new() },
            qr_token,
            qr_left,
            sessions,
            pair_seq: g.pair_seq,
        }
    }
}

pub struct Snapshot {
    pub enabled: bool,
    pub state: &'static str,
    pub error: String,
    pub iface: String,
    pub ip: String,
    pub pin: String,
    pub qr_token: String,
    pub qr_left: u64,
    pub sessions: Vec<Session>,
    pub pair_seq: u64,
}
