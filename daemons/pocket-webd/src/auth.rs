// SPDX-License-Identifier: AGPL-3.0-only
//! Pairing credentials (PIN + one-time QR token), brute-force rate limiting
//! and browser sessions. Pure logic: every time-dependent call takes `now`
//! so the policy is unit-testable without sleeping.

use crate::rng;
use std::collections::{HashMap, VecDeque};
use std::net::IpAddr;
use std::time::{Duration, Instant, SystemTime, UNIX_EPOCH};

pub fn unix_now() -> u64 {
    SystemTime::now().duration_since(UNIX_EPOCH).map(|d| d.as_secs()).unwrap_or(0)
}

// ------------------------------------------------------------------ pairing

pub struct Pairing {
    pin: String,
    qr: Option<(String, Instant)>,
    qr_ttl: Duration,
}

impl Pairing {
    pub fn new(qr_ttl: Duration) -> Pairing {
        Pairing { pin: rng::pin6(), qr: None, qr_ttl }
    }

    /// New PIN and invalidate any outstanding QR token (§15.4 "invalidated on rotation").
    pub fn rotate(&mut self) {
        self.pin = rng::pin6();
        self.qr = None;
    }

    pub fn pin(&self) -> &str {
        &self.pin
    }

    /// Current QR token, minting a fresh one if none is live. Returns (token, seconds left).
    pub fn qr_token(&mut self, now: Instant) -> (String, u64) {
        match &self.qr {
            Some((t, exp)) if *exp > now => (t.clone(), exp.duration_since(now).as_secs()),
            _ => {
                let t = rng::hex(16);
                self.qr = Some((t.clone(), now + self.qr_ttl));
                (t, self.qr_ttl.as_secs())
            }
        }
    }

    pub fn check_pin(&self, guess: &str) -> bool {
        rng::ct_eq(self.pin.as_bytes(), guess.trim().as_bytes())
    }

    /// One-time use: a valid token is consumed; an expired one is dropped.
    pub fn take_qr(&mut self, token: &str, now: Instant) -> bool {
        let ok = match &self.qr {
            Some((t, exp)) => *exp > now && rng::ct_eq(t.as_bytes(), token.as_bytes()),
            None => false,
        };
        if ok || matches!(&self.qr, Some((_, exp)) if *exp <= now) {
            self.qr = None;
        }
        ok
    }
}

// ------------------------------------------------------------ rate limiting

/// Failed attempts allowed before the first lockout.
pub const FREE_ATTEMPTS: u32 = 5;
const BASE_LOCK: Duration = Duration::from_secs(30);
const MAX_LOCK: Duration = Duration::from_secs(15 * 60);
const STRIKE_FORGET: Duration = Duration::from_secs(60 * 60);
const GLOBAL_WINDOW: Duration = Duration::from_secs(5 * 60);
const GLOBAL_MAX_FAILS: usize = 30;
const GLOBAL_LOCK: Duration = Duration::from_secs(60);
const MAX_TRACKED_IPS: usize = 512;

struct IpState {
    fails: u32,
    strikes: u32,
    locked_until: Option<Instant>,
    last: Instant,
}

/// Per-IP progressive backoff (30 s, 60 s, 120 s ... capped at 15 min after
/// every 5 failures) plus a global circuit breaker against distributed guessing.
#[derive(Default)]
pub struct RateLimiter {
    ips: HashMap<IpAddr, IpState>,
    global: VecDeque<Instant>,
    global_until: Option<Instant>,
}

impl RateLimiter {
    /// `Err(retry_after)` while `ip` (or everyone) is locked out.
    pub fn check(&mut self, ip: IpAddr, now: Instant) -> Result<(), Duration> {
        if let Some(u) = self.global_until {
            if u > now {
                return Err(u - now);
            }
            self.global_until = None;
        }
        if let Some(s) = self.ips.get_mut(&ip) {
            if let Some(u) = s.locked_until {
                if u > now {
                    return Err(u - now);
                }
                s.locked_until = None;
            }
            if now.duration_since(s.last) > STRIKE_FORGET {
                s.strikes = 0;
                s.fails = 0;
            }
        }
        Ok(())
    }

    /// Record a failure; returns the lockout duration if one starts now.
    pub fn fail(&mut self, ip: IpAddr, now: Instant) -> Option<Duration> {
        if self.ips.len() >= MAX_TRACKED_IPS && !self.ips.contains_key(&ip) {
            // Bounded memory: forget the stalest entry.
            if let Some(old) = self.ips.iter().min_by_key(|(_, s)| s.last).map(|(k, _)| *k) {
                self.ips.remove(&old);
            }
        }
        while self.global.front().is_some_and(|t| now.duration_since(*t) > GLOBAL_WINDOW) {
            self.global.pop_front();
        }
        self.global.push_back(now);
        let mut lock = None;
        if self.global.len() >= GLOBAL_MAX_FAILS {
            self.global_until = Some(now + GLOBAL_LOCK);
            self.global.clear();
            lock = Some(GLOBAL_LOCK);
        }
        let s = self.ips.entry(ip).or_insert(IpState { fails: 0, strikes: 0, locked_until: None, last: now });
        s.last = now;
        s.fails += 1;
        if s.fails >= FREE_ATTEMPTS {
            s.fails = 0;
            s.strikes = s.strikes.saturating_add(1);
            let mult = 1u32 << (s.strikes - 1).min(10);
            let d = (BASE_LOCK * mult).min(MAX_LOCK);
            s.locked_until = Some(now + d);
            lock = Some(lock.map_or(d, |g: Duration| g.max(d)));
        }
        lock
    }

    pub fn success(&mut self, ip: IpAddr) {
        self.ips.remove(&ip);
    }
}

// ----------------------------------------------------------------- sessions

#[derive(Clone, Debug)]
pub struct Session {
    pub id: String,
    pub csrf: String,
    pub label: String,
    pub ip: IpAddr,
    pub created: Instant,
    pub created_unix: u64,
    pub last_seen: Instant,
    pub last_seen_unix: u64,
}

pub struct Sessions {
    by_token: HashMap<String, Session>,
    idle: Duration,
    max_age: Duration,
    cap: usize,
    /// Changed since the last save (see `export`): a paired browser survives a
    /// daemon restart or a reboot.
    dirty: bool,
}

/// `touch` marks the set dirty only when last_seen moved this far, so a busy
/// browser does not rewrite the file every request.
const TOUCH_SAVE_SECS: u64 = 300;

impl Sessions {
    pub fn new(idle: Duration, max_age: Duration, cap: usize) -> Sessions {
        Sessions { by_token: HashMap::new(), idle, max_age, cap, dirty: false }
    }

    /// Text form for the sessions file, one per line:
    /// `token id csrf created_unix last_seen_unix ip label...`
    pub fn export(&self) -> String {
        let mut out = String::new();
        for (t, s) in &self.by_token {
            let label: String = s.label.chars().filter(|c| !c.is_control()).collect();
            out.push_str(&format!("{t} {} {} {} {} {} {label}\n", s.id, s.csrf, s.created_unix, s.last_seen_unix, s.ip));
        }
        out
    }

    /// Load `export` output. Wall-clock ages become `Instant`s relative to `now`;
    /// expired or malformed lines are dropped.
    pub fn import(&mut self, text: &str, now: Instant) {
        let unix = unix_now();
        for line in text.lines() {
            let f: Vec<&str> = line.splitn(7, ' ').collect();
            if f.len() < 6 || f[0].len() != 64 || !f[0].bytes().all(|b| b.is_ascii_hexdigit()) {
                continue;
            }
            let (Ok(cu), Ok(lu), Ok(ip)) = (f[3].parse::<u64>(), f[4].parse::<u64>(), f[5].parse::<IpAddr>()) else { continue };
            let ago = |t: u64| now.checked_sub(Duration::from_secs(unix.saturating_sub(t)));
            let (Some(created), Some(last_seen)) = (ago(cu), ago(lu)) else { continue };
            let s = Session {
                id: f[1].to_string(),
                csrf: f[2].to_string(),
                label: f.get(6).unwrap_or(&"").to_string(),
                ip,
                created,
                created_unix: cu,
                last_seen,
                last_seen_unix: lu,
            };
            if !self.expired(&s, now) && self.by_token.len() < self.cap {
                self.by_token.insert(f[0].to_string(), s);
            }
        }
    }

    /// True once after a change worth saving.
    pub fn take_dirty(&mut self) -> bool {
        std::mem::replace(&mut self.dirty, false)
    }

    pub fn max_age(&self) -> Duration {
        self.max_age
    }
    pub fn idle(&self) -> Duration {
        self.idle
    }

    /// Mint a session. Returns the secret cookie token (256-bit) and the session.
    pub fn create(&mut self, label: String, ip: IpAddr, now: Instant) -> (String, Session) {
        self.prune(now);
        while self.by_token.len() >= self.cap {
            let oldest = self.by_token.iter().min_by_key(|(_, s)| s.last_seen).map(|(k, _)| k.clone());
            match oldest {
                Some(k) => {
                    self.by_token.remove(&k);
                }
                None => break,
            }
        }
        let token = rng::hex(32);
        let ts = unix_now();
        let s = Session {
            id: rng::hex(4),
            csrf: rng::hex(16),
            label,
            ip,
            created: now,
            created_unix: ts,
            last_seen: now,
            last_seen_unix: ts,
        };
        self.by_token.insert(token.clone(), s.clone());
        self.dirty = true;
        (token, s)
    }

    fn expired(&self, s: &Session, now: Instant) -> bool {
        now.duration_since(s.last_seen) >= self.idle || now.duration_since(s.created) >= self.max_age
    }

    /// Validate a cookie token, refresh `last_seen`. Expired sessions are removed.
    pub fn touch(&mut self, token: &str, now: Instant) -> Option<Session> {
        let expired = self.expired(self.by_token.get(token)?, now);
        if expired {
            self.by_token.remove(token);
            self.dirty = true;
            return None;
        }
        let s = self.by_token.get_mut(token)?;
        let ts = unix_now();
        if ts.saturating_sub(s.last_seen_unix) >= TOUCH_SAVE_SECS {
            self.dirty = true;
        }
        s.last_seen = now;
        s.last_seen_unix = ts;
        Some(s.clone())
    }

    pub fn prune(&mut self, now: Instant) {
        let (idle, max_age) = (self.idle, self.max_age);
        self.by_token
            .retain(|_, s| now.duration_since(s.last_seen) < idle && now.duration_since(s.created) < max_age);
    }

    pub fn revoke_id(&mut self, id: &str) -> bool {
        let before = self.by_token.len();
        self.by_token.retain(|_, s| s.id != id);
        let gone = before != self.by_token.len();
        self.dirty |= gone;
        gone
    }

    /// Still paired? (Long streams check it: a revoke must end them too.)
    pub fn has_id(&self, id: &str) -> bool {
        self.by_token.values().any(|s| s.id == id)
    }

    pub fn rename(&mut self, id: &str, label: &str) -> bool {
        let s = self.by_token.values_mut().find(|s| s.id == id);
        self.dirty |= s.is_some();
        s.map(|s| s.label = label.into()).is_some()
    }

    pub fn revoke_all(&mut self) {
        self.dirty |= !self.by_token.is_empty();
        self.by_token.clear();
    }

    pub fn list(&mut self, now: Instant) -> Vec<Session> {
        self.prune(now);
        let mut v: Vec<Session> = self.by_token.values().cloned().collect();
        v.sort_by_key(|s| s.created_unix);
        v
    }
}

/// Short human label from a User-Agent ("firefox on android"); never trusted.
pub fn ua_label(ua: &str) -> String {
    let u = ua.to_ascii_lowercase();
    let browser = if u.contains("edg/") {
        "edge"
    } else if u.contains("firefox/") {
        "firefox"
    } else if u.contains("chrome/") || u.contains("crios/") {
        "chrome"
    } else if u.contains("safari/") {
        "safari"
    } else if u.contains("curl/") {
        "curl"
    } else {
        "browser"
    };
    let os = if u.contains("android") {
        "android"
    } else if u.contains("iphone") {
        "iphone"
    } else if u.contains("ipad") {
        "ipad"
    } else if u.contains("windows") {
        "windows"
    } else if u.contains("mac os") || u.contains("macintosh") {
        "macos"
    } else if u.contains("linux") {
        "linux"
    } else {
        ""
    };
    if os.is_empty() {
        browser.to_string()
    } else {
        format!("{browser} on {os}")
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    use std::net::Ipv4Addr;

    fn ip(n: u8) -> IpAddr {
        IpAddr::V4(Ipv4Addr::new(192, 168, 1, n))
    }

    #[test]
    fn pin_rotation_and_check() {
        let mut p = Pairing::new(Duration::from_secs(60));
        let pin = p.pin().to_string();
        assert!(p.check_pin(&pin));
        assert!(!p.check_pin("abcdef"));
        p.rotate();
        // Probability of the same PIN twice is 1e-6; regenerate until different to keep the test deterministic.
        while p.pin() == pin {
            p.rotate();
        }
        assert!(!p.check_pin(&pin));
    }

    #[test]
    fn qr_token_one_time_and_expiry() {
        let t0 = Instant::now();
        let mut p = Pairing::new(Duration::from_secs(60));
        let (tok, left) = p.qr_token(t0);
        assert_eq!(left, 60);
        assert_eq!(tok.len(), 32);
        // Same token while live.
        assert_eq!(p.qr_token(t0 + Duration::from_secs(10)).0, tok);
        assert!(!p.take_qr("deadbeef", t0));
        assert!(p.take_qr(&tok, t0 + Duration::from_secs(5)));
        assert!(!p.take_qr(&tok, t0 + Duration::from_secs(6)), "token must be single use");
        // Expiry.
        let (tok2, _) = p.qr_token(t0 + Duration::from_secs(7));
        assert_ne!(tok2, tok);
        assert!(!p.take_qr(&tok2, t0 + Duration::from_secs(7 + 61)));
        // Rotation invalidates the QR token.
        let (tok3, _) = p.qr_token(t0 + Duration::from_secs(200));
        p.rotate();
        assert!(!p.take_qr(&tok3, t0 + Duration::from_secs(201)));
    }

    #[test]
    fn rate_limit_progressive_lockout() {
        let t0 = Instant::now();
        let mut rl = RateLimiter::default();
        for i in 0..FREE_ATTEMPTS - 1 {
            assert!(rl.check(ip(2), t0).is_ok());
            assert_eq!(rl.fail(ip(2), t0 + Duration::from_millis(i as u64)), None);
        }
        let d1 = rl.fail(ip(2), t0).expect("5th failure locks");
        assert_eq!(d1, Duration::from_secs(30));
        assert!(rl.check(ip(2), t0 + Duration::from_secs(10)).is_err());
        // Another IP is unaffected.
        assert!(rl.check(ip(3), t0).is_ok());
        // After the lock expires, five more failures double the lock.
        let t1 = t0 + Duration::from_secs(31);
        assert!(rl.check(ip(2), t1).is_ok());
        for _ in 0..FREE_ATTEMPTS - 1 {
            assert_eq!(rl.fail(ip(2), t1), None);
        }
        assert_eq!(rl.fail(ip(2), t1), Some(Duration::from_secs(60)));
        let err = rl.check(ip(2), t1 + Duration::from_secs(1)).unwrap_err();
        assert_eq!(err, Duration::from_secs(59));
        // Success clears the history.
        rl.success(ip(2));
        assert!(rl.check(ip(2), t1 + Duration::from_secs(2)).is_ok());
    }

    #[test]
    fn rate_limit_caps_at_fifteen_minutes() {
        let mut now = Instant::now();
        let mut rl = RateLimiter::default();
        let mut last = Duration::ZERO;
        for _ in 0..12 {
            for _ in 0..FREE_ATTEMPTS {
                if let Some(d) = rl.fail(ip(9), now) {
                    last = d;
                }
            }
            now += last + Duration::from_secs(1);
        }
        assert_eq!(last, Duration::from_secs(15 * 60));
    }

    #[test]
    fn rate_limit_global_breaker() {
        let t0 = Instant::now();
        let mut rl = RateLimiter::default();
        // 30 distinct IPs, one failure each: none hit the per-IP limit...
        for n in 0..29u8 {
            assert_eq!(rl.fail(ip(n), t0), None);
        }
        // ...but the 30th failure trips the global breaker for everyone.
        assert_eq!(rl.fail(ip(100), t0), Some(Duration::from_secs(60)));
        assert!(rl.check(ip(200), t0 + Duration::from_secs(1)).is_err());
        assert!(rl.check(ip(200), t0 + Duration::from_secs(61)).is_ok());
    }

    #[test]
    fn session_idle_and_absolute_expiry() {
        let t0 = Instant::now();
        let mut s = Sessions::new(Duration::from_secs(30 * 60), Duration::from_secs(24 * 3600), 8);
        let (tok, sess) = s.create("firefox on linux".into(), ip(5), t0);
        assert_eq!(tok.len(), 64);
        assert_eq!(sess.csrf.len(), 32);
        assert!(s.touch(&tok, t0 + Duration::from_secs(29 * 60)).is_some());
        // Idle timer was refreshed by the touch above.
        assert!(s.touch(&tok, t0 + Duration::from_secs(58 * 60)).is_some());
        // Idle expiry.
        assert!(s.touch(&tok, t0 + Duration::from_secs(58 * 60 + 30 * 60)).is_none());
        assert!(s.touch(&tok, t0 + Duration::from_secs(58 * 60 + 1)).is_none(), "expired session is removed");
        // Absolute expiry even with constant activity.
        let (tok2, _) = s.create("x".into(), ip(5), t0);
        let mut t = t0;
        for _ in 0..60 {
            t += Duration::from_secs(29 * 60);
            if t.duration_since(t0) >= Duration::from_secs(24 * 3600) {
                assert!(s.touch(&tok2, t).is_none());
                return;
            }
            assert!(s.touch(&tok2, t).is_some());
        }
        panic!("absolute expiry never hit");
    }

    #[test]
    fn sessions_survive_export_import() {
        let t0 = Instant::now();
        let mut a = Sessions::new(Duration::from_secs(3600), Duration::from_secs(86400), 8);
        let (tok, s) = a.create("firefox on mac".into(), "192.168.1.5".parse().unwrap(), t0);
        assert!(a.take_dirty(), "create marks dirty");
        assert!(!a.take_dirty());
        let mut b = Sessions::new(Duration::from_secs(3600), Duration::from_secs(86400), 8);
        b.import(&a.export(), Instant::now());
        let got = b.touch(&tok, Instant::now()).expect("session restored");
        assert_eq!((got.id, got.csrf, got.label), (s.id, s.csrf, s.label));
        let mut c = Sessions::new(Duration::from_secs(3600), Duration::from_secs(86400), 8);
        c.import("zz bad line\n", Instant::now());
        assert!(c.list(Instant::now()).is_empty());
    }

    #[test]
    fn session_cap_and_revoke() {
        let t0 = Instant::now();
        let mut s = Sessions::new(Duration::from_secs(600), Duration::from_secs(3600), 2);
        let (a, sa) = s.create("a".into(), ip(1), t0);
        let (b, _) = s.create("b".into(), ip(1), t0 + Duration::from_secs(1));
        s.touch(&b, t0 + Duration::from_secs(2));
        let (c, _) = s.create("c".into(), ip(1), t0 + Duration::from_secs(3));
        assert!(s.touch(&a, t0 + Duration::from_secs(4)).is_none(), "least recently seen evicted");
        assert!(s.touch(&b, t0 + Duration::from_secs(4)).is_some());
        assert!(!s.revoke_id(&sa.id));
        let cid = s.touch(&c, t0 + Duration::from_secs(4)).unwrap().id;
        assert!(s.revoke_id(&cid));
        assert!(s.touch(&c, t0 + Duration::from_secs(5)).is_none());
        s.revoke_all();
        assert!(s.touch(&b, t0 + Duration::from_secs(5)).is_none());
    }

    #[test]
    fn ua_labels() {
        assert_eq!(ua_label("Mozilla/5.0 (X11; Linux x86_64; rv:120.0) Gecko/20100101 Firefox/120.0"), "firefox on linux");
        assert_eq!(
            ua_label("Mozilla/5.0 (iPhone; CPU iPhone OS 17_0 like Mac OS X) AppleWebKit/605.1.15 Version/17.0 Mobile/15E148 Safari/604.1"),
            "safari on iphone"
        );
        assert_eq!(ua_label("curl/8.5.0"), "curl");
    }
}
