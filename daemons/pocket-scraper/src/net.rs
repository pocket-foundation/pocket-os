// SPDX-License-Identifier: AGPL-3.0-only
//! Polite HTTPS client: one shared agent (rustls, system CA store), a global
//! minimum gap between requests, timeouts, and one Retry-After honouring retry.

use std::sync::atomic::{AtomicBool, Ordering};
use std::sync::Mutex;
use std::thread;
use std::time::{Duration, Instant};

pub const USER_AGENT: &str = concat!("PocketOS-scraper/", env!("CARGO_PKG_VERSION"));
/// Minimum gap between request starts across all workers (<= 4 requests/s).
const MIN_GAP: Duration = Duration::from_millis(250);
const MAX_RETRY_AFTER: u64 = 30;

#[derive(Debug)]
pub enum NetErr {
    NotFound,
    /// Rate limited / refused (403, 429) after the retry.
    Limited(u16),
    /// An API quota is used up; unix time when it resets (if the server said).
    Quota(Option<u64>),
    Status(u16),
    /// TLS / certificate failure (wrong clock, missing CA store, interception).
    Tls(String),
    /// DNS, connect, timeout, reset.
    Transport(String),
}

impl std::fmt::Display for NetErr {
    fn fmt(&self, f: &mut std::fmt::Formatter<'_>) -> std::fmt::Result {
        match self {
            NetErr::NotFound => write!(f, "not found"),
            NetErr::Limited(c) => write!(f, "rate limited (http {c})"),
            NetErr::Quota(t) => write!(f, "quota used up (resets {})", t.unwrap_or(0)),
            NetErr::Status(c) => write!(f, "http {c}"),
            NetErr::Tls(m) => write!(f, "secure connection failed: {m}"),
            NetErr::Transport(m) => write!(f, "network: {m}"),
        }
    }
}

pub struct Net {
    agent: ureq::Agent,
    next_slot: Mutex<Instant>,
    /// A server has answered in this run, whatever it said.
    answered: AtomicBool,
}

impl Net {
    pub fn new() -> Net {
        let agent = ureq::AgentBuilder::new()
            .user_agent(USER_AGENT)
            .timeout_connect(Duration::from_secs(10))
            .timeout_read(Duration::from_secs(20))
            .timeout_write(Duration::from_secs(10))
            .timeout(Duration::from_secs(90))
            .redirects(3)
            .https_only(true)
            .max_idle_connections(2)
            .max_idle_connections_per_host(2)
            .build();
        Net { agent, next_slot: Mutex::new(Instant::now()), answered: AtomicBool::new(false) }
    }

    /// Blocks until this caller may start a request (global MIN_GAP spacing).
    fn pace(&self) {
        let wait = {
            let mut slot = self.next_slot.lock().unwrap_or_else(|e| e.into_inner());
            let now = Instant::now();
            let start = if *slot > now { *slot } else { now };
            *slot = start + MIN_GAP;
            start.saturating_duration_since(now)
        };
        if !wait.is_zero() {
            thread::sleep(wait);
        }
    }

    fn push_back(&self, secs: u64) {
        let mut slot = self.next_slot.lock().unwrap_or_else(|e| e.into_inner());
        let until = Instant::now() + Duration::from_secs(secs);
        if *slot < until {
            *slot = until;
        }
    }

    /// "Not in the list" comes from a list on the card, so it is also said without
    /// internet. Asks for `url` once a run, unless a server has answered already:
    /// any answer will do, no answer is the error.
    pub fn reach(&self, url: &str) -> Result<(), NetErr> {
        if self.answered.load(Ordering::Relaxed) {
            return Ok(());
        }
        match self.get(url, "*/*") {
            Err(e @ (NetErr::Transport(_) | NetErr::Tls(_))) => Err(e),
            _ => Ok(()),
        }
    }

    /// GET `url`; a 200 response is returned for streaming via `into_reader()`.
    pub fn get(&self, url: &str, accept: &str) -> Result<ureq::Response, NetErr> {
        self.get_with(url, accept, &[])
    }

    /// GET with extra headers. 2xx and 304 are Ok. A 403 / 429 carrying
    /// `X-RateLimit-Remaining: 0` (GitHub API) becomes `Quota(reset)`.
    pub fn get_with(&self, url: &str, accept: &str, headers: &[(&str, &str)]) -> Result<ureq::Response, NetErr> {
        for attempt in 0..2 {
            self.pace();
            let mut req = self.agent.get(url).set("Accept", accept);
            for (k, v) in headers {
                req = req.set(k, v);
            }
            let answer = req.call();
            if !matches!(answer, Err(ureq::Error::Transport(_))) {
                self.answered.store(true, Ordering::Relaxed);
            }
            match answer {
                Ok(r) => return Ok(r),
                Err(ureq::Error::Status(404, _)) | Err(ureq::Error::Status(410, _)) => return Err(NetErr::NotFound),
                Err(ureq::Error::Status(code, r)) => {
                    if (code == 403 || code == 429) && r.header("X-RateLimit-Remaining").map(|v| v.trim() == "0").unwrap_or(false) {
                        return Err(NetErr::Quota(r.header("X-RateLimit-Reset").and_then(|v| v.trim().parse().ok())));
                    }
                    let retry = r.header("Retry-After").and_then(|v| v.trim().parse::<u64>().ok());
                    let limited = code == 429 || code == 403 || code == 503;
                    if attempt == 0 && (code == 429 || code == 503 || (500..600).contains(&code)) {
                        self.push_back(retry.unwrap_or(5).min(MAX_RETRY_AFTER));
                        continue;
                    }
                    return Err(if limited { NetErr::Limited(code) } else { NetErr::Status(code) });
                }
                Err(ureq::Error::Transport(t)) => return Err(classify(&t)),
            }
        }
        Err(NetErr::Status(503))
    }
}

fn classify(t: &ureq::Transport) -> NetErr {
    let msg = t.to_string();
    let low = msg.to_ascii_lowercase();
    if low.contains("certificate") || low.contains("tls") || low.contains("handshake") {
        let hint = if low.contains("notvalidyet") || low.contains("expired") {
            "check the date and time".to_string()
        } else if low.contains("unknownissuer") {
            "unknown certificate issuer".to_string()
        } else {
            short(&msg)
        };
        return NetErr::Tls(hint);
    }
    let kind = match t.kind() {
        ureq::ErrorKind::Dns => "can't resolve host (no internet?)".to_string(),
        ureq::ErrorKind::ConnectionFailed => "can't connect".to_string(),
        ureq::ErrorKind::Io => "connection dropped or timed out".to_string(),
        _ => short(&msg),
    };
    NetErr::Transport(kind)
}

fn short(s: &str) -> String {
    let s = s.replace(['\n', '\t'], " ");
    s.chars().take(120).collect()
}

/// RFC 3986 percent-encoding of one path segment (unreserved characters kept).
pub fn encode_segment(s: &str) -> String {
    let mut o = String::with_capacity(s.len() * 3 / 2);
    for b in s.bytes() {
        if b.is_ascii_alphanumeric() || b"-._~".contains(&b) {
            o.push(b as char);
        } else {
            o.push_str(&format!("%{b:02X}"));
        }
    }
    o
}

#[cfg(test)]
mod tests {
    #[test]
    fn no_answer_is_an_error() {
        let n = super::Net::new();
        assert!(matches!(n.reach("https://127.0.0.1:1/"), Err(super::NetErr::Transport(_))));
        n.answered.store(true, std::sync::atomic::Ordering::Relaxed);
        assert!(n.reach("https://127.0.0.1:1/").is_ok());
    }

    #[test]
    fn encode() {
        assert_eq!(super::encode_segment("Advance Wars (USA) (Rev 1)"), "Advance%20Wars%20%28USA%29%20%28Rev%201%29");
    }
}
