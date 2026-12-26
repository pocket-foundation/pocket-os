// SPDX-License-Identifier: AGPL-3.0-only
//! No-Intro / libretro name handling: the libretro thumbnail filename rule,
//! display-title cleanup, region / revision tags, match keys and the scored
//! matcher (docs/ux/scraper.md §3, §12.5).

use crate::index::Index;
use crate::results::{F_REGION, F_VERSION};

/// Known No-Intro region words (a "(...)" group made only of these is a region tag).
const REGIONS: &[&str] = &[
    "World", "USA", "Europe", "Japan", "Asia", "Australia", "Brazil", "Canada", "China", "Denmark",
    "Finland", "France", "Germany", "Greece", "Hong Kong", "Italy", "Korea", "Latin America",
    "Mexico", "Netherlands", "Norway", "Poland", "Portugal", "Russia", "Scandinavia", "Spain",
    "Sweden", "Taiwan", "UK", "Unknown", "United Kingdom",
];

/// Preferred region order when the ROM's own region has no art (the user's
/// "region" choice, set once at start; default world, usa, europe, japan).
static REGION_PREF: std::sync::OnceLock<Vec<String>> = std::sync::OnceLock::new();

pub fn set_region_pref(words: Vec<String>) {
    let _ = REGION_PREF.set(words);
}

fn region_pref() -> &'static [String] {
    REGION_PREF.get_or_init(|| ["world", "usa", "europe", "japan"].iter().map(|s| s.to_string()).collect())
}

/// Score thresholds (§3): >= FOUND is used, >= CHECK is held back for review.
pub const FOUND: u8 = 80;
pub const CHECK: u8 = 50;

/// libretro thumbnail rule: `&*/:\`<>?\|"` become `_` in file names.
pub fn libretro_sanitize(name: &str) -> String {
    name.chars().map(|c| if "&*/:`<>?\\|\"".contains(c) { '_' } else { c }).collect()
}

/// Splits "Title (A) (B) [C]" into ("Title", ["A", "B", "C"]) (tags without brackets).
pub fn split_tags(stem: &str) -> (String, Vec<String>) {
    let mut title = String::new();
    let mut tags = Vec::new();
    let mut depth = 0usize;
    let mut cur = String::new();
    for c in stem.chars() {
        match c {
            '(' | '[' => {
                if depth > 0 {
                    cur.push(c);
                }
                depth += 1;
            }
            ')' | ']' if depth > 0 => {
                depth -= 1;
                if depth == 0 {
                    tags.push(cur.trim().to_string());
                    cur.clear();
                } else {
                    cur.push(c);
                }
            }
            _ if depth > 0 => cur.push(c),
            _ => title.push(c),
        }
    }
    (title.split_whitespace().collect::<Vec<_>>().join(" "), tags)
}

fn is_region_tag(tag: &str) -> bool {
    !tag.is_empty() && tag.split(',').all(|p| REGIONS.iter().any(|r| r.eq_ignore_ascii_case(p.trim())))
}

fn is_revision_tag(tag: &str) -> bool {
    let t = tag.trim();
    if let Some(rest) = t.strip_prefix("Rev ") {
        return !rest.is_empty();
    }
    let b = t.as_bytes();
    b.len() >= 2 && (b[0] == b'v' || b[0] == b'V') && b[1].is_ascii_digit()
}

/// "Disc 2", "Side B" (lower-case) when the tag names a disc / side.
fn disc_of(tags: &[String]) -> Option<String> {
    tags.iter().find(|t| t.starts_with("Disc ") || t.starts_with("Side ")).map(|t| t.to_ascii_lowercase())
}

/// Hack / translation / unofficial tags: the art of the original is used, flagged `version`.
fn is_hack_tag(tag: &str) -> bool {
    let t = tag.to_ascii_lowercase();
    t.starts_with("t+") || t.starts_with("t-") || t == "h" || t.starts_with("h ") || t.starts_with("hack") || t.starts_with("translated") || t.contains("translation")
}

/// "Legend of Zelda, The - A Link to the Past" -> "The Legend of Zelda - A Link to the Past".
pub fn move_article(title: &str) -> String {
    let (head, tail) = match title.find(" - ") {
        Some(i) => (&title[..i], &title[i..]),
        None => (title, ""),
    };
    for art in ["The", "A", "An"] {
        let suffix = format!(", {art}");
        if let Some(base) = head.strip_suffix(suffix.as_str()) {
            return format!("{art} {base}{tail}");
        }
    }
    title.to_string()
}

/// Metadata derived from a No-Intro style file stem. Nothing is invented.
#[derive(Debug, Default, Clone, PartialEq, Eq)]
pub struct NameMeta {
    pub title: String,
    pub region: Option<String>,
    pub revision: Option<String>,
}

pub fn parse_meta(stem: &str) -> NameMeta {
    let (title, tags) = split_tags(stem);
    let title = move_article(&title);
    let region = tags.iter().find(|t| is_region_tag(t)).cloned();
    let revision = tags.iter().find(|t| is_revision_tag(t)).cloned();
    NameMeta { title: if title.is_empty() { stem.to_string() } else { title }, region, revision }
}

/// Loose comparison key for a title: article moved, lower-case, alphanumerics only.
pub fn title_key(title: &str) -> String {
    let t = move_article(title.trim());
    let t = t.strip_prefix("The ").unwrap_or(&t);
    t.chars().filter(|c| c.is_alphanumeric()).flat_map(|c| c.to_lowercase()).collect()
}

/// Lower-case words of a title (article moved and dropped, roman numerals II..IX as digits).
pub fn words(title: &str) -> Vec<String> {
    let t = move_article(title.trim());
    let mut out: Vec<String> = t
        .split(|c: char| !c.is_alphanumeric())
        .filter(|w| !w.is_empty())
        .map(|w| {
            let l = w.to_lowercase();
            match l.as_str() {
                "ii" => "2".into(),
                "iii" => "3".into(),
                "iv" => "4".into(),
                "vi" => "6".into(),
                "vii" => "7".into(),
                "viii" => "8".into(),
                "ix" => "9".into(),
                _ => l,
            }
        })
        .collect();
    if out.first().map(|w| w == "the" || w == "a" || w == "an").unwrap_or(false) && out.len() > 1 {
        out.remove(0);
    }
    out
}

/// Region set of a name (all region tags, split on commas, lower-case).
pub fn regions_of(tags: &[String]) -> Vec<String> {
    tags.iter().filter(|t| is_region_tag(t)).flat_map(|t| t.split(',').map(|p| p.trim().to_ascii_lowercase()).collect::<Vec<_>>()).collect()
}

/// Tags that are neither region nor language lists (for search sub-lines).
pub fn other_tags(tags: &[String]) -> Vec<String> {
    tags.iter()
        .filter(|t| !is_region_tag(t) && !(t.len() >= 2 && t.split(',').all(|p| p.trim().len() == 2 && p.trim().chars().all(|c| c.is_ascii_alphabetic()))))
        .map(|t| t.to_ascii_lowercase())
        .collect()
}

/// Stem without trailing revision / version tags ("X (USA) (Rev 1)" -> "X (USA)").
pub fn strip_revision(stem: &str) -> Option<String> {
    let mut s = stem.trim_end().to_string();
    let mut changed = false;
    loop {
        if !s.ends_with(')') {
            break;
        }
        let Some(open) = s.rfind(" (") else { break };
        if !is_revision_tag(&s[open + 2..s.len() - 1]) {
            break;
        }
        s.truncate(open);
        changed = true;
    }
    changed.then_some(s)
}

/// "Title (Region)" built from the first region tag, if the stem has more tags.
pub fn title_with_region(stem: &str) -> Option<String> {
    let (title, tags) = split_tags(stem);
    let region = tags.iter().find(|t| is_region_tag(t))?;
    let s = format!("{title} ({region})");
    (s != stem).then_some(s)
}

fn region_rank(r: &[String], mine: &[String]) -> u8 {
    if !mine.is_empty() && r == mine {
        0
    } else if r.iter().any(|x| mine.contains(x)) {
        1
    } else if let Some(p) = region_pref().iter().position(|p| r.iter().any(|x| x == p)) {
        2 + p as u8
    } else {
        9
    }
}

#[derive(Debug, Clone, PartialEq, Eq)]
pub struct Match<'a> {
    pub name: &'a str,
    pub score: u8,
    pub flags: u8,
}

/// Best entry among same-title-key candidates: region, then disc, then shortest name.
fn pick<'a>(cands: &[&'a str], mine: &[String], my_disc: &Option<String>) -> (&'a str, u8, u8) {
    let key = |n: &str| -> (u8, u8, usize) {
        let tags = split_tags(n).1;
        let d = disc_of(&tags);
        let drank = match (my_disc, &d) {
            (Some(a), Some(b)) if a == b => 0,
            (None, None) => 0,
            (_, Some(b)) if b == "disc 1" || b == "side a" => 1,
            (_, None) => 1,
            _ => 2,
        };
        (region_rank(&regions_of(&tags), mine), drank, n.len())
    };
    let best = cands.iter().copied().min_by_key(|n| key(n)).unwrap_or("");
    let (rr, dr, _) = key(best);
    let mut flags = 0;
    let mut score = 90;
    if !mine.is_empty() && rr >= 2 {
        flags |= F_REGION;
        score = 82;
    }
    if dr > 0 && my_disc.is_some() {
        flags |= F_VERSION;
        score -= 2;
    }
    (best, score, flags)
}

/// Scored match for `stem` (`alt` = gamelist or arcade title) among names that have
/// one of `kinds`. Scores: exact 100, case / revision 95, same title 90, other region
/// 80-85 (`region`), similar 50-79 (only with `similar`). Hack / translation tags on
/// the file lower the score by 5 and add `version`.
pub fn best_match<'a>(stem: &str, alt: Option<&str>, idx: &'a Index, kinds: u8, similar: bool) -> Option<Match<'a>> {
    let want = libretro_sanitize(stem);
    if let Some(n) = idx.exact(&want, kinds) {
        return Some(Match { name: n, score: 100, flags: 0 });
    }
    if let Some(n) = idx.exact_ci(&want, kinds) {
        return Some(Match { name: n, score: 95, flags: 0 });
    }
    if let Some(n) = strip_revision(&want).and_then(|s| idx.exact(&s, kinds)) {
        return Some(Match { name: n, score: 95, flags: 0 });
    }
    if let Some(a) = alt {
        if let Some(n) = idx.exact(&libretro_sanitize(a), kinds) {
            return Some(Match { name: n, score: 95, flags: 0 });
        }
    }
    let (title, tags) = split_tags(stem);
    let mine = regions_of(&tags);
    let my_disc = disc_of(&tags);
    let hack = tags.iter().any(|t| is_hack_tag(t));
    let adjust = |mut m: Match<'a>| {
        if hack {
            m.score = m.score.saturating_sub(5).max(FOUND);
            m.flags |= F_VERSION;
        }
        m
    };
    let mut keys = vec![(title_key(&title), 0u8)];
    if let Some(a) = alt {
        let k = title_key(&split_tags(a).0);
        if !k.is_empty() && !keys.iter().any(|(x, _)| *x == k) {
            keys.push((k, 2));
        }
    }
    for (key, minus) in keys.iter().filter(|(k, _)| !k.is_empty()) {
        let cands = idx.by_title_key(key, kinds);
        if cands.is_empty() {
            continue;
        }
        let (n, s, f) = pick(&cands, &mine, &my_disc);
        return Some(adjust(Match { name: n, score: s - minus, flags: f }));
    }
    if !similar {
        return None;
    }
    let mut best = similar_match(&title, &mine, idx, kinds);
    if best.is_none() {
        if let Some(a) = alt {
            best = similar_match(&split_tags(a).0, &mine, idx, kinds);
        }
    }
    best.map(|(i, s)| {
        let mut m = Match { name: idx.name(i), score: s, flags: 0 };
        if hack {
            m.flags |= F_VERSION;
        }
        m
    })
}

fn is_number(w: &str) -> bool {
    !w.is_empty() && w.chars().all(|c| c.is_ascii_digit())
}

/// Levenshtein distance with an early exit above `max`.
pub fn edit_distance(a: &str, b: &str, max: usize) -> usize {
    let a: Vec<char> = a.chars().collect();
    let b: Vec<char> = b.chars().collect();
    if a.len().abs_diff(b.len()) > max {
        return max + 1;
    }
    let mut prev: Vec<usize> = (0..=b.len()).collect();
    for i in 1..=a.len() {
        let mut cur = vec![i; b.len() + 1];
        let mut low = cur[0];
        for j in 1..=b.len() {
            let c = if a[i - 1] == b[j - 1] { 0 } else { 1 };
            cur[j] = (prev[j] + 1).min(cur[j - 1] + 1).min(prev[j - 1] + c);
            low = low.min(cur[j]);
        }
        if low > max {
            return max + 1;
        }
        prev = cur;
    }
    prev[b.len()]
}

/// Score of a similar (not equal) title, 0 when unrelated. Sequels never match their
/// parent: a number on one side only caps the score below CHECK.
pub fn similar_score(mine: &[String], theirs: &[String]) -> u8 {
    if mine.is_empty() || theirs.is_empty() {
        return 0;
    }
    let (s, l) = if mine.len() <= theirs.len() { (mine, theirs) } else { (theirs, mine) };
    let nums = |v: &[String]| v.iter().filter(|w| is_number(w)).cloned().collect::<Vec<_>>();
    let (ns, nl) = (nums(s), nums(l));
    let sequel = ns != nl && !(ns.is_empty() && nl.iter().all(|n| n == "1"));
    if s.iter().all(|w| l.contains(w)) {
        if sequel {
            return 40;
        }
        if s.len() == l.len() {
            return 79;
        }
        // Too little of the longer title matched: "Mario" vs "Mario Kart Super Circuit".
        if s.len() * 2 < l.len() || s.len() == 1 {
            return 45;
        }
        return (50 + 29 * s.len() / l.len()).min(79) as u8;
    }
    let (ka, kb) = (mine.join(""), theirs.join(""));
    if ka.chars().count() >= 6 && !sequel {
        match edit_distance(&ka, &kb, 2) {
            1 => return 70,
            2 => return 60,
            _ => {}
        }
    }
    0
}

/// Best similar-title candidate (position, score >= CHECK) for `title`.
pub fn similar_match(title: &str, mine_regions: &[String], idx: &Index, kinds: u8) -> Option<(u32, u8)> {
    let mw = words(title);
    if mw.is_empty() {
        return None;
    }
    let wi = idx.words();
    let mut by_rarity: Vec<&String> = mw.iter().filter(|w| wi.contains_key(*w)).collect();
    by_rarity.sort_by_key(|w| wi.get(*w).map(|v| v.len()).unwrap_or(usize::MAX));
    let mut cands: Vec<u32> = Vec::new();
    for w in by_rarity.iter().take(2) {
        if let Some(v) = wi.get(*w) {
            cands.extend(v.iter().take(3000));
        }
    }
    let key = mw.join("");
    if key.chars().count() >= 6 {
        let pfx: String = key.chars().take(3).collect();
        cands.extend(idx.keys_with_prefix(&pfx, 2, key.len(), 2000).into_iter().map(|(_, i)| i));
    }
    cands.sort_unstable();
    cands.dedup();
    let mut best: Option<(u32, u8, u8, usize)> = None;
    for i in cands {
        if !idx.has_kinds(i, kinds) {
            continue;
        }
        let n = idx.name(i);
        let (t, tags) = split_tags(n);
        let s = similar_score(&mw, &words(&t));
        if s < CHECK {
            continue;
        }
        let rr = region_rank(&regions_of(&tags), mine_regions);
        let better = match best {
            None => true,
            Some((_, bs, br, bl)) => s > bs || (s == bs && (rr < br || (rr == br && n.len() < bl))),
        };
        if better {
            best = Some((i, s, rr, n.len()));
        }
    }
    best.map(|(i, s, _, _)| (i, s))
}

/// Cleaned search text for a file stem (§9.1): tags dropped, `_` / `.` as spaces,
/// article to the front, version words removed.
#[allow(dead_code)] // tests / kept API
pub fn clean_title(stem: &str) -> String {
    let (t, _) = split_tags(&stem.replace('_', " "));
    let t = move_article(&t);
    let ws: Vec<String> = t
        .split_whitespace()
        .filter(|w| {
            let l = w.to_ascii_lowercase();
            !(l.starts_with('v') && l.len() > 1 && l[1..].chars().all(|c| c.is_ascii_digit() || c == '.')) && l != "rev"
        })
        .map(|w| w.replace('.', " ").trim().to_string())
        .filter(|w| !w.is_empty())
        .collect();
    ws.join(" ")
}

/// Search candidates (§9.2): positions with a tier (0 = all words in order, 1 = all
/// words, 2 = some words), ordered by tier, region, length. At most `limit`.
pub fn search(idx: &Index, query: &str, my_regions: &[String], kinds: u8, limit: usize) -> (Vec<(u32, u8)>, usize) {
    let qw = words(query);
    if qw.is_empty() {
        return (Vec::new(), 0);
    }
    let wi = idx.words();
    let mut cands: Vec<u32> = qw.iter().filter_map(|w| wi.get(w)).flat_map(|v| v.iter().copied()).collect();
    cands.sort_unstable();
    cands.dedup();
    if cands.is_empty() {
        // Partial words ("chron"): a linear scan of the title keys.
        let q = qw.join("");
        cands = (0..idx.len() as u32).filter(|&i| title_key(&split_tags(idx.name(i)).0).contains(&q)).take(5000).collect();
    }
    let mut scored: Vec<(u8, u8, usize, u32)> = Vec::new();
    for i in cands {
        if !idx.has_kinds(i, kinds) {
            continue;
        }
        let n = idx.name(i);
        let (t, tags) = split_tags(n);
        let tw = words(&t);
        let hits = qw.iter().filter(|w| tw.contains(w)).count();
        let tier = if hits == qw.len() {
            let mut pos = 0;
            let ordered = qw.iter().all(|w| match tw[pos..].iter().position(|x| x == w) {
                Some(p) => {
                    pos += p + 1;
                    true
                }
                None => false,
            });
            if ordered {
                0
            } else {
                1
            }
        } else if hits * 2 >= qw.len() && hits > 0 || title_key(&t).contains(&qw.join("")) {
            2
        } else {
            continue;
        };
        scored.push((tier, region_rank(&regions_of(&tags), my_regions), n.len(), i));
    }
    scored.sort_unstable();
    // Plenty of full matches: drop the partial ones (a common word like "advance").
    if scored.iter().filter(|s| s.0 < 2).count() >= 5 {
        scored.retain(|s| s.0 < 2);
    }
    let total = scored.len();
    (scored.into_iter().take(limit).map(|(t, _, _, i)| (i, t)).collect(), total)
}

#[cfg(test)]
mod tests {
    use super::*;

    fn idx(names: &[&str]) -> Index {
        Index::from_entries(names.iter().map(|s| (s.to_string(), 7)))
    }

    #[test]
    fn sanitize_rule() {
        assert_eq!(libretro_sanitize("Mario & Luigi: RPG?"), "Mario _ Luigi_ RPG_");
    }

    #[test]
    fn meta_from_no_intro() {
        let m = parse_meta("Legend of Zelda, The - A Link to the Past (USA) (Rev 1)");
        assert_eq!(m.title, "The Legend of Zelda - A Link to the Past");
        assert_eq!(m.region.as_deref(), Some("USA"));
        assert_eq!(m.revision.as_deref(), Some("Rev 1"));
        let m = parse_meta("Tetris (World) (En,Ja) (v1.1) [!]");
        assert_eq!(m.title, "Tetris");
        assert_eq!(m.region.as_deref(), Some("World"));
        assert_eq!(m.revision.as_deref(), Some("v1.1"));
        assert_eq!(parse_meta("mygame").title, "mygame");
    }

    #[test]
    fn revision_and_region_variants() {
        assert_eq!(strip_revision("Advance Wars (USA) (Rev 1)").as_deref(), Some("Advance Wars (USA)"));
        assert_eq!(strip_revision("Advance Wars (USA)"), None);
        assert_eq!(title_with_region("Pokemon Emerald (USA, Europe) (Beta)").as_deref(), Some("Pokemon Emerald (USA, Europe)"));
        assert_eq!(title_key("Legend of Zelda, The"), title_key("The Legend of Zelda"));
    }

    #[test]
    fn scored_match() {
        let i = idx(&["Advance Wars (USA)", "Advance Wars (Europe) (En,Fr,De,Es)", "Advance Wars 2 - Black Hole Rising (USA)", "Legend of Zelda, The - The Minish Cap (Europe) (En,Fr,De,Es,It)", "Legend of Zelda, The - The Minish Cap (USA)"]);
        let m = |s: &str| best_match(s, None, &i, 7, true).map(|m| (m.name.to_string(), m.score, m.flags));
        assert_eq!(m("Advance Wars (USA)"), Some(("Advance Wars (USA)".into(), 100, 0)));
        assert_eq!(m("advance wars (usa)"), Some(("Advance Wars (USA)".into(), 95, 0)));
        assert_eq!(m("Advance Wars (USA) (Rev 1)"), Some(("Advance Wars (USA)".into(), 95, 0)));
        assert_eq!(m("Advance Wars (Europe) (Rev 2)"), Some(("Advance Wars (Europe) (En,Fr,De,Es)".into(), 90, 0)));
        assert_eq!(m("advance wars"), Some(("Advance Wars (USA)".into(), 90, 0)));
        assert_eq!(m("Advance Wars (Japan)"), Some(("Advance Wars (USA)".into(), 82, F_REGION)));
        assert_eq!(m("The Legend of Zelda - The Minish Cap"), Some(("Legend of Zelda, The - The Minish Cap (USA)".into(), 90, 0)));
        assert_eq!(m("Advance Wars (USA) [T+Fre]").map(|x| x.2), Some(F_VERSION));
        assert_eq!(m("Unknown Game (USA)"), None);
    }

    #[test]
    fn similar_titles() {
        let i = idx(&["Chrono Trigger (USA)", "Final Fantasy III (Japan)", "Secret of Mana (USA)", "Super Mario World (USA)", "Super Mario World 2 - Yoshi's Island (USA)", "Mario Kart - Super Circuit (USA)"]);
        let m = |s: &str| best_match(s, None, &i, 7, true).map(|m| (m.name.to_string(), m.score));
        // Typos: edit distance.
        assert_eq!(m("Chrono Triger (USA)"), Some(("Chrono Trigger (USA)".into(), 70)));
        // Roman numerals are the same number, so this is the same title key? No: key differs, words agree.
        assert_eq!(m("Final Fantasy 3"), Some(("Final Fantasy III (Japan)".into(), 79)));
        // Extra words on the file: still similar, held back.
        let s = m("Secret of Mana (English Translation Edition)").unwrap();
        assert_eq!(s.0, "Secret of Mana (USA)");
        // Sequels never match the parent and the parent never matches the sequel.
        assert_eq!(m("Super Mario World 3 (USA)").map(|x| x.0), None);
        assert!(similar_score(&words("Super Mario World"), &words("Super Mario World 2 Yoshi's Island")) < CHECK);
        // Too little in common.
        assert_eq!(m("Mario"), None);
        assert!(m("Zelda 3").is_none());
    }

    #[test]
    fn discs_prefer_same_or_first() {
        let i = idx(&["Final Fantasy VII (USA) (Disc 1)", "Final Fantasy VII (USA) (Disc 2)", "Final Fantasy VII (USA) (Disc 3)"]);
        let m = best_match("Final Fantasy VII (USA) (Disc 2) (Rev 1)", None, &i, 7, false).unwrap();
        assert_eq!(m.name, "Final Fantasy VII (USA) (Disc 2)");
        let m = best_match("Final Fantasy VII (USA)", None, &i, 7, false).unwrap();
        assert_eq!(m.name, "Final Fantasy VII (USA) (Disc 1)");
    }

    #[test]
    fn arcade_alt_title() {
        let i = idx(&["Street Fighter II_ The World Warrior (World 910522)", "Metal Slug - Super Vehicle-001"]);
        let m = best_match("sf2", Some("Street Fighter II: The World Warrior (World 910522)"), &i, 7, true).unwrap();
        assert_eq!((m.name, m.score), ("Street Fighter II_ The World Warrior (World 910522)", 95));
    }

    #[test]
    fn search_and_clean() {
        assert_eq!(clean_title("Chrono Trigger (FR) v1.2"), "Chrono Trigger");
        assert_eq!(clean_title("Legend_of_Zelda, The (USA)"), "The Legend of Zelda");
        let i = idx(&["Chrono Trigger (USA)", "Chrono Trigger (Japan)", "Chrono Trigger - Jet Bike Special (Japan) (BS)", "Radical Dreamers - Nusumenai Houseki (Japan) (BS)", "Trigger Chrono (Fake)"]);
        let (r, total) = search(&i, "chrono trigger", &["japan".into()], 7, 60);
        assert_eq!(total, 4);
        assert_eq!(i.name(r[0].0), "Chrono Trigger (Japan)");
        assert_eq!(i.name(r[2].0), "Chrono Trigger (USA)");
        assert_eq!(r.last().map(|x| x.1), Some(1));
        let (r, _) = search(&i, "chron", &[], 7, 60);
        assert_eq!(r.len(), 4);
    }
}
