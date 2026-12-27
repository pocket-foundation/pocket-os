// SPDX-License-Identifier: AGPL-3.0-only
//! Upload registry: in-progress transfers (shown on the handheld via STATUS
//! and in the web Upload Manager) plus a short history.

use crate::auth::unix_now;
use serde::Serialize;
use std::collections::VecDeque;
use std::sync::atomic::{AtomicBool, AtomicU64, Ordering};
use std::sync::{Arc, Mutex};

const HISTORY: usize = 30;

pub struct Upload {
    pub id: u64,
    /// "upload" | "copy" | "move"
    pub kind: &'static str,
    pub name: String,
    pub root: String,
    pub dir: String,
    pub total: u64,
    pub started: u64,
    pub bytes: AtomicU64,
    pub cancel: AtomicBool,
}

#[derive(Serialize, Clone)]
pub struct UploadView {
    pub id: u64,
    pub kind: &'static str,
    pub name: String,
    pub root: String,
    pub dir: String,
    pub bytes: u64,
    pub total: u64,
    pub started: u64,
    pub finished: u64,
    /// "active" | "done" | "failed" | "cancelled"
    pub state: String,
    pub error: String,
}

impl Upload {
    fn view(&self, state: &str, error: &str, finished: u64) -> UploadView {
        UploadView {
            id: self.id,
            kind: self.kind,
            name: self.name.clone(),
            root: self.root.clone(),
            dir: self.dir.clone(),
            bytes: self.bytes.load(Ordering::Relaxed),
            total: self.total,
            started: self.started,
            finished,
            state: state.into(),
            error: error.into(),
        }
    }
}

struct Inner {
    next_id: u64,
    active: Vec<Arc<Upload>>,
    history: VecDeque<UploadView>,
}

pub struct Uploads {
    inner: Mutex<Inner>,
    max_active: usize,
}

impl Uploads {
    pub fn new(max_active: usize) -> Uploads {
        Uploads { inner: Mutex::new(Inner { next_id: 1, active: Vec::new(), history: VecDeque::new() }), max_active }
    }

    fn lock(&self) -> std::sync::MutexGuard<'_, Inner> {
        self.inner.lock().unwrap_or_else(|e| e.into_inner())
    }

    fn is_full(&self, g: &Inner) -> bool {
        g.active.iter().filter(|u| u.kind == "upload").count() >= self.max_active
    }

    /// No room for another upload right now.
    pub fn full(&self) -> bool {
        self.is_full(&self.lock())
    }

    /// Register a transfer; `None` when the concurrency cap is reached.
    pub fn begin(&self, name: &str, root: &str, dir: &str, total: u64) -> Option<Arc<Upload>> {
        let mut g = self.lock();
        if self.is_full(&g) {
            return None;
        }
        Some(Self::add(&mut g, name, root, dir, total, "upload"))
    }

    /// A copy or a move in the background (jobs.rs).
    pub fn job(&self, name: &str, root: &str, dir: &str, total: u64, kind: &'static str) -> Arc<Upload> {
        Self::add(&mut self.lock(), name, root, dir, total, kind)
    }

    fn add(g: &mut Inner, name: &str, root: &str, dir: &str, total: u64, kind: &'static str) -> Arc<Upload> {
        let id = g.next_id;
        g.next_id += 1;
        let u = Arc::new(Upload {
            id,
            kind,
            name: name.into(),
            root: root.into(),
            dir: dir.into(),
            total,
            started: unix_now(),
            bytes: AtomicU64::new(0),
            cancel: AtomicBool::new(false),
        });
        g.active.push(u.clone());
        u
    }

    pub fn finish(&self, id: u64, state: &str, error: &str) {
        let mut g = self.lock();
        if let Some(pos) = g.active.iter().position(|u| u.id == id) {
            let u = g.active.remove(pos);
            let v = u.view(state, error, unix_now());
            g.history.push_front(v);
            g.history.truncate(HISTORY);
        }
    }

    pub fn cancel(&self, id: u64) -> bool {
        let g = self.lock();
        match g.active.iter().find(|u| u.id == id) {
            Some(u) => {
                u.cancel.store(true, Ordering::Relaxed);
                true
            }
            None => false,
        }
    }

    pub fn cancel_all(&self) {
        for u in self.lock().active.iter() {
            u.cancel.store(true, Ordering::Relaxed);
        }
    }

    pub fn active(&self) -> Vec<UploadView> {
        self.lock().active.iter().map(|u| u.view("active", "", 0)).collect()
    }

    pub fn history(&self) -> Vec<UploadView> {
        self.lock().history.iter().cloned().collect()
    }
}
