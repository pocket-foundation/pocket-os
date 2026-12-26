// SPDX-License-Identifier: AGPL-3.0-only
//! Non-destructive ES-DE gamelist.xml merge. Only missing fields are added (a
//! <name> equal to the bare file stem counts as missing); user-edited values,
//! unknown tags, comments and formatting are kept byte for byte. The original
//! file is copied once to gamelist.xml.bak; writes are atomic (tmp + rename).

use std::collections::HashMap;
use std::fs;
use std::io::{self, Write};
use std::path::{Path, PathBuf};

const MAX_BYTES: u64 = 8 * 1024 * 1024;

#[derive(Debug, Clone, Default)]
pub struct Update {
    pub rel: String,
    pub stem: String,
    pub name: Option<String>,
    pub region: Option<String>,
    pub revision: Option<String>,
    pub image: Option<String>,
    /// The existing <image> is one this tool wrote earlier: it may be replaced.
    pub image_ours: bool,
    /// More ES-DE fields (desc, genre, players, releasedate, developer, publisher,
    /// rating): added only when missing, like the others.
    pub extra: Vec<(&'static str, String)>,
    /// "replace everything": name and details overwrite what is there.
    pub replace: bool,
    /// Details asked for again: `extra` overwrites what is there, the name does not.
    pub refresh: bool,
}

/// gamelist.xml locations the UI reads (games_rules.c), in its order.
pub fn candidates(root: &Path, sysdir: &Path, folder: &str) -> [PathBuf; 3] {
    [
        sysdir.join("gamelist.xml"),
        root.join("gamelists").join(folder).join("gamelist.xml"),
        root.join("..").join("ES-DE").join("gamelists").join(folder).join("gamelist.xml"),
    ]
}

/// The file to write: the ES-DE one if present, else an existing legacy one, else a new ES-DE one.
pub fn primary(c: &[PathBuf; 3]) -> PathBuf {
    if c[2].is_file() {
        return c[2].clone();
    }
    c.iter().find(|p| p.is_file()).cloned().unwrap_or_else(|| c[2].clone())
}

pub fn xml_escape(s: &str) -> String {
    let mut o = String::with_capacity(s.len());
    for ch in s.chars() {
        match ch {
            '&' => o.push_str("&amp;"),
            '<' => o.push_str("&lt;"),
            '>' => o.push_str("&gt;"),
            '"' => o.push_str("&quot;"),
            '\'' => o.push_str("&apos;"),
            c => o.push(c),
        }
    }
    o
}

fn xml_unescape(s: &str) -> String {
    let s = s.trim();
    let s = s.strip_prefix("<![CDATA[").and_then(|x| x.strip_suffix("]]>")).unwrap_or(s);
    s.replace("&lt;", "<").replace("&gt;", ">").replace("&quot;", "\"").replace("&apos;", "'").replace("&amp;", "&")
}

/// Content span (start, end) of the first <tag>...</tag> inside `blk`.
fn field(blk: &str, tag: &str) -> Option<(usize, usize)> {
    let open = format!("<{tag}>");
    let close = format!("</{tag}>");
    let s = blk.find(&open)? + open.len();
    let e = s + blk[s..].find(&close)?;
    Some((s, e))
}

fn norm_path(p: &str) -> String {
    let mut p = p.trim();
    while let Some(r) = p.strip_prefix("./") {
        p = r;
    }
    p.to_string()
}

/// Game blocks: (rel path, block content start, block content end) in file order.
fn blocks(doc: &str) -> Vec<(String, usize, usize)> {
    let mut out = Vec::new();
    let mut at = 0;
    while let Some(off) = doc[at..].find("<game") {
        let g = at + off;
        let after = doc.as_bytes().get(g + 5).copied().unwrap_or(b'x');
        if after != b'>' && !after.is_ascii_whitespace() {
            at = g + 5;
            continue;
        }
        let Some(gt) = doc[g..].find('>') else { break };
        let start = g + gt + 1;
        let Some(len) = doc[start..].find("</game>") else { break };
        let end = start + len;
        if let Some((s, e)) = field(&doc[start..end], "path") {
            out.push((norm_path(&xml_unescape(&doc[start + s..start + e])), start, end));
        }
        at = end + 7;
    }
    out
}

/// What the gamelists already say about a game.
#[derive(Debug, Default, Clone)]
pub struct Known {
    /// A <name> that is not just the file stem (user-edited or scraped before).
    pub name: Option<String>,
    /// First non-empty <image>/<cover>/<thumbnail> value (raw, unresolved).
    pub image: Option<String>,
    pub year: bool,
    pub maker: bool,
    pub genre: bool,
    pub players: bool,
}

/// Collects existing fields from `files`, keyed by normalised rel path.
pub fn known_fields(files: &[PathBuf], stems: &HashMap<String, String>) -> HashMap<String, Known> {
    let mut known: HashMap<String, Known> = HashMap::new();
    for f in files {
        let Some(doc) = read_doc(f) else { continue };
        for (rel, s, e) in blocks(&doc) {
            let blk = &doc[s..e];
            let name = field(blk, "name").map(|(a, b)| xml_unescape(&blk[a..b])).filter(|n| !n.is_empty());
            let user_name = name.filter(|n| stems.get(&rel).map(|st| n != st).unwrap_or(true));
            let image = ["cover", "image", "thumbnail"]
                .iter()
                .filter_map(|t| field(blk, t).map(|(a, b)| xml_unescape(&blk[a..b])))
                .find(|v| !v.is_empty());
            let has = |t: &str| field(blk, t).map(|(a, b)| !blk[a..b].trim().is_empty()).unwrap_or(false);
            let k = known.entry(rel).or_default();
            k.year |= has("releasedate");
            k.maker |= has("developer") || has("publisher");
            k.genre |= has("genre");
            k.players |= has("players");
            if user_name.is_some() {
                k.name = user_name;
            }
            if image.is_some() {
                k.image = image;
            }
        }
    }
    known
}

fn read_doc(p: &Path) -> Option<String> {
    let m = fs::metadata(p).ok()?;
    if !m.is_file() || m.len() > MAX_BYTES {
        return None;
    }
    String::from_utf8(fs::read(p).ok()?).ok()
}

/// Merges `updates` into `file`. Returns the number of games changed.
pub fn merge(file: &Path, updates: &[Update], dry_run: bool) -> io::Result<usize> {
    let existed = file.is_file();
    let doc = if existed {
        if fs::metadata(file)?.len() > MAX_BYTES {
            return Err(io::Error::new(io::ErrorKind::InvalidData, "gamelist.xml too large"));
        }
        String::from_utf8(fs::read(file)?).map_err(|_| io::Error::new(io::ErrorKind::InvalidData, "gamelist.xml is not utf-8"))?
    } else {
        "<?xml version=\"1.0\"?>\n<gameList>\n</gameList>\n".to_string()
    };
    let index: HashMap<String, (usize, usize)> = blocks(&doc).into_iter().map(|(r, s, e)| (r, (s, e))).collect();
    let mut edits: Vec<(usize, usize, String)> = Vec::new(); // (pos, remove len, insert)
    let mut appended = String::new();
    let mut changed = 0;
    for u in updates {
        let extra: Vec<(&str, Option<String>)> = u.extra.iter().map(|(t, v)| (*t, Some(v.clone()))).collect();
        let mut fields: Vec<(&str, &Option<String>)> = vec![("name", &u.name), ("region", &u.region), ("revision", &u.revision), ("image", &u.image)];
        fields.extend(extra.iter().map(|(t, v)| (*t, v)));
        if let Some(&(s, e)) = index.get(&u.rel) {
            let blk = &doc[s..e];
            let mut add = String::new();
            let mut touched = false;
            for &(tag, val) in &fields {
                let Some(v) = val else { continue };
                match field(blk, tag) {
                    Some((a, b)) if tag == "name" && xml_unescape(&blk[a..b]) == u.stem && *v != u.stem => {
                        edits.push((s + a, b - a, xml_escape(v)));
                        touched = true;
                    }
                    Some((a, b)) if tag == "image" && u.image_ours && xml_unescape(&blk[a..b]) != *v => {
                        edits.push((s + a, b - a, xml_escape(v)));
                        touched = true;
                    }
                    Some((a, b)) if (u.replace || u.refresh && u.extra.iter().any(|(t, _)| *t == tag)) && tag != "image" && tag != "region" && tag != "revision" && xml_unescape(&blk[a..b]) != *v => {
                        edits.push((s + a, b - a, xml_escape(v)));
                        touched = true;
                    }
                    Some((a, b)) if !blk[a..b].trim().is_empty() => {}
                    Some((a, b)) => {
                        edits.push((s + a, b - a, xml_escape(v)));
                        touched = true;
                    }
                    None => {
                        add.push_str(&format!("\n\t\t<{tag}>{}</{tag}>", xml_escape(v)));
                        touched = true;
                    }
                }
            }
            if !add.is_empty() {
                let trimmed = blk.trim_end().len();
                edits.push((s + trimmed, 0, add));
            }
            changed += touched as usize;
        } else {
            let mut g = format!("\t<game>\n\t\t<path>./{}</path>\n", xml_escape(&u.rel));
            for &(tag, val) in &fields {
                if let Some(v) = val {
                    g.push_str(&format!("\t\t<{tag}>{}</{tag}>\n", xml_escape(v)));
                }
            }
            g.push_str("\t</game>\n");
            appended.push_str(&g);
            changed += 1;
        }
    }
    if changed == 0 || dry_run {
        return Ok(changed);
    }
    if !appended.is_empty() {
        let pos = doc.rfind("</gameList>").ok_or_else(|| io::Error::new(io::ErrorKind::InvalidData, "gamelist.xml has no </gameList>"))?;
        let line_start = doc[..pos].rfind('\n').map(|i| i + 1).unwrap_or(pos);
        let at = if doc[line_start..pos].trim().is_empty() { line_start } else { pos };
        edits.push((at, 0, appended));
    }
    write_edits(file, existed, &doc, edits)?;
    Ok(changed)
}

/// Forced edit of one game's `<tag>`: Some = set (element added when missing, the
/// game block created when missing), None = remove the element. Returns true when
/// the file changed. Used by `set` (name shown, removed art) and `delete-art`.
#[allow(dead_code)] // tests / kept API
pub fn edit(file: &Path, rel: &str, tag: &str, value: Option<&str>, dry_run: bool) -> io::Result<bool> {
    edit_many(file, &[(rel.to_string(), tag, value.map(str::to_string))], dry_run).map(|n| n > 0)
}

/// Several forced edits in one write. `(rel, tag, value)`.
pub fn edit_many(file: &Path, edits_in: &[(String, &str, Option<String>)], dry_run: bool) -> io::Result<usize> {
    let existed = file.is_file();
    let doc = if existed {
        if fs::metadata(file)?.len() > MAX_BYTES {
            return Err(io::Error::new(io::ErrorKind::InvalidData, "gamelist.xml too large"));
        }
        String::from_utf8(fs::read(file)?).map_err(|_| io::Error::new(io::ErrorKind::InvalidData, "gamelist.xml is not utf-8"))?
    } else {
        "<?xml version=\"1.0\"?>\n<gameList>\n</gameList>\n".to_string()
    };
    let index: HashMap<String, (usize, usize)> = blocks(&doc).into_iter().map(|(r, s, e)| (r, (s, e))).collect();
    let mut edits: Vec<(usize, usize, String)> = Vec::new();
    let mut appended = String::new();
    let mut changed = 0;
    for (rel, tag, val) in edits_in {
        if let Some(&(s, e)) = index.get(rel) {
            let blk = &doc[s..e];
            match (field(blk, tag), val) {
                (Some((a, b)), Some(v)) => {
                    if xml_unescape(&blk[a..b]) != *v {
                        edits.push((s + a, b - a, xml_escape(v)));
                        changed += 1;
                    }
                }
                (Some((a, b)), None) => {
                    // Remove "<tag>...</tag>" plus the indentation before it.
                    let open = a - tag.len() - 2;
                    let close = b + tag.len() + 3;
                    let line_start = blk[..open].rfind('\n').filter(|&i| blk[i + 1..open].trim().is_empty()).unwrap_or(open);
                    edits.push((s + line_start, close - line_start, String::new()));
                    changed += 1;
                }
                (None, Some(v)) => {
                    let trimmed = blk.trim_end().len();
                    edits.push((s + trimmed, 0, format!("\n\t\t<{tag}>{}</{tag}>", xml_escape(v))));
                    changed += 1;
                }
                (None, None) => {}
            }
        } else if let Some(v) = val {
            appended.push_str(&format!("\t<game>\n\t\t<path>./{}</path>\n\t\t<{tag}>{}</{tag}>\n\t</game>\n", xml_escape(rel), xml_escape(v)));
            changed += 1;
        }
    }
    if changed == 0 || dry_run {
        return Ok(changed);
    }
    if !appended.is_empty() {
        let pos = doc.rfind("</gameList>").ok_or_else(|| io::Error::new(io::ErrorKind::InvalidData, "gamelist.xml has no </gameList>"))?;
        let line_start = doc[..pos].rfind('\n').map(|i| i + 1).unwrap_or(pos);
        let at = if doc[line_start..pos].trim().is_empty() { line_start } else { pos };
        edits.push((at, 0, appended));
    }
    write_edits(file, existed, &doc, edits)?;
    Ok(changed)
}

fn write_edits(file: &Path, existed: bool, doc: &str, mut edits: Vec<(usize, usize, String)>) -> io::Result<()> {
    edits.sort_by_key(|e| std::cmp::Reverse(e.0));
    let mut out = doc.to_string();
    for (pos, del, ins) in edits {
        out.replace_range(pos..pos + del, &ins);
    }
    if let Some(dir) = file.parent() {
        fs::create_dir_all(dir)?;
    }
    if existed {
        let bak = file.with_extension("xml.bak");
        if !bak.exists() {
            fs::copy(file, &bak)?;
        }
    }
    let tmp = file.with_extension("xml.tmp");
    {
        let mut f = fs::File::create(&tmp)?;
        f.write_all(out.as_bytes())?;
        f.sync_all()?;
    }
    fs::rename(&tmp, file)
}

#[cfg(test)]
mod tests {
    use super::*;

    fn upd(rel: &str, stem: &str, name: &str) -> Update {
        Update { rel: rel.into(), stem: stem.into(), name: Some(name.into()), region: Some("USA".into()), revision: None, image: Some("./x.png".into()), image_ours: false, extra: vec![("genre", "Strategy".into())], replace: false, refresh: false }
    }

    #[test]
    fn merge_keeps_user_fields() {
        let dir = std::env::temp_dir().join(format!("pocket-scraper-gl-{}", std::process::id()));
        fs::create_dir_all(&dir).unwrap();
        let f = dir.join("gamelist.xml");
        let orig = "<?xml version=\"1.0\"?>\n<gameList>\n\t<game>\n\t\t<path>./A (USA).gba</path>\n\t\t<name>My Own Name</name>\n\t\t<favorite>true</favorite>\n\t</game>\n\t<game>\n\t\t<path>./B &amp; C (USA).gba</path>\n\t\t<name>B &amp; C (USA)</name>\n\t</game>\n</gameList>\n";
        fs::write(&f, orig).unwrap();
        let n = merge(&f, &[upd("A (USA).gba", "A (USA)", "A"), upd("B & C (USA).gba", "B & C (USA)", "B & C"), upd("Sub/D (USA).gba", "D (USA)", "D")], false).unwrap();
        assert_eq!(n, 3);
        let out = fs::read_to_string(&f).unwrap();
        assert!(out.contains("<name>My Own Name</name>"));
        assert!(out.contains("<favorite>true</favorite>"));
        assert!(out.contains("<name>B &amp; C</name>"));
        assert!(out.contains("<path>./Sub/D (USA).gba</path>"));
        assert_eq!(out.matches("<region>USA</region>").count(), 3);
        assert!(out.trim_end().ends_with("</gameList>"));
        assert_eq!(fs::read_to_string(dir.join("gamelist.xml.bak")).unwrap(), orig);
        assert!(out.contains("<genre>Strategy</genre>"));
        // Second run: nothing left to add.
        assert_eq!(merge(&f, &[upd("A (USA).gba", "A (USA)", "A")], false).unwrap(), 0);
        // Forced edits: rename, remove the image, create a block.
        assert!(edit(&f, "A (USA).gba", "name", Some("Picked"), false).unwrap());
        assert!(edit(&f, "A (USA).gba", "image", None, false).unwrap());
        assert!(edit(&f, "New.gba", "name", Some("New One"), false).unwrap());
        let out = fs::read_to_string(&f).unwrap();
        assert!(out.contains("<name>Picked</name>"));
        assert!(out.contains("<path>./New.gba</path>"));
        let a_blk = &out[out.find("A (USA).gba").unwrap()..];
        let a_blk = &a_blk[..a_blk.find("</game>").unwrap()];
        assert!(!a_blk.contains("<image>"));
        assert!(!edit(&f, "A (USA).gba", "image", None, false).unwrap());
        // A refresh rewrites details, never the name shown; an empty element counts as missing.
        fs::write(&f, orig.replace("<favorite>", "<genre>Old</genre>\n\t\t<developer></developer>\n\t\t<favorite>")).unwrap();
        let mut u = upd("A (USA).gba", "A (USA)", "A");
        u.extra.push(("developer", "Dev".into()));
        merge(&f, &[u.clone()], false).unwrap();
        let out = fs::read_to_string(&f).unwrap();
        assert!(out.contains("<genre>Old</genre>") && out.contains("<developer>Dev</developer>"));
        u.refresh = true;
        merge(&f, &[u], false).unwrap();
        let out = fs::read_to_string(&f).unwrap();
        assert!(out.contains("<genre>Strategy</genre>") && out.contains("<name>My Own Name</name>"));
        let k = &known_fields(&[f.clone()], &HashMap::new())["A (USA).gba"];
        assert!(k.maker && k.genre && !k.year && !k.players);
        let _ = fs::remove_dir_all(dir);
    }
}
