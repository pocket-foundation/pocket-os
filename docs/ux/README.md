# PocketOS — UX Design Documentation

**Target Hardware:** TrimUI Brick Pro (`tui-brick-pro`) — 3.95" 1024×768 4:3 IPS (~324 PPI), Allwinner A133P ARM64, 100% non-touch controller-driven handheld  
**Renderer:** Native C11 / SDL2 software framebuffer (`/dev/fb0`)  
**Functional Baseline:** [HANDHELD_ENTERTAINMENT_OS_REQUIREMENTS_v1.3_COMPLETE.md](../../HANDHELD_ENTERTAINMENT_OS_REQUIREMENTS_v1.3_COMPLETE.md) (v1.3 — includes v1.2 Recent Activity & v1.3 Emulator Settings / 3-Channel In-Game Mixer)  
**Visual Baseline:** [docs/pocketos-v2-mock.html](../pocketos-v2-mock.html) · [docs/pocketos-v4-large-mock.html](../pocketos-v4-large-mock.html) (V4 "Roomy" large-type proposal, always-simple screens with per-feature advanced sub-pages and sheets, data-driven themes) · [docs/walkman-os-mock.html](../walkman-os-mock.html) · [docs/empty-states.md](../empty-states.md) · [docs/brick-pro-hardware.md](../brick-pro-hardware.md)  
**Status:** Canonical UX Specification (Engineering-Ready)

---

## 1. Design Philosophy — "Tactile Pocket Hi-Fi"

PocketOS is designed as a **single coherent handheld instrument**, not a collection of separate apps or a shrunken desktop/phone UI. Its visual and interaction language draws inspiration from Sony Walkman NW-A300/ZX700 (visual reference), Teenage Engineering, Playdate, Analogue OS, and Nintendo Switch:

1. **Tactile & Hardware-First:** Every surface, focus ring, keycap, and transport button is crafted for physical D-pad, Hall-effect sticks, and Nintendo ABXY face buttons. Zero touchscreen assumptions, zero hover states, zero mouse cursors.
2. **Legible at Arm's Length (3.95", 324 PPI, 25–35 cm):** High pixel density on a 3.95" panel means tiny desktop fonts become unreadable. Every typographic, icon, and row size obeys a strict **16 px hard floor** (28 px titles, 22–24 px headings, 20–22 px primary, 18 px secondary, 16 px metadata).
3. **100% SDL2 Flat-Primitive Native:** Every card, focus border, pill, progress bar, dotted equalizer, and modal translates 1:1 into flat SDL2 primitives (`draw_rrect`, `draw_rrect_bordered`, `draw_hline`, `font_draw_ellipsis`, `SDL_RenderCopy`). Zero CSS blur, zero drop shadows, zero complex gradients.
4. **Discoverable Controls + Fast Shortcuts:** Essential actions (such as **Video Fullscreen**, **Music Visualizer**, **Photo Zoom/Rotate**, and **File Operations**) ALWAYS have both a **visible, focusable on-screen UI control** AND a documented **hardware shortcut**. No critical feature is ever hidden behind an undocumented button chord.
5. **Context Preservation & Power-State Clarity:** Switching apps never silently kills playback, games, or reading progress. **Display Off / Audio-Only**, **Lock / Pocket Mode**, **Suspend**, and **Shutdown** are distinct, explicitly named states.
6. **Hardware-Aware Honesty:** On TrimUI Brick Pro (no touchscreen, no HDMI, no lid sensor, no fan, single 4:3 screen), unsupported hardware controls are omitted completely rather than shown disabled or broken.

---

## 2. Documentation Map

| Chapter | File | Scope |
| :--- | :--- | :--- |
| **Index** | [`docs/ux/README.md`](./README.md) | Philosophy, hardware & viewport contract, code-to-spec mapping |
| **Ch. 0** | [`docs/ux/00-foundations-and-shell.md`](./00-foundations-and-shell.md) | 1024×768 SDL2 grid, typography/icon scale, 3-theme color tokens (`Light Lime`, `Dark Lime`, `Dark Orange`), controller grammar, global shell chrome, focus rules, overlays/toasts, unified media session |
| **Ch. 1** | [`docs/ux/01-media-apps.md`](./01-media-apps.md) | Home screen (Active, Idle, Quick-Action Strip with Recent Activity entry & Continue vs. Recent rules), Music (Library, Now Playing, Fullscreen Visualizer, EQ/Queue/More sheets), Video (Library, Video Controls with explicit Fullscreen button, Fullscreen Video Playback HUD, Resume/Subs/Audio/Chapters) |
| **Ch. 2** | [`docs/ux/02-content-and-utility-apps.md`](./02-content-and-utility-apps.md) | Games (Library, Per-Console/Per-Game Emulator Selection, Beginner-Friendly Emulator Settings + Save-Scope Prompt, Hidden-by-Default Advanced & Native RetroArch Expert Settings, In-Game Quick Settings & **3-Channel Audio Mixer**), Photos, Reader, File Explorer & LAN Web Companion, Universal Search & D-Pad OSK, **Unified Recent Activity & Cross-Media History** |
| **Ch. 3** | [`docs/ux/03-system-flows-and-states.md`](./03-system-flows-and-states.md) | Settings (all 9 categories incl. **Gaming & Emulator Settings Visibility** and **Privacy & History Retention**), Control Center Overlay, Lock Screen & Pocket Protection, Boot Splash, First-Run Onboarding, Standard Modals/Dialogs, Complete Empty/Error/Loading Matrix, **UX Gap Audit (`G-01`–`G-14`)** |
| **Network** | [`docs/ux/network-settings.md`](./network-settings.md) | Wi-Fi, Bluetooth and SSH settings: saved networks and auto-join, signal bars, device address, password keyboard, `pocket-net` backend contract (supersedes Ch. 3 Category 1 for these) |
| **Screen Timeout** | [`docs/ux/screen-timeout.md`](./screen-timeout.md) | Auto screen off when idle: `screen off` setting in power & sleep (default 30 s), dim warning, backlight off, no auto sleep, wake rules, exceptions, `core/idle` contract (supersedes Ch. 3 `Display Timeout`) |
| **Music Audit** | [`docs/ux/music-player-audit.md`](./music-player-audit.md) | Ranked audit of the music player as built (Dec 2026): 25 findings with severity, file:line, key sequence and fix; verified by snapshot or marked unverified |
| **Files Audit** | [`docs/ux/files-audit.md`](./files-audit.md) | Files app as built (Dec 2026) against a full phone file manager: findings, feature matrix, P1-P3 plan (places, archives, trash, view sheet, open with, text viewer, checksums), button map, wireframes, what not to build |
| **In-Game Music** | [`docs/ux/in-game-music.md`](./in-game-music.md) | Historical: the former lite player. Current in-game music (the media card shared with the Control Center, and the music list) is Ch. 2 §1.5 |
| **Game Art (Scraper)** | [`docs/ux/scraper.md`](./scraper.md) | Covers app (tile in Games, settings → Covers): three tabs (covers with progress, to fix, options), libretro only, counts per system, estimate, resumable background job with top-bar mark, review lists, fix a match by keyboard search, name override, storage, arcade names, `pocket-scraper` CLI contract and phases (supersedes the `get covers` rows of the games options sheet once implemented) |
| **Cheats** | [`docs/ux/cheats.md`](./cheats.md) | In-game cheat menu: drawer and library entries, list with tabs / search / toggles, first-enable warning and `before cheats` save state, built-in libretro cheat database with match picker, own codes per system, restarts, hardcore block, Modern and Console sizes, copy, data model (supersedes the drawer `cheats` sub-view as built) |
| **Console UI and Modern UI** | [`docs/ux/console-ui.md`](./console-ui.md) | The two interfaces, their sizes, first-boot choice, how screens support both, motion |

---

## 3. Quick-Reference Hardware & Viewport Contract

| Parameter | Value | Source / Engineering Constant |
| :--- | :--- | :--- |
| **Physical Display** | 3.95" IPS, 4:3 active area (`80.3 mm × 60.2 mm`), ~324 PPI, 60.000 Hz | `docs/brick-pro-hardware.md` |
| **Logical Resolution** | `1024 × 768` px (1:1 framebuffer `/dev/fb0`) | `SCREEN_W = 1024`, `SCREEN_H = 768` (`core/types.h`) |
| **Viewing Distance** | 25–35 cm handheld ergonomics | 16 px ≈ 1.25 mm cap-height floor |
| **Shell Vertical Split** | Top Bar `70 px` + Content Pane `636 px` + Hint Bar `62 px` = `768 px` | `TOPBAR_H = 70`, `HINTBAR_H = 62` (`core/types.h`) |
| **Horizontal Safe Margin** | `32 px` left / `32 px` right (`960 px` usable width) | Standard across all PocketOS screens |
| **Input Hardware** | D-pad, Dual Hall Sticks (`/dev/i2c-3`), Nintendo ABXY, L1/R1/L2/R2, L3/R3, SELECT, START, MENU, FN1/FN2, FN Slide Switch, Vol+/−, Power, Rumble | `docs/brick-pro-hardware.md` |
| **Absent Hardware** | No touchscreen, no HDMI out, no lid sensor, no fan, no second display | Omit all touch/lid/fan/dual-screen UI |
| **Official Themes** | **Light Lime (Default)**, **Dark Lime**, **Dark Orange** | Maps 1:1 to `frontend/src/core/theme.h` |

---

## 4. Mapping UX Specs to `frontend/src/`

Engineers implementing or auditing screens in `frontend/src/` should map each UX chapter directly to the codebase architecture (enforced by `./scripts/check-architecture.sh`):

| UX Spec Layer | Codebase Location | Notes |
| :--- | :--- | :--- |
| Viewport & Input Actions | `frontend/src/core/types.h` | `SCREEN_W/H`, `TOPBAR_H/HINTBAR_H`, `input_action_t`, `domain_id_t` |
| 3-Theme Tokens | `frontend/src/core/theme.h` | Update `THEMES[]` to Light Lime / Dark Lime / Dark Orange + semantic tokens |
| SDL2 Drawing & Ellipsis | `frontend/src/core/draw.{h,c}`, `core/font.{h,c}` | Flat rects, borders, `font_draw_ellipsis()`, Phosphor icons |
| Empty States Component | `frontend/src/core/empty_state.{h,c}` | Shared `FULL` / `COMPACT` / `ROW` presets per `docs/empty-states.md` |
| Global Chrome & Back Stack | `frontend/src/shell/shell.c` | Top bar, 8-deep `shell_back()`, `shell_draw_hints()`, Control Center, Lock Screen, OSD toasts |
| Unified Media Session | `frontend/src/domains/media/media_session.{h,c}` | Public seam for Music/Video mutual exclusion, Now Playing state, Sleep Timer |
| Music & Video Screens | `frontend/src/domains/media/media_screen.c`, `media_browse.c`, `media_sheets.c`, `video_player.c` | In-process `libmpv` SW render; keep every `.c` file `<= 400` lines |
| Content & Utility Domains | `frontend/src/domains/{home,games,photos,ebook,files,search,settings}/` | Each domain imports only `core/*`, its own folder, and public media seams |

> **Rule of Precedence:** Every file in `frontend/src/` MUST stay `<= 400` lines, compile with zero warnings under `-O2 -Wall -Wextra -Werror -std=c11`, and pass `./scripts/check-architecture.sh`. When splitting complex screens (e.g., Video Controls vs. Video Fullscreen HUD, or Settings categories), register every new `.c` file in `frontend/Makefile`'s explicit `SRCS` list.
