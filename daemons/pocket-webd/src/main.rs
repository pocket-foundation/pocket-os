// SPDX-License-Identifier: AGPL-3.0-only
// Copyright (C) PocketOS contributors
//! pocket-webd: PocketOS LAN Web Companion.
//!
//! Disabled by default. The handheld UI toggles it over a Unix control socket
//! (see control.rs / docs/web-companion.md). While enabled it serves a small
//! embedded web app on one private LAN IPv4 address, with PIN / QR pairing,
//! cookie sessions, CSRF protection and a sandboxed file explorer.

mod auth;
mod config;
mod control;
mod film;
mod games;
mod http;
mod jobs;
mod media;
mod music;
mod netif;
mod places;
mod player;
mod power;
mod presence;
mod qr;
mod rng;
mod sandbox;
mod songpic;
mod state;
mod uploads;

use std::time::Duration;
use tokio::signal::unix::{signal, SignalKind};

fn main() {
    // One I/O thread plus a small blocking pool for filesystem work keeps the
    // footprint low on the A133P.
    let rt = tokio::runtime::Builder::new_current_thread()
        .enable_io()
        .enable_time()
        .max_blocking_threads(4)
        .thread_keep_alive(Duration::from_secs(10))
        .build()
        .expect("tokio runtime");
    rt.block_on(run());
}

async fn run() {
    let cfg = config::Config::from_env();
    let app = state::Shared::new(cfg);
    let listener = match control::bind(&app) {
        Ok(l) => l,
        Err(e) => {
            eprintln!("pocket-webd: cannot bind control socket {}: {e}", app.cfg.control_sock.display());
            std::process::exit(1);
        }
    };
    eprintln!("pocket-webd {}: control socket {}", env!("CARGO_PKG_VERSION"), app.cfg.control_sock.display());
    for (id, p) in app.roots.ids() {
        eprintln!("pocket-webd: root {id} -> {}", p.display());
    }

    // Survive restarts only if the user left it enabled (§15.3).
    let start_enabled = app.load_enabled() || std::env::var("POCKET_WEBD_ENABLE").is_ok_and(|v| v == "1");
    if start_enabled {
        app.set_enabled(true, false).await;
    }

    tokio::spawn(control::serve(app.clone(), listener));

    // Supervisor: follow IP changes / Wi-Fi coming up, retry after port conflicts.
    // Only while enabled: disabled, it sleeps until set_enabled notifies it (no
    // 3 s wakeups on a device whose companion is off).
    let sup = app.clone();
    tokio::spawn(async move {
        let mut tick = tokio::time::interval(Duration::from_secs(3));
        tick.set_missed_tick_behavior(tokio::time::MissedTickBehavior::Delay);
        loop {
            sup.save_sessions();
            if sup.lock().enabled {
                tick.tick().await;
                if sup.lock().enabled {
                    sup.reconcile().await;
                }
            } else {
                sup.supervisor.notified().await;
                tick.reset();
            }
        }
    });

    let mut term = signal(SignalKind::terminate()).expect("SIGTERM handler");
    let mut int = signal(SignalKind::interrupt()).expect("SIGINT handler");
    tokio::select! {
        _ = term.recv() => {}
        _ = int.recv() => {}
    }
    eprintln!("pocket-webd: shutting down");
    app.save_sessions();
    app.uploads.cancel_all();
    let _ = std::fs::remove_file(&app.cfg.control_sock);
}
