<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="images/logo-lockup-dark.png">
    <img src="images/logo-lockup.png" alt="PocketOS" width="360">
  </picture>
</p>

<p align="center">
  <b>Games, music, videos, photos and books on your TrimUI Brick Pro.</b><br>
  One simple system, made for buttons. No touch screen needed.
</p>

<p align="center">
  <a href="https://github.com/pocket-foundation/pocket-os/releases">Download</a> ·
  <a href="#install">Install</a> ·
  <a href="#add-your-games-and-media">Add games</a> ·
  <a href="#questions-and-problems">Help</a> ·
  <a href="https://ko-fi.com/tonysong">Support on Ko-fi</a>
</p>

| | |
| :---: | :---: |
| ![Home in the Console look](images/home-console.png) | ![Play Time in the Console look](images/play-time-console.png) |
| ![Home in the Modern look](images/home-modern.png) | ![Play Time in the Modern look](images/play-time-modern.png) |

*Two looks, the same features: **Console** (top, big and playful) and **Modern** (bottom, compact). You pick one at the first start and can switch at any time.*

## What you get

- **Games.** More than 25 systems, from Game Boy to PSP and Dreamcast, plus PortMaster. Save states, fast forward, rewind, cheats and screen effects. Continue where you stopped.
- **Play Time.** See how long you played today, this week and in total, and mark games as finished.
- **Music.** Albums, artists, playlists and an equalizer. Your music can keep playing while you play a game.
- **Videos.** Subtitles, sound tracks, and it remembers where you stopped.
- **Photos and books.** Albums, EPUB books, PDF files and comics.
- **From your phone or computer.** Open a web page on the same Wi-Fi to copy files and enjoy your library. No app, no account.
- **Safe updates.** A new version goes beside the old one. If it does not start, the handheld goes back to the version that worked. Nothing is installed without your yes.
- **Private.** No account, no ads. Incognito mode when you want it.

## What you need

- A **TrimUI Brick Pro**. Other handhelds, the smaller TrimUI Brick included, do not work.
- A **microSD card** of 16 GB or more, from a brand you trust.
- A computer with a card reader.

> [!WARNING]
> Installing **erases the whole microSD card**. Copy your games, saves and photos somewhere else first, or use a new card.

## Install

### macOS and Linux: one line

Put the card in your computer, open **Terminal** and paste this:

```bash
curl -fsSL https://raw.githubusercontent.com/pocket-foundation/pocket-os/main/install.sh | bash
```

It shows the cards it found. You pick yours and type `ERASE`; then it downloads PocketOS, checks the file, asks for your computer's password and writes the card. It never offers a built-in disk. Then go on with step 4 below.

### Windows, or by hand

1. **Download** the newest `.img.gz` file for the Brick Pro from [Releases](https://github.com/pocket-foundation/pocket-os/releases). A file that ends in `.update.tar` is only for updates.
2. **Write it to the card** with [balenaEtcher](https://etcher.balena.io) or [Raspberry Pi Imager](https://www.raspberrypi.com/software/) ("Use custom"). You don't need to unpack it first. Copying the file onto the card does not work.
3. If Windows or macOS now says the card can't be read, or offers to format it, choose **Cancel** or **Eject**. This is normal.
4. **Turn the handheld off**, put the card in and turn it on.
5. **Wait for the first start.** PocketOS prepares the whole card, which takes longer than a normal start. Do not turn it off or take the card out.
6. **Follow the short setup:** the look, buttons, Wi-Fi and the time. You can change all of it later in Settings.

PocketOS runs from the card. To use the original system again, turn the handheld off and take the card out.

## Add your games and media

Start PocketOS once before you copy anything: it makes the folders for you. Then choose one way.

**With a card reader:** turn the handheld off, put the card in your computer and copy your files into these folders.

| Folder | What goes in |
| :--- | :--- |
| `roms` | games, in the folder of their system, for example `roms/gba` |
| `bios` | BIOS files |
| `musics` | music: MP3, FLAC, WAV, OGG, Opus, M4A, AAC |
| `videos` | videos: MP4, MKV, AVI, WebM, MOV |
| `photos` | pictures |
| `books` | EPUB, PDF and comics (CBZ, CBR) |

**Over Wi-Fi:** on the handheld open **Files › Companion** and turn it on. On your phone or computer, scan the QR code, or open the address on the screen and type the PIN.

<details>
<summary><b>Which folder for which system?</b></summary>

| System | Folder in `roms` |
| :--- | :--- |
| Game Boy, Color, Advance | `gb`, `gbc`, `gba` |
| NES, Famicom Disk System | `nes`, `fds` |
| Super Nintendo, Super Famicom | `snes` |
| Master System, Game Gear, SG-1000 | `mastersystem`, `gamegear`, `sg-1000` |
| Mega Drive, Genesis | `megadrive`, `genesis` |
| Sega CD, 32X | `segacd`, `sega32x` |
| Dreamcast | `dreamcast` |
| PlayStation, PSP | `psx`, `psp` |
| PC Engine, PC Engine CD | `pcengine`, `pcenginecd` |
| Neo Geo Pocket, Color | `ngp`, `ngpc` |
| WonderSwan, Color | `wonderswan`, `wonderswancolor` |
| Atari 2600, 7800, Lynx | `atari2600`, `atari7800`, `atarilynx` |
| Arcade | `arcade`, `fbneo`, `mame`, `neogeo`, `cps1`, `cps2`, `cps3` |
| PortMaster | `ports` |

PSP and Dreamcast are the hardest to run. Many games play well, some are too heavy for this handheld.

</details>

<details>
<summary><b>Which systems need a BIOS file?</b></summary>

Most systems work without one. These need a file in `bios`:

| System | File |
| :--- | :--- |
| Famicom Disk System | `disksys.rom` |
| Sega CD | `bios_CD_U.bin`, `bios_CD_E.bin` or `bios_CD_J.bin` (the region of your game) |
| PC Engine CD | `syscard3.pce` |
| Atari Lynx | `lynxboot.img` |
| Neo Geo | `neogeo.zip` |

PlayStation works without one, but more games run well with, for example, `scph5501.bin`.

</details>

**PocketOS comes without games and BIOS files.** Use copies of games you own. Please do not ask for them here.

## Buttons

| Press | To |
| :--- | :--- |
| `A` / `B` | open / go back |
| `Y` | options |
| `MENU` | quick settings; in a game, the game menu |
| Hold `POWER` | sleep, restart or turn off |

The bottom of every screen shows what the buttons do there.

<details>
<summary><b>Shortcuts while you play</b></summary>

Hold `MENU` and press:

| | |
| :--- | :--- |
| `Y` / `X` | quick save (always a new one) / load the last one (press twice) |
| `Right` | fast forward while you hold it |
| `Left` | rewind: pick a moment from the last minutes (NES, SNES, Mega Drive, Game Boy, GBA) |
| `L1` | screenshot |
| `R1` | play or pause the music |
| `L2` / `R2` | previous / next song |
| `START` | save your place and quit |

</details>

## Update

Connect to Wi-Fi and open **Settings › System › Updates**. Your games, saves and settings stay. To undo an update, choose **Go back to the version before** in the same place.

**The screen stays black after an update?** Hold the power button for 10 seconds to turn the handheld off, then turn it on. Still black? Do both again. The version you had before comes back automatically, with all your games and saves.

## Questions and problems

<details>
<summary><b>The handheld does not start from the card</b></summary>

Turn it off fully and try again. If that does not help, write the card once more, or try another card: old and very cheap cards are the most common reason.
</details>

<details>
<summary><b>My games do not show up</b></summary>

Check that each game is in the folder of its system. A system appears only when its folder has games. Then restart the handheld.
</details>

<details>
<summary><b>A game does not start</b></summary>

Some systems need a BIOS file, see above. PocketOS tells you which one is missing.
</details>

<details>
<summary><b>My phone can't open the web page</b></summary>

Phone and handheld must be on the same Wi-Fi, not a guest network. Check that the web companion is still on.
</details>

**Something else?** [Open an issue](https://github.com/pocket-foundation/pocket-os/issues). Tell us the version (**Settings › System › About**), what you did and what happened. Please do not attach games or BIOS files.

## Support PocketOS

PocketOS is free. If it makes your handheld better, you can buy me a coffee. Thank you!

<a href="https://ko-fi.com/tonysong"><img src="https://ko-fi.com/img/githubbutton_sm.svg" alt="Support PocketOS on Ko-fi" height="36"></a>

## Good to know

- PocketOS is a hobby project. It comes without a warranty, and you install it at your own risk.
- It is not connected with TrimUI, Nintendo, Sega, Sony or any other company named here. The names belong to their owners.
- PocketOS is free software under the [AGPL-3.0](LICENSE). The source is in this repository ([BUILDING.md](BUILDING.md)).
- It uses the work of many others under their own licences: [the full list, with links to every original project](SOURCES.md).

### Want to change something?

Start with [BUILDING.md](BUILDING.md). The projects we changed are ready to work on: [PPSSPP](https://github.com/pocket-foundation/ppsspp) (PSP), [Flycast](https://github.com/pocket-foundation/flycast) (Dreamcast), [FBNeo](https://github.com/pocket-foundation/FBNeo) (arcade), [FFmpeg](https://github.com/pocket-foundation/FFmpeg) (video) and [SDL](https://github.com/pocket-foundation/SDL) (screen, buttons and sound).
