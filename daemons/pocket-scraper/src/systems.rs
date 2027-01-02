// SPDX-License-Identifier: AGPL-3.0-only
//! ES-DE system folder -> libretro-thumbnails system. Folder names, aliases and
//! extensions mirror frontend/src/domains/games/games_systems.c (docs/rom-layout.md).

pub struct System {
    /// ES-DE system name (also the downloaded_media / gamelists folder name).
    pub folder: &'static str,
    /// "|"-separated legacy folder names (case-insensitive).
    pub aliases: &'static str,
    /// libretro playlist / thumbnail system name.
    pub libretro: &'static str,
    /// "|"-separated lowercase extensions with dot.
    pub exts: &'static str,
}

impl System {
    /// GitHub repository name under github.com/libretro-thumbnails.
    pub fn repo(&self) -> String {
        self.libretro.replace(' ', "_")
    }

    pub fn accepts(&self, ext_lower: &str) -> bool {
        self.exts.split('|').any(|e| e.trim_start_matches('.') == ext_lower)
    }
}

const fn s(folder: &'static str, aliases: &'static str, libretro: &'static str, exts: &'static str) -> System {
    System { folder, aliases, libretro, exts }
}

pub static SYSTEMS: &[System] = &[
    s("gba", "", "Nintendo - Game Boy Advance", ".gba|.agb|.gb|.gbc|.zip"),
    s("gbc", "", "Nintendo - Game Boy Color", ".gbc|.gb|.dmg|.zip"),
    s("gb", "", "Nintendo - Game Boy", ".gb|.gbc|.dmg|.zip"),
    s("nes", "fc|famicom", "Nintendo - Nintendo Entertainment System", ".nes|.unf|.unif|.fds|.zip"),
    s("fds", "", "Nintendo - Family Computer Disk System", ".fds|.nes|.unf|.unif|.zip"),
    s("snes", "supernintendo", "Nintendo - Super Nintendo Entertainment System", ".sfc|.smc|.swc|.fig|.bs|.st|.zip"),
    s("n64", "nintendo64", "Nintendo - Nintendo 64", ".z64|.n64|.v64|.zip"),
    s("mastersystem", "sms", "Sega - Master System - Mark III", ".sms|.sg|.bin|.zip"),
    s("sg-1000", "sg1000", "Sega - SG-1000", ".sg|.bin|.zip"),
    s("megadrive", "md|mega_drive", "Sega - Mega Drive - Genesis", ".md|.gen|.smd|.mdx|.68k|.bin|.zip"),
    s("genesis", "", "Sega - Mega Drive - Genesis", ".md|.gen|.smd|.mdx|.68k|.bin|.zip"),
    s("gamegear", "gg", "Sega - Game Gear", ".gg|.bin|.zip"),
    s("sega32x", "32x", "Sega - 32X", ".32x|.md|.smd|.bin|.zip"),
    s("segacd", "megacd|sega_cd", "Sega - Mega-CD - Sega CD", ".cue|.chd|.iso|.m3u|.bin"),
    s("pcengine", "pce|tg16", "NEC - PC Engine - TurboGrafx 16", ".pce|.sgx|.cue|.ccd|.chd|.m3u|.zip"),
    s("pcenginecd", "pcecd|tgcd", "NEC - PC Engine CD - TurboGrafx-CD", ".cue|.ccd|.chd|.m3u"),
    s("psx", "ps1|ps|psone", "Sony - PlayStation", ".cue|.chd|.pbp|.iso|.img|.mdf|.ccd|.m3u|.toc|.cbn|.bin"),
    s("nds", "ds", "Nintendo - Nintendo DS", ".nds|.zip"),
    s("psp", "playstationportable", "Sony - PlayStation Portable", ".iso|.cso|.chd|.pbp|.elf|.prx"),
    s("saturn", "saturnjp|segasaturn", "Sega - Saturn", ".cue|.chd|.ccd|.mds|.iso"),
    s("dreamcast", "dc", "Sega - Dreamcast", ".chd|.gdi|.cdi|.cue|.m3u|.elf"),
    s("ngp", "neogeopocket", "SNK - Neo Geo Pocket", ".ngp|.ngc|.ngpc|.npc|.zip"),
    s("ngpc", "", "SNK - Neo Geo Pocket Color", ".ngc|.ngp|.ngpc|.npc|.zip"),
    s("wonderswan", "", "Bandai - WonderSwan", ".ws|.pc2|.zip"),
    s("wonderswancolor", "", "Bandai - WonderSwan Color", ".wsc|.ws|.pc2|.zip"),
    s("atari2600", "a2600", "Atari - 2600", ".a26|.bin|.zip"),
    s("atari7800", "a7800", "Atari - 7800", ".a78|.bin"),
    s("atarilynx", "lynx", "Atari - Lynx", ".lnx|.lyx|.o"),
    // Arcade sets are named by MAME short name ("sf2.zip"); thumbnails use full titles,
    // so only a gamelist <name> (or a full-title file name) can match.
    s("arcade", "", "FBNeo - Arcade Games", ".zip|.7z"),
    s("mame", "mame2003", "MAME", ".zip"),
    s("fbneo", "fba|fbalpha|finalburnneo", "FBNeo - Arcade Games", ".zip|.7z"),
    s("neogeo", "neo-geo", "SNK - Neo Geo", ".zip|.7z"),
    s("cps1", "cps-1", "FBNeo - Arcade Games", ".zip|.7z"),
    s("cps2", "cps-2", "FBNeo - Arcade Games", ".zip|.7z"),
    s("cps3", "cps-3", "FBNeo - Arcade Games", ".zip|.7z"),
];

/// Maps a ROM folder name (ES-DE name or alias, any case) to its system.
pub fn find(dirname: &str) -> Option<&'static System> {
    SYSTEMS.iter().find(|s| {
        s.folder.eq_ignore_ascii_case(dirname)
            || (!s.aliases.is_empty() && s.aliases.split('|').any(|a| a.eq_ignore_ascii_case(dirname)))
    })
}

#[cfg(test)]
mod tests {
    #[test]
    fn lookup() {
        assert_eq!(super::find("GBA").unwrap().repo(), "Nintendo_-_Game_Boy_Advance");
        assert_eq!(super::find("FC").unwrap().folder, "nes");
        assert!(super::find("ports").is_none());
        assert!(super::find("gba").unwrap().accepts("zip"));
    }
}
