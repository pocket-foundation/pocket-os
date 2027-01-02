<p align="center">
  <img src="images/hero.webp" width="100%" alt="PocketOS. Good things fit in your pocket. Three handhelds show the home screen, a wall of game covers and the music player.">
</p>

<p align="center">
  <b>PocketOS is a free system for the TrimUI Brick Pro.</b><br>
  Games, music, videos, photos and books in one place, made for buttons.
</p>

<p align="center">
  <a href="https://github.com/pocket-foundation/pocket-os/releases/latest"><img src="images/btn-download.png" height="44" alt="Download PocketOS"></a>
  &nbsp;
  <a href="#install"><img src="images/btn-install.png" height="44" alt="How to install"></a>
</p>

<p align="center">
  <a href="#what-you-need">What you need</a> ·
  <a href="#add-your-games-and-media">Add games</a> ·
  <a href="#buttons">Buttons</a> ·
  <a href="#update">Update</a> ·
  <a href="#questions-and-problems">Help</a>
</p>

## Pick a game. Keep your place.

More than 25 systems, from Game Boy to Nintendo DS, Nintendo 64, Sega Saturn, PSP and Dreamcast, plus PICO-8 and PortMaster. PocketOS can get the covers for you, and it remembers where you stopped.

<p>
  <img src="images/games.webp" width="100%" alt="Left: all your systems on one page. Right: a wall of game covers with details of the chosen game.">
</p>

- **Tuned for this handheld.** Perfect Dark runs at 60 fps on Nintendo 64, and Virtua Cop 2 at full speed on Saturn and Dreamcast.
- **Nintendo DS without a touch screen.** One screen large, the other one tap away with `F2`. With **SnapStylus™** the right stick is your pen: push to aim, `L2` or `R2` to touch, let go and it is back in the middle.
- **Can't decide?** **What to play** deals you a hand of your own games. Shuffle, pick one, play.
- **Added new games?** Press **Refresh** in Games and watch them appear.
- **Love big covers?** Open a system, press `Y` and choose big picture.
- **Made a mistake?** In many classic systems you can rewind and pick a moment from the last minutes.
- **Slow part?** Hold `MENU` and `Right` to fast forward.
- **Tired thumb?** Hold `F1` and press a button: it repeats automatically until you press `F1` again.
- **Save any time.** Every quick save is a new one. It never replaces an older save.
- **Play Time** shows how long you played today, this week and in total. Mark a game as finished when you are done.
- **Cheats and screen effects** are in the game menu.
- **RetroAchievements** on ten systems, Nintendo 64 included, if you like: sign in with your own account under **Settings › Games & apps**. Get the achievements of your games once, then they also count without Wi-Fi.

<p>
  <img src="images/play.webp" width="100%" alt="Left: What to play suggests a game from a stack of covers. Right: the play time page with the most played games.">
</p>

## Dark or light

Big covers, dotted icons and lively little animations. Pick dark or light in **Settings › Look**, and one of more than 100 wallpapers. Prefer the look from before? Choose **Classic UI** there.

<p>
  <img src="images/look.webp" width="100%" alt="The home screen twice: dark on the left, light on the right.">
</p>

## Your music comes along

Albums, artists, playlists and an equalizer. Start a song, then start a game: the music can keep playing while you play.

<p>
  <img src="images/music.webp" width="100%" alt="Left: the music player with a large cover. Right: a wall of albums.">
</p>

## Also in your pocket

Videos with subtitles, photo albums, EPUB books, PDF files and comics. The same buttons work everywhere, and the bottom of the screen always shows what they do.

<p align="center">
  <img src="images/tour.webp" width="720" alt="A slow tour: the games page, a wall of covers, What to play, music, a video, photos, the book shelf and an open book.">
</p>

## Open it on your phone or computer

Turn on the companion and open a web page on the same Wi-Fi. Copy files to the card without taking it out, play your music and videos, or read a book. No app, no account.

<p>
  <img src="images/companion.webp" width="100%" alt="The web companion: the home page on a computer and the music player on a phone.">
</p>

## Calm by design

- **Safe updates.** A new version goes beside the old one. If it does not start, the handheld goes back to the version that worked. Nothing is installed without your yes.
- **Private.** No ads, and no account needed. Turn on Incognito when you want nothing remembered.
- **Your buttons.** Choose whether `A` or `B` confirms in PocketOS. Games keep their own buttons.
- **Easy to leave.** PocketOS runs from the card. Turn the handheld off, take the card out, and the original system is back.

## What you need

- A **TrimUI Brick Pro**. Other handhelds, the smaller TrimUI Brick included, do not work.
- A **microSD card** of 16 GB or more, from a brand you trust.
- A computer with a card reader.

## Install

> [!WARNING]
> Installing **erases the whole microSD card**. Copy your games, saves and photos somewhere else first, or use a new card.

### macOS and Linux: one line

Put the card in your computer, open **Terminal** and paste this:

```bash
curl -fsSL https://raw.githubusercontent.com/pocket-foundation/pocket-os/main/install.sh | bash
```

It shows the cards it found. You pick yours and type `ERASE`; then it downloads PocketOS, checks the file, asks for your computer's password and writes the card. It never offers a built-in disk. Then go on with step 4 below.

### Windows, or by hand

1. **Download** the `.img.gz` file for the Brick Pro from [the newest release](https://github.com/pocket-foundation/pocket-os/releases/latest). A file with `.update.tar` in its name is only for updates.
2. **Write it to the card** with [balenaEtcher](https://etcher.balena.io) or [Raspberry Pi Imager](https://www.raspberrypi.com/software/) ("Use custom"). You don't need to unpack it first. Copying the file onto the card does not work.
3. If Windows or macOS now says the card can't be read, or offers to format it, choose **Cancel** or **Eject**. This is normal.
4. **Turn the handheld off**, put the card in and turn it on.
5. **Wait for the first start.** PocketOS prepares the whole card, which takes longer than a normal start. Do not turn it off or take the card out.
6. **Follow the short setup:** Wi-Fi, the time and the buttons. You can change all of it later in Settings.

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
| Nintendo DS | `nds` |
| Nintendo 64 | `n64` |
| Master System, Game Gear, SG-1000 | `mastersystem`, `gamegear`, `sg-1000` |
| Mega Drive, Genesis | `megadrive`, `genesis` |
| Sega CD, 32X | `segacd`, `sega32x` |
| Saturn, Dreamcast | `saturn`, `dreamcast` |
| PlayStation, PSP | `psx`, `psp` |
| PC Engine, PC Engine CD | `pcengine`, `pcenginecd` |
| Neo Geo Pocket, Color | `ngp`, `ngpc` |
| WonderSwan, Color | `wonderswan`, `wonderswancolor` |
| Atari 2600, 7800, Lynx | `atari2600`, `atari7800`, `atarilynx` |
| Arcade | `arcade`, `fbneo`, `mame`, `neogeo`, `cps1`, `cps2`, `cps3` |
| PICO-8 | `pico8` |
| PortMaster | `ports` |

Nintendo 64, Saturn, PSP and Dreamcast are the hardest to run. Many games play well, some are too heavy for this handheld.

</details>

<details>
<summary><b>Which systems need a BIOS file?</b></summary>

Most systems work without one. These need a file in `bios`:

| System | File |
| :--- | :--- |
| Famicom Disk System | `disksys.rom` |
| Sega CD | `bios_CD_U.bin`, `bios_CD_E.bin` or `bios_CD_J.bin` (the region of your game) |
| Sega Saturn | `saturn_bios.bin` |
| PC Engine CD | `syscard3.pce` |
| Atari Lynx | `lynxboot.img` |
| Neo Geo | `neogeo.zip` |

PlayStation works without one, but more games run well with, for example, `scph5501.bin`.

**Bought PICO-8?** Put `pico8_64` and `pico8.dat` from its Raspberry Pi version in `bios`, and your PICO-8 games run in it. Save states and Switch game do not work there. Without these files PocketOS plays PICO-8 games with FAKE-08.

</details>

**PocketOS comes without games and BIOS files.** Use copies of games you own. Please do not ask for them here.

## Buttons

| Press | To |
| :--- | :--- |
| `A` / `B` | open / go back (you can swap them in **Settings › Buttons**) |
| `Y` | options |
| `MENU` | control center; in a game, the game menu |
| Hold `POWER` | sleep, restart or power off |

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

Turbo: hold `F1` and press a button. To stop turbo, press `F1`. The speed is in the in-game menu: Game options, Turbo.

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

Check that each game is in the folder of its system. A system appears only when its folder has games. Then open **Games** and press **Refresh**.
</details>

<details>
<summary><b>A game does not start</b></summary>

Some systems need a BIOS file, see above. PocketOS tells you which one is missing.
</details>

<details>
<summary><b>A button or stick does not work well</b></summary>

Open **Settings › Buttons › Check the controls** and press everything once. It shows what works and what does not, and helps you calibrate a stick.
</details>

<details>
<summary><b>My phone can't open the web page</b></summary>

Phone and handheld must be on the same Wi-Fi, not a guest network. Check that the web companion is still on.
</details>

**Something else?** [Open an issue](https://github.com/pocket-foundation/pocket-os/issues). Tell us the version (**Settings › System › About**), what you did and what happened. Please do not attach games or BIOS files.

## Support PocketOS

PocketOS is free. If it makes your handheld better, you can buy me a coffee. Thank you!

<a href="https://ko-fi.com/tonysong"><img src="images/btn-kofi.png" height="44" alt="Support PocketOS on Ko-fi"></a>

## Good to know

- PocketOS is a hobby project. It comes without a warranty, and you install it at your own risk.
- It is not connected with TrimUI, Nintendo, Sega, Sony or any other company named here. The names belong to their owners.
- PocketOS is free software under the [AGPL-3.0](LICENSE). The source is in this repository ([BUILDING.md](BUILDING.md)).
- It uses the work of many others under their own licences: [the full list, with links to every original project](SOURCES.md).
- The game covers in the pictures belong to their owners and only show how PocketOS looks. No games are included. The songs, videos, photos and books in the pictures are made up.

### Want to change something?

Start with [BUILDING.md](BUILDING.md). The projects we changed are ready to work on: [PPSSPP](https://github.com/pocket-foundation/ppsspp) (PSP), [Flycast](https://github.com/pocket-foundation/flycast) (Dreamcast), [FBNeo](https://github.com/pocket-foundation/FBNeo) (arcade), [FFmpeg](https://github.com/pocket-foundation/FFmpeg) (video) and [SDL](https://github.com/pocket-foundation/SDL) (screen, buttons and sound).
