# PocketOS Design Audit

Scope: `HANDHELD_ENTERTAINMENT_OS_REQUIREMENTS_v1.3_COMPLETE.md` (REQ), `docs/ux/README.md` + chapters 00–03 (Ch0–Ch3), `docs/empty-states.md` (ES), `docs/pocketos-v2-mock.html` (MOCK), and a spot-check of `frontend/src/` (CODE). Read-only; no repo files were changed.

Method: all 17 mock screens were rendered at 1024×768 in headless Firefox in all three themes (51 screenshots, not committed; re-render `docs/pocketos-v2-mock.html` to reproduce) and inspected. Contrast ratios are WCAG 2.x relative-luminance, computed from the Ch0 §3.1 token table. Physical sizes use 324 PPI (1 px = 0.078 mm). The code review was a spot-check, not exhaustive.

---

## 1. Executive summary

**Overall grade: C+.** The design direction is a B+; spec coherence is a C; implementation conformance is a D.

- **The direction is good and worth keeping.** A dark hero on a light canvas, lime accent, keycap hint bar, and real per-setting inheritance badges give it a Walkman / Teenage Engineering character that most CFW launchers lack. Light Lime is the strongest theme.
- **The focus system is broken in two of three themes.** In Dark Lime and Dark Orange, `focus_border` is the same hex as `accent`, so the mandated "accent fill + 3 px focus ring" has a 1.00:1 ring. The default-focused Play button in Now Playing looks identical focused and unfocused.
- **Accent means four things at once.** It marks focus, on-state, primary action and active tab. Control Center, Video Controls and Now Playing each show two to four elements that look focused.
- **Light Lime uses lime as ink, where it is unreadable.** Lime on white is 1.6:1 (LAN PIN, "Resume" text, shuffle-on, OSK caret). Scrub fill against its track is 1.10:1. Orange `warn` text on light is 2.1–2.4:1.
- **There is no single source of truth.** Ch0 tokens, mock tokens, and `theme.h` / empty-states (still Graphite / Paper Light / Pure Black) all disagree. There are three different Home screens (Ch1, mock, code + ES) and two Settings architectures. X/Y meanings flip from screen to screen.
- **It does not scale to real libraries or real text.** Lists show 5 rows and grids 6 cards (Reader: 4), with no letter jump. The OSK cannot type 12 ASCII symbols, so some Wi-Fi passwords cannot be entered. There is no CJK font fallback.
- **The type floor is miscalibrated.** 16 px at 324 PPI is about 8 pt on an iPhone, and the spec's "1.25 mm cap-height" is really the em height (cap height is about 0.91 mm). Rows are tall (72 px + 12 px gap) while text is small.
- **The existing gap audit (G-01–G-14) is accurate but stale and shallow.** It mostly audits the older `walkman-os-mock.html` and lists unbuilt features. It misses every systemic issue above.

**Top 3 improvements**

1. **Separate focus from accent and fix the tokens.** Focus becomes an offset ink ring in every theme; accent is kept for on / primary / progress. Add `accent_ink`, `border_strong`, and light-theme `ok` / `danger` / `warn` ink values (F-01, F-02, F-03, F-14).
2. **Declare one canon and reconcile to it.** Pick the Home layout, the token table and the X/Y grammar. Then update the mock, ES, `AGENTS.md` and `theme.h` in one pass (F-04, F-06, §4).
3. **Design for 2,000 songs, 800 ROMs and a 20-character password.** Use denser rows with larger text, cover-wall grids, a letter-jump index, and a 5-row full-ASCII OSK with shoulder-button layers and live results (F-05, F-08, F-09, F-18).

---

## 2. Findings

Severity reflects user impact on the shipped product, not effort.

### Critical

| ID | Area | Where | Problem | Why it matters | Recommendation |
|---|---|---|---|---|---|
| **F-01** | Focus visibility | Ch0 §3.1 L91, §3.2 L112–114; Ch1 L35, L109, L114, L185, L192 | In Dark Lime and Dark Orange, `focus_border` equals `accent`. Every accent-filled control (focused Home tile, Play/Pause hero, Fullscreen pill, CC on-tiles, primary pills) gets a ring at **1.00:1** against its own fill. Now Playing's default focus is the Play hero, which is always accent-filled, so it looks the same focused or not. | On a controller-only device, an invisible cursor on the main music screen is a P0 usability failure. Ch0's "never rely on color alone" rule is violated by its own token table. | Use an **offset halo ring** in all themes: 3 px ring drawn 3 px outside the element, with a `bg`-coloured gap. Ring colour: `#252629` in Light Lime, `#F4F3EF` in both dark themes (17:1 against bg). Never use `accent` as the ring. All grid gaps are ≥12 px, so the 6 px halo fits. |
| **F-02** | Visual grammar | Ch0 L87–91; MOCK `overlay`, `video-player`, `music`, `settings` screenshots | Accent fill is used for focus (Home tiles, rail), on-state (CC Wi-Fi / Bluetooth tiles), primary action (Play hero, Suspend, `A` keycap), and active tab. Control Center shows two accent tiles, an accent Suspend pill and an accent pause button while real focus is on Volume. Video Controls shows two lime Fullscreen buttons. In Settings, the selected-but-unfocused rail item is louder than the focused row. | The user has to search for the cursor on every screen. This is the most visible reason the UI reads as "generic card UI" rather than an instrument. | One meaning per treatment. **Focus** = halo ring + `accent_soft` fill, never full accent. **On / selected** = accent fill. **Primary action** = accent fill (and gains the halo when focused). **Selected-unfocused rail item** = `accent_soft` fill + 4 px accent left bar. Add this as a table in Ch0 §3.2. |
| **F-03** | Contrast, Light Lime | Ch1 L164; Ch2 L255, L272; Ch1 L100, L105, L109; Ch0 L84, L87 | Lime `#B8D82D` used as ink or indicator on light surfaces is **1.47–1.63:1**: the LAN PIN, "Resume 1:24:16", shuffle-on icon, OSK caret, dotted EQ, chapter marker. Scrub fill against track (`accent` on `border`) is **1.10:1**. | In the default theme, progress bars and on/off states differ only by hue. The pairing PIN is unreadable outdoors. | Add `accent_ink`: Light Lime `#4F6B00` (6.1:1 on white, 5.5:1 on bg); dark themes alias it to `accent`. Use it wherever accent is text, a glyph, or a state indicator on a non-accent surface. For Light Lime scrub bars, fill with `accent_ink` (4.1:1 against the track) and keep a lime thumb with a 2 px ink ring. |
| **F-04** | Spec integrity | Ch0 §3.1 vs MOCK L19–113 vs CODE `core/theme.h` L21–67 vs ES L34, §8.2 | There are three token sets. The mock's ink is `#1F2024` where Ch0 says `#252629`; border is `#CBC9C2` vs `#D5D4D0`; the mock adds `--lip` / `--accent-lip`, which Ch0 lacks. CODE and ES still define Graphite / Paper Light / Pure Black with **white on accent**, which Ch0 forbids. There are three Home layouts: Ch1 (hero + 3×2 + strip, Music first), MOCK (Games first, badges, illustrated icons), and CODE + ES (5-row list plus Continue / Recent cards at `{548,163,…}` and a top-bar Now Playing pill). | README calls the spec "Engineering-Ready" and says tokens map "1:1" to `theme.h`. An implementer cannot tell which artefact wins, and ES's pixel rects point at a Home that Ch1 deleted. | Declare precedence in `docs/ux/README.md`: Ch0–Ch3 beat MOCK beat ES. Then: (a) add the `lip` tokens to Ch0 or remove lips from the mock; (b) rewrite ES §2, §4.1, §5, §8.2 for the new themes and Home; (c) land G-02 before any further screen work. |
| **F-05** | Text input | Ch2 §5.2 L287–306; REQ §4.5 | The OSK's two layers omit `, ? < > [ ] { } \ | ~` and backtick — 12 printable ASCII characters cannot be typed. Layer 2 has `[ABC]` twice (rows 2 and 3). There is no shortcut for the layer switch; it needs a D-pad trip to the bottom-left. `B` is backspace and only cancels when the field is empty, so cancelling a rename means deleting the whole filename first. L2/R2 are unused. | A user whose Wi-Fi password contains `?` or `,` cannot get online. Every password pays a round trip per digit. | **Use a 5-row layout** (52 px keys, 6 px gaps = 284 px, inside the 316 px panel) with a permanent digit row. **L2** = symbols layer, **R2** = shift, freeing row 3 for 10 character keys. The symbols layer then holds the remaining 30 punctuation marks. **SELECT** (or hold `B` 600 ms) = cancel; `B` = backspace; `X` = space; `START` = done; L1/R1 = caret. Add vertical wrap. Enlarge key labels from 20 px to 26 px. |

### High

| ID | Area | Where | Problem | Why it matters | Recommendation |
|---|---|---|---|---|---|
| **F-06** | Button semantics | `AGENTS.md` (Y = Options); Ch1 L87–88, L118–119; Ch2 L20–21, L165–166, L232–236, L279, L363–364; Ch1 L145, L148; MOCK `ingame-mixer` | **X and Y have no stable meaning.** Item options are on `Y` in Music Library but on `X` in Games, Files, Search, Recent, Reader and Playlists. Sort is `X` in Music and `Y` in Recent. `Y` is Favorite (Games, Photos), Multi-Select (Files), Edit Query (Search), Queue (Now Playing), Reset EQ, and Shift. Save Scope is `X` in Ch2 L136 but `Y` in the mock. | Muscle memory never forms, so users must read the hint bar on every screen. | **Adopt the majority pattern.** While browsing: `X` = options sheet for the focused item (sort and view go in the same sheet); `Y` = quick toggle (Favorite, or Select in Files). In players: `X` = Fullscreen, `Y` = Queue. Fix Music Library (swap) and Recent (`Y` Sort moves into the `X` sheet). Update the `AGENTS.md` line that says `Y` = Options. |
| **F-07** | Video fullscreen | Ch1 §3.3 L229–240 vs §3.2 L205 | (a) L1/R1 is Prev / Next video in Video Controls but cycles **Subtitle / Aspect** in Fullscreen. (b) Left / Right "seeks immediately", yet the HUD has an 8-button horizontal bar that also needs Left / Right. The spec says the bar is "navigated with Up / Down" and that Up / Down behaviour is "configurable". No focus state machine is defined. | A stray shoulder press silently changes aspect ratio. Two implementers will build two different HUDs. | **Use an explicit 3-state HUD.** *Hidden*: Left / Right seek, `A` pause, Down reveals. *Scrub row focused* (default on reveal): Left / Right seek. *Button row focused* (Down): Left / Right move focus, Up returns to scrub. L1/R1 = Prev / Next everywhere (or ±60 s). Subtitles and aspect live only in the bar and the `Y` drawer. Delete "configurable" from L236. |
| **F-08** | Scalability | Ch0 §1.2 L25–26, §5.4 L199; Ch1 L81; Ch2 L13, L196 | Lists show 5 rows and poster grids 6 cards; L2/R2 jumps one page. There is no A–Z index, no accelerated-scroll overlay, and no list / grid toggle. 2,000 songs is 400 pages; 800 ROMs is 134 pages. | Core browse tasks become minutes of holding Down. The iPod solved this in 2001 with accelerating scroll and a letter overlay. | (1) After 1.2 s of held Up / Down, show a 96 px letter overlay and jump by initial. (2) Make L2/R2 jump to the previous / next letter in alphabetical sorts (page jump otherwise). (3) Use the denser rows in F-09. (4) Add a list / grid toggle in the `X` sheet for Games and Albums. |
| **F-09** | Type and density | Ch0 §2 L42–53; README L16, L42; ES L36 | 16 px is 1.25 mm of **em**, not cap height. Cap height is about 0.91 mm, roughly 10 arcmin at 30 cm, which is below common legibility guidance. It equals about 8 pt on an iPhone, or 10.6 px on a Steam Deck. Meanwhile rows are 72 px + 12 px gap with a 4 px lip, so 5 rows fill 474 px of the 596 px box and leave 122 px empty (see `recent`, `files`, `search` screenshots). ES claims legibility "from ~2 m". | The spec says "large type" but ships small type in oversized boxes. Both readability and density lose. | **New scale:** screen title 30, heading 26, row title **24**, secondary **20**, metadata floor **18** (16 only for bold caps badges). **Rows 66 px with 8 px gap:** 7 rows under pills (510 ≤ 530 px) or 8 on a full pane (584 ≤ 596 px). Hint labels 20, keycap glyphs 18. Correct the "cap-height" wording and delete "~2 m". |
| **F-10** | Home IA | Ch1 §1.1–1.3; REQ §4.1, §4.2, §4.2.1 | REQ requires Continue Playing / Watching / Reading sections on Home, kept distinct from Recent, with Global Search as a primary destination. Ch1's Home has only a Now Playing hero and a Recent pill. There are no Continue surfaces and no Search entry (Ch2 L270 cites a "Search tile" that does not exist). Search is reachable only by `L3`, which the mock's hint bar omits. | "Pick up where I left off" is the top job of an entertainment handheld. Today it takes Home → app → Continue tab. | **Turn the hero into a Continue carousel.** Left / Right pages through Now Playing → last game (Resume or Launch per the save-state rule) → last video → last book, with page dots. `A` resumes. Make Zone 2 three pills of 308 px: `Search` · `Recent` · `Settings`. Keep `Y`, `L3` and `START` as mirrors. |
| **F-11** | Lock / pocket | Ch3 §3.1 L146–160; Ch0 L141, L134; REQ §4.6 | (a) Unlock is L1+R1 held for 1.0 s. Both shoulder buttons pressed together is exactly what a pocket squeeze does. (b) The FN **slide switch** is the default lock trigger, but unlock is a chord, so the physical switch can sit at "locked" while the software is unlocked. (c) REQ requires lock-screen transport controls; the spec offers only long-press Vol. (d) Ch0 L134 lists the L1+R1 chord under the L2/R2 row. | Either pocket unlocks or a switch whose position lies. Nobody can pause from the lock screen. | **Make the switch authoritative.** Switch on = locked; the guard pill reads "Slide FN switch to unlock"; chords are ignored. For software locks (CC tile, Power), unlock with a two-plane gesture: hold L1+R1, then press `A` within 1 s. Allow `A` = Play/Pause and L1/R1 = Prev/Next on the lock screen only while the screen is already awake. Fix the L134 typo. |
| **F-12** | Missing settings / state | Ch3 §1.1 (9 categories); Ch0 L168; REQ §5.8 (P0), §26 | There is no Language / Region / Date & Time category. The clock's 12 h / 24 h option "per Region setting" has no home. The first-run wizard sets language once and it can never be changed. There is no spec for an **unset clock** (no network, no RTC), yet the lock screen shows an 80 px clock and Recent shows "14 m ago". There is no text-size or high-contrast option, which REQ §26 requires. | Offline users get a wrong 80 px clock and wrong history ordering. A wrong first-run locale cannot be recovered. | **Rename category 9 to `System`** and add Language, Time Zone, Set Date & Time, 12 / 24 h, and Text Size (Default / Large, where Large adds 2 px to every role). **Clock-unset state:** show `--:--` in the top bar and lock screen, show dates as "Earlier" in Recent, and raise a one-time toast "Set the time in Settings → System". |
| **F-13** | Internationalisation | Ch0 §2.1 ("Inter / FreeType"); CODE `core/font.c` L54–67; REQ §26 | Only Inter and Literata load. There is no CJK, Cyrillic-extended, Thai or symbol fallback chain. Ch0 does not mention fallback. | Japanese ROM names, anime filenames and CJK music tags will render as tofu on a device whose main use is that content. | Specify a fallback chain in Ch0 §2.1: Inter → Noto Sans CJK (subset, JP / SC / KR by locale) → Noto Sans Symbols. Add per-glyph fallback in `font.c`. State the image-size budget. |
| **F-14** | Semantic colour | Ch0 L98–102; Ch2 L226, L231, L331; Ch3 L126; MOCK `files`, `overlay` | `warn` orange is used as **text** on light: the top-bar LAN URL (2.11:1) and the `Unavailable` badge, specified as "`warn_bg` / `warn` text" (2.10:1). Light `ok` is 3.8–4.2:1 and `danger` 4.1–4.6:1, both failing AA at 16 px. Separately, warning colour is used for features that are not warnings: the Web Companion card and the Lock tile. | Status text is unreadable in the default theme, and the one colour reserved for "attention" is diluted. | Text on `warn_bg` always uses `warn_fg` (7.5:1). Light Lime `ok` → `#1F7548` (5.1–5.7:1); `danger` → `#B82A22` (5.6–6.2:1). Restyle Web Companion and Lock tiles as normal on-state tiles. Draw the LAN URL in `text` with a small `ok` dot. |
| **F-15** | Code vs spec | `core/theme.h`; `shell/shell.c` L247, L308, L325; `domains/games/games_pause.c` L99–210; `games_menu_sub.c` L200; `media_browse.c` L202; `home_screen.c` L97–98, L223; `settings_screen.c` L42, L56; `core/types.h` L36–45 | High-impact divergences: (1) old themes with white on accent (3.4–4.1:1); (2) **51** text draws below 16 px across 11 files, where G-06 names two — the in-game overlay uses 11–13 px; (3) raw `[A] Play/Pause [</>]` body hint; (4) the default hint still says `[F] Quick`; (5) lists wrap where Ch0 §5.4 says clamp; (6) Settings is four tabs, not a 9-category rail; (7) there is no Photos or Recent domain; (8) the font layer has only Bold and Regular, while Ch0 specifies weights 500 / 600 / 700 / 800. | The running product is a different design from the canonical spec. | Sequence: G-02 tokens → a `core/type.h` role enum (so sizes cannot go below the floor) → shell chrome → per-domain work. Add a `check-architecture.sh` grep that fails on `font_draw*` sizes below the floor and on `"[A]` literals outside `hint_text()`. Either add Inter SemiBold / ExtraBold or reduce the Ch0 weights to 400 / 700. |
| **F-16** | Mock coverage | MOCK (17 screens); Ch3 §5 G-03, G-05 | All 17 screens are populated happy paths. The mock has **no** full OSK (Search shows a one-row `QWERTYUIOP` strip that cannot type "dune"), no modal or sheet, no destructive confirm, no empty or error or loading state, no Music Library, no Photo Viewer or active Reader, no onboarding, and no conflict dialog. G-03 and G-05 log these against the old `walkman-os-mock.html`, but the V2 mock that README names as "Visual Baseline" has the same holes. | The hardest screens (OSK, modals, sheets, long strings) have no visual reference, and that is where implementers improvise. | Add 8 mock screens before more code: full OSK (alpha + symbols), Save-Scope, destructive confirm, action sheet, Music Library list, FULL empty state, Wi-Fi list with an error row, and a long-title stress screen (CJK, 80-character names). |

### Medium

| ID | Area | Where | Problem | Why it matters | Recommendation |
|---|---|---|---|---|---|
| **F-17** | Video Controls | Ch1 §3.2 L179–193; MOCK `video-player` | There are two on-screen Fullscreen buttons plus `X`. Zone 0 exists only to hold one of them. The 960×316 preview stage is 3.04:1, so a 16:9 video fills 562 px of its width (41% matte) and a 4:3 video 421 px. Default focus is Play/Pause, so every video costs an extra move or press to go full screen. | Three paths to one action over-corrects G-01 and wastes a focus zone. | Keep **one** Fullscreen button, in the transport row, as the **default focus** (so `A`, `A` gives fullscreen playback). Remove Zone 0 focus. Size the stage to 16:9 (562×316, left-aligned) and use the freed 380 px for title, chapter and up-next. Add Settings → Video → "Open videos in fullscreen". |
| **F-18** | Reader shelf | Ch2 §3.1 L196–197; MOCK `reader` | Covers are `197×274`, which is 0.72 (about 5:7), not the mandated 2:3 (0.667). Cards of 225×378 mean only **4 books** are fully visible; row 2 is cut at about 45% by the hint bar. The title is printed on the cover and repeated below it. | This contradicts the `AGENTS.md` 2:3 rule, and it is the lowest density of any screen. | **Use a cover wall:** 5×2 covers at **160×240** (exact 2:3), 40 px column gap, 14 px row gap (494 px), with a 36 px one-line caption strip for the focused book. That shows 10 books instead of 4. Generated covers carry the title for coverless files. |
| **F-19** | Games grid | Ch0 L25; Ch2 L13–14; MOCK `games` | Box art is forced into a 16:9 `282×158` slot, though GBA, SNES and PS1 art is portrait or square. Subtitles vary per card ("SNES9x · RPG", "Favorite · 60 FPS", "PCSX · CHD"), and "60 FPS" is an unvalidated claim. | Cropped art looks cheap, and inconsistent metadata is unscannable. | Use a 4×2 grid of 222×246 cells with art contain-fitted in 222×200 on a neutral matte (8 visible). Fix the subtitle to `Platform · last played`. Show the emulator only when overridden. |
| **F-20** | Settings | Ch3 §1.1 L11; Ch0 L27 ("7 rail categories"); MOCK `settings` (7 categories) | Nine 64 px items with 10 px gaps need 656 px, more than the 596 px box, so the rail scrolls for one item. Ch0 says 7, Ch3 says 9 with 8 visible, and the mock shows 7 (no Controls or Storage, and Boot Slot filed under Power). | A scrolling rail hides the last category, and three documents give three counts. | Use 56 px rail items with 10 px gaps (584 px), so all nine fit without scrolling. Fix Ch0 L27 and the mock. Apply the F-02 treatment for the selected-unfocused rail item. |
| **F-21** | Control Center | Ch3 §2.1; REQ §4.4; MOCK `overlay` | It is called an overlay but is a full-screen takeover with its own top bar, so context is lost. Only 4 tiles are shown, though 8 fit (108+16+96+16+96+16+240 = 588 px). `Suspend` is the accent-styled default and runs with no confirmation, three Downs and an `A` from Volume. REQ's mute, Do Not Disturb, screenshot and incognito controls are missing. G-09 is still open in the V2 mock. | The quick panel is the most-used surface in the OS. | Keep the scrim over the live app. Ship a fixed 4×2 grid: Wi-Fi, Bluetooth, Airplane, Mute / Sleep Timer, Display Off, Lock, Web, Perf. Make all three Power pills neutral with no default accent. Suspend may stay one press, but must not look pre-selected. |
| **F-22** | In-game mixer | Ch2 §1.5 L127–150; REQ §6.7.1; MOCK `ingame-mixer` | (a) "Follow Master" is undefined on a 0–100% slider: is it a mode or simply 100%? There is no stated way to return to it. (b) The labels "Global ceiling", "relative to Master" and "3 Independent Channels" are engineering language. (c) The spec's overlay has 11 rows under the mixer and scrolls in a 640 px modal; the mock shows 4 tiles. (d) The mock gives `B` the accent keycap and puts a focusable `Exit Game` button inside the hint strip. | The contract is correct, but users will not understand why Music snaps back. | Define Follow Master as 100% relative, shown as the text `Follows volume` when untouched; `Y` on the row resets. Labels: **Overall** ("Everything · Vol buttons"), **Music** ("This game session only"), **Game** ("Saved for `<game>`" or "This session"). Put Zone 2 on a 2×3 tile grid (Save, Load, Picture, Controls, Game Settings, Exit) with the rest behind Game Settings. Only `A` gets the accent keycap. |
| **F-23** | Save scope | Ch2 L97–102 (modal) vs MOCK `emu-settings` (inline bar) | The spec describes a 640×400 modal with 4 choices, shown on save. The mock shows a persistent inline `Save changes to:` segmented bar. The mock's focus path to that bar is undefined, and `A` is labelled "Save" while a row is focused. | REQ says the user must see the scope before confirming. The inline bar does this better; the modal is an interruption. | **Adopt the inline bar** as the last focus row. Scope is pre-selected by entry context, `START` saves, and `B` with unsaved changes asks Discard / Save. Keep a modal only for In-Game Quick Settings, where there is no room. Rewrite Ch2 L97–102. |
| **F-24** | Toasts | Ch0 §5.5 L215–218 | Standard toasts at `{262,628,500,56}` cover the Home quick strip (y 628–686), the Now Playing and Video action docks (y ≈ 606–686), and the Control Center power row. That is exactly where the triggering control sits. | Feedback hides the control just pressed, and can cover the next target. | Render toasts **inside the hint bar** (`{0,706,1024,62}`), replacing hints for 2.5 s, so nothing in the content area is ever covered. Keep the volume / brightness OSD at the top. |
| **F-25** | Fullscreen HUD | Ch1 L227–232; MOCK `video-fs` | The spec's HUD bottom bar is y 608–768 (160 px). libmpv subtitles sit at about y 577–626, so the HUD overlaps them whenever it is shown or the video is paused. The mock's HUD is only 120 px and has no Chapters button or hint row, so it disagrees with the spec. | Subtitles are unreadable exactly when the user pauses to read them. | While the HUD is visible, raise mpv `sub-margin-y` by the HUD height. Use a 120 px HUD and drop the hint row, since the buttons are self-labelled. |
| **F-26** | Navigation edges | Ch0 §5.3 L185; L135–138; Ch2 L22, L239, L305, L366 | (a) The stack is 8 deep, but global jumps (`SELECT`, `START`, `L3`, "Open Files" pills, Recent → app) all push. Overflow behaviour is unspecified. (b) `START` is "global Settings", and also Console Settings, Refresh, Paste, Done and Reader menu. (c) `L3` opens Search on the same stick that navigates, so accidental clicks are likely. | Back becomes unpredictable after a few global jumps. | (a) Global jumps **replace** the top entry if the target is already on the stack (pop to it); on overflow, drop the oldest non-Home entry. (b) Drop the "global" claim for `START` and document it as the screen's primary commit / menu. (c) Accept `L3` only when the stick is inside the deadzone. |
| **F-27** | Missing states | Ch3 §4.3–4.4; ES §3.6 | Not specified: thumbnail and cover loading placeholders (decode is slow on an A133P); scan progress for large libraries (ES says "no spinner for v1"); SD2 pulled during playback or a game; Wi-Fi wrong password, connecting and captive-portal states; Bluetooth pairing failure; low storage; thermal throttling; charging while off; OTA failure and post-rollback notice; an unsupported file opened from Files. | These are the moments users judge quality by. | Add a states table to Ch3 §4.4 with copy for each. Placeholder rule: a neutral `surface_2` tile with a type glyph, swapped with no fade. Scan: a top-bar pill `Scanning 412 / 2,030` plus a partial list. |
| **F-28** | Truncation | Ch0 §2.2 L57 | End-ellipsis is the only rule. ROM and episode names differ at the end (`… (USA) (Rev 1)` vs `(Rev 2)`, `… S01E01` vs `E02`), so truncated rows become identical. | Users cannot tell items apart in exactly the libraries this device is for. | Marquee the **focused** row after 800 ms (40 px/s, 1 s end pause; off under Reduced Motion). Use middle-ellipsis for filenames in Files. |
| **F-29** | Surface contrast / lip | Ch0 L81–84; MOCK L26, L52, L78 | `border` on `bg` is 1.2–1.4:1 and `surface` on `bg` 1.08–1.14:1. In both dark themes `border` and `surface_2` are the same hex, so "`surface_2` fill + 2 px border" pills have no border. The mock's dark `--lip` (`#07080A` on `#0E0F12`) is 1.05:1, so the keycap lip disappears in Dark Lime and Dark Orange. | The "tactile lip" identity exists only in Light Lime; dark themes fall back to a generic dark card UI. Toggle-off tracks and slider tracks fail 3:1 for UI components. | Add `border_strong` for control boundaries and tracks: `#8E8C86` light, `#6A7080` Dark Lime, `#7A6050` Dark Orange (all ≥3:1). Use scrub tracks of `#4A505C` and `#5C4638` in the dark themes. In dark themes, draw the lip as a **lighter** bottom edge (`surface_2` + 8% white) — or drop lips everywhere. Decide and document it. |
| **F-30** | Destructive shortcuts | Ch1 L145, L148; MOCK `emu-settings` hint; Ch2 L301 | Unconfirmed, non-undoable face-button actions: `Y` resets the EQ to Flat, `X` removes a queue item, `Y` runs Restore Recommended, and `B` backspaces a pre-filled rename. These sit next to benign uses of the same buttons on other screens. | Given F-06, a wrong-button press is likely, and here it destroys work. | Either show a 4 s toast with an `A` Undo for each (which fits the hint-bar toast in F-24), or move them into the `X` sheet. |

### Low

| ID | Area | Where | Problem | Recommendation |
|---|---|---|---|---|
| **F-31** | Naming | Ch2 §4.2; Ch3 L37; MOCK `home`, `files`; REQ §15 | One feature has five names: Web Dashboard, LAN Web Companion, Web Companion, Web UI, LAN Web Drop. Also `musics` vs `Music/`, `Video` vs `Videos`, `Reader` vs `Ebook` vs `Books`, `PocketOS` vs `POCKET OS`, and `Sleep` vs `Suspend` (code `pacts[]`). PIN examples differ (`482 915` vs `482-916`). | Add a glossary to the README. Suggested: **Web Companion**, **Videos**, **Reader**, **PocketOS**, **Suspend**. |
| **F-32** | Chrome jargon | MOCK hint-bar meta and top badges; Ch1 L209; Ch2 L25 | The right-hand meta slot and top badges show implementation trivia: `libmpv SW`, `RetroArch Ready`, `Offline Index`, `Expert Hidden`, `Basic Mode`, `exFAT`, `Keep Indefinitely`, `Atomic OTA rollback ready`, and the theme name on Home. `Expert Hidden` advertises the feature the spec hides. | Reserve the meta slot for user state only: position (`12 / 124`), sort, or selection count. Leave it empty otherwise. |
| **F-33** | Mock rule-breaking | MOCK L8, L240–241, L451, L718, L864, L884–885, L922, L943, L1497; Ch0 §1.3, §3.2.3 | The "SDL2-ready" mock uses 14–15 px text (six places), a `radial-gradient` dot texture and a `linear-gradient` grid, Space Grotesk (not in spec or code), multi-colour illustrated tile icons (against the `currentColor` rule), and raw `Y: Full OSK · START: Go` body text. | Either legalise the dot texture, display face and colour app icons in Ch0 (they add the most character), or remove them. Fix the six sub-16 sizes. |
| **F-34** | Small inconsistencies | Ch0 L101, L170, L216–217; Ch0 L143 vs Ch3 L59; Ch0 L111; Ch1 L47 | Battery thresholds use `danger` at ≤10%, ≤15% and ≤5% in three places. Power short-press default is conditional in Ch0 and fixed in Ch3. The contrast claims of "10.9:1" and "8.2:1" are really 9.3 / 11.8 / 8.4. Home "Col 1 maps to last-visited pill" is unlearnable. | Use one threshold table: 20% amber, 10% red + toast, 5% modal. Correct the figures. Map Col 0–1 → left pill and Col 2 → right pill. |
| **F-35** | Distinctiveness | whole system | Only the hint bar and hero feel owned. Lists, pills and settings rows are stock rounded cards. The 7×7 px dotted EQ, which could be the signature, is 0.55 mm and reads as decoration. | Make the dot-matrix motif structural: use it for progress bars, the boot splash, the volume OSD and empty-state icons at 10–12 px dots. Drop per-row card chrome in lists (hairline rows + focus halo), which also buys the density in F-09. |

---

## 3. Contrast table (Ch0 §3.1 tokens)

AA thresholds: 4.5:1 for normal text, 3:1 for large text (≥24 px, or ≥18.7 px bold) and for UI components and state indicators.

| Pair (fg / bg) | Used for | Light Lime | Dark Lime | Dark Orange | Verdict |
|---|---|---:|---:|---:|---|
| `text` / `bg` | titles | 13.63 | 17.27 | 17.68 | Pass |
| `text` / `surface` | row titles | 15.13 | 15.19 | 16.42 | Pass |
| `text` / `accent_soft` | focused row | 13.36 | 13.39 | 14.50 | Pass |
| `muted` / `bg` | metadata | 5.84 | 7.29 | 8.03 | Pass |
| `muted` / `surface` | row subtitles | 6.48 | 6.41 | 7.46 | Pass |
| `muted` / `surface_2` | inactive pill | 5.23 | 5.18 | 6.61 | Pass |
| `muted` / `accent_soft` | focused subtitle | 5.72 | 5.65 | 6.59 | Pass |
| `accent_fg` / `accent` | label on accent | 9.29 | 11.78 | 8.37 | Pass (spec claims 10.9 / 8.2) |
| `hero_ink` / `hero_bg` | hero title | 15.13 | 15.19 | 16.42 | Pass |
| `hero_muted` / `hero_bg` | hero artist | 9.13 | 6.41 | 7.46 | Pass |
| `accent` / `hero_bg` | hero kicker | 9.29 | 10.36 | 7.77 | Pass |
| **`accent` / `surface`** | Resume text, PIN, caret, shuffle-on | **1.63** | 10.36 | 7.77 | **Fail in Light** (F-03) |
| **`accent` / `bg`** | dotted EQ, indicators | **1.47** | 11.78 | 8.37 | **Fail in Light** |
| **`accent` / `border`** | scrub fill vs track | **1.10** | 8.37 | 6.88 | **Fail in Light** |
| **`hero_track` / `hero_bg`** | unfilled scrub | 1.60 | **1.24** | **1.13** | **Fail (3:1) in all three** |
| **`focus_border` / `accent`** | ring on accent-filled control | 9.29 | **1.00** | **1.00** | **Fail in both dark themes** (F-01) |
| `focus_border` / `bg` | ring on canvas | 13.63 | 11.78 | 8.37 | Pass |
| `focus_border` / `accent_soft` | ring on focused card | 13.36 | 9.13 | 6.86 | Pass |
| `accent_soft` / `surface` | focus fill change | 1.13 | 1.13 | 1.13 | Imperceptible — the ring carries all focus |
| `accent_soft` / `bg` | focus fill on canvas | 1.02 | 1.29 | 1.22 | Imperceptible |
| `border` / `bg` | card edge | 1.34 | 1.41 | 1.22 | Decorative only; fails 3:1 for controls |
| `border` / `surface` | pill / toggle / track edge | 1.48 | 1.24 | 1.13 | **Fail (3:1)** (F-29) |
| `surface` / `bg` | card vs canvas | 1.11 | 1.14 | 1.08 | Very weak; Dark Orange cards nearly vanish |
| **`warn` / `bg`** | LAN URL in top bar | **2.11** | 8.18 | 6.97 | **Fail in Light** |
| **`warn` / `warn_bg`** | `Unavailable` badge as specified | **2.10** | 7.04 | 5.82 | **Fail in Light** |
| `warn_fg` / `warn_bg` | banner text | 7.47 | 10.34 | 9.54 | Pass |
| **`danger` / `bg`** | error text | **4.15** | 5.56 | 6.44 | **Fail in Light for normal text** |
| `danger` / `surface` | error text | 4.61 | 4.89 | 5.98 | Marginal |
| `danger` / `warn_bg` | destructive row | **4.14** | 4.78 | 5.38 | **Fail in Light for normal text** |
| **`ok` / `bg`** | "Connected" | **3.80** | 8.77 | 9.06 | **Fail in Light for normal text** |
| **`ok` / `surface`** | "Connected" | **4.22** | 7.71 | 8.42 | **Fail in Light for normal text** |
| `accent` / `lock_bg` | LOCKED label | 9.29 | 11.78 | 8.37 | Pass |
| `accent_light` / `lock_guard_bg` | guard pill text | 10.52 | 12.60 | 10.09 | Pass |
| `lock_card` / `lock_bg` | lock card edge | 1.21 | 1.14 | 1.08 | Weak, decorative |

Reader paper themes (Ch2 L205) all pass: 15.8, 12.3, 14.7 and 16.7.

Shipped code themes (`core/theme.h`): white on accent is 3.45 (Graphite), 4.12 (Paper Light) and 3.68 (Pure Black) — fails for normal text. Paper Light `muted` on `surface` is 4.31, which fails. Graphite `focus` vs `surface` is 1.16 and Paper Light 1.05, so the focus fill is effectively invisible.

**Proposed token additions and changes**

| Token | Light Lime | Dark Lime | Dark Orange | Result |
|---|---|---|---|---|
| `accent_ink` (new) | `#4F6B00` | = `accent` | = `accent` | 6.1 on white / 5.5 on bg / 5.4 on soft |
| `focus_border` | `#252629` (unchanged) | `#F4F3EF` | `#F4F3EF` | Offset halo; ≥13:1 against bg in all themes |
| `border_strong` (new) | `#8E8C86` | `#6A7080` | `#7A6050` | 3.0–3.9 against bg and surface |
| `hero_track` / scrub track | fill uses `accent_ink` | `#4A505C` | `#5C4638` | Track vs card ≈2.1; accent vs track 5.0 / 3.75 |
| `ok` | `#1F7548` | unchanged | unchanged | 5.1–5.7 |
| `danger` | `#B82A22` | unchanged | unchanged | 5.6–6.2 |
| Warn text | always `warn_fg` | — | — | 7.5 |

---

## 4. Spec contradictions

1. **Themes.** Ch0 and `AGENTS.md` say Light Lime / Dark Lime / Dark Orange. ES L34 and §8.2, `theme.h`, and `settings_screen.c` L56 say Graphite / Paper Light / Pure Black. README L47 claims a 1:1 mapping to `theme.h`.
2. **Token values.** Ch0 §3.1 and MOCK L19–113 differ for ink, border, surface_2, hero_*, warn and lock_*. The mock's `lip` and `accent-lip` tokens are absent from Ch0, although `AGENTS.md` mandates "tactile hardware bottom lips".
3. **Home.** Ch1 has Music / Video / Games in the top row with default focus on Music. The mock has Games / Music / Video with Games focused, plus badges and subtitles. ES §4.1 and the code have a list plus Continue / Recent cards. ES §5 specifies a top-bar Now Playing pill with a `SEL` chip (14 px) that Ch0 §5.1 does not have.
4. **Home hints.** Ch1 L58 lists five hints including `[L3] Search` and `[MENU] Quick`. The mock shows four, with `MENU Control`.
5. **`Y` button.** `AGENTS.md` says Y = "Select / Recent / Options". Ch2 puts Options on `X` in Games, Files, Search and Recent. Ch1 puts Options on `Y` in Music Library.
6. **Save Scope button.** Ch2 L136 and L150 say `X`; the mock's in-game mixer says `Y`.
7. **Save-Scope surface.** Ch2 L97 specifies a modal with 4 choices. The mock shows an inline 3-choice bar with no Cancel.
8. **Recent Activity.** Ch2 has 7 pills including Audio, `X` = action sheet, `Y` = sort, `B` = previous screen. The mock has 6 pills, `X` = Remove, `B` = Home.
9. **Settings categories.** Ch0 L27 says 7; Ch3 says 9; the mock shows 7 with different contents; the code has 4 tabs. Boot Slot is under Power in the mock and under Updates in Ch3.
10. **List rows.** Ch0 L26 says "6 rows (full) or 5 (below pills)", but 6 rows fit below pills (558 px ≤ 596 px). Ch0 §5.4 says "No wrap"; `media_browse.c` L202 and `home_screen.c` L97 wrap.
11. **Reader covers.** `AGENTS.md` and Ch2 say "2:3 portrait", but Ch2's own dimension, `197×274`, is 0.72.
12. **Hints in body.** `AGENTS.md` and Ch0 §5.2 say never to draw raw `[A]` in bodies. ES §3.2 says "`hint` is drawn by the component" under the pill (15 px in compact, below the floor), then its checklist says "inline hint drawing removed". ES contradicts itself.
13. **Borders.** Ch0 §1.3 specifies 2 px resting borders. ES specifies 1 px rings, and the code uses 1 px.
14. **Type floor.** `AGENTS.md` says "never < 14 px (hard 16 px floor for metadata)". Ch0 says a 16 px floor with no exceptions. ES uses 15 px. The mock uses 14–15 px. The code goes down to 11 px.
15. **Typeface.** Ch0 says Inter at weights 500–800. The mock uses Inter plus Space Grotesk. The code has Inter Bold / Regular and Literata only.
16. **Video Controls seek.** Ch1 says ±10 s. G-01 says "standardise to ±10 s", while the code has −5 s / +10 s. Music scrub is ±5 s (Ch1 L107). No reason is given for the difference.
17. **L1/R1 in video.** Prev / Next video in Ch1 §3.2; Subtitle / Aspect in §3.3.
18. **Power short-press default.** Ch0 L143 is conditional (Audio-Only if audio is playing, otherwise Suspend). Ch3 L59 is fixed at Audio-Only.
19. **Battery thresholds.** ≤10% (Ch0 L101), ≤15% (L170, L216) and ≤5% (L217) all use `danger` or critical language.
20. **Control Center.** REQ §4.4 requires mute, DND, screenshot and incognito. Ch3 §2.1 omits them. Ch3 calls it an overlay but lays it out "Inside Standard Chrome".
21. **Lock screen.** REQ §4.6 requires transport controls and independent hiding of art, title and artist. Ch3 has no transport and one combined toggle.
22. **Home destinations.** REQ §4.1 lists Applications and Global Search as primary destinations, and §4.2 requires Continue sections. Ch1 has none of these.
23. **First run.** REQ §28.1 lists 13 steps including date / time, dashboard security, hotkey test and calibration. Ch3 §4.2 has 6. Date / time has no home after onboarding either.
24. **Search.** REQ §13.2 requires search-as-you-type and suggestions. Ch2 §5.1 never says where results appear while the OSK is open. The mock shows a third design (a one-row key strip).
25. **Folder names.** Ch3 L178 uses `Music/`, `Videos/`, `ROMS/`. The mock and Ch2 L226 use `musics`, `videos`, `roms`.
26. **Doc references.** ES L44 cites `docs/ui-preview.html` as the preview. README cites the V2 mock and the walkman mock. Ch3 §5 audits mainly the walkman mock.

---

## 5. Assessment of the existing gap audit (G-01–G-14)

| ID | Correctly identified? | Resolved in V2 mock / code? | Comment |
|---|---|---|---|
| G-01 | Yes | Mock: yes. Code: no. | The fix over-corrects with two Fullscreen buttons (F-17). The HUD focus model is still undefined (F-07). |
| G-02 | Yes — the most important item | No (`theme.h` unchanged) | Misses that the Ch0 tokens it mandates have their own failures (F-01, F-03) and differ from the mock (F-04). |
| G-03 | Yes, against the old mock | The V2 mock still lacks Music Library and the EQ, Queue and More sheets | Stale. It should be re-run against the V2 mock (F-16). |
| G-04 | Yes | Partial (`games_pause.c` exists, with 11–15 px text) | — |
| G-05 | Yes, against the old mock | The V2 mock still lacks OSK, Photo Viewer, active Reader, file ops and conflict dialog | Stale. The OSK it points to is itself deficient (F-05). |
| G-06 | Under-counted | No | Names 2 draws in one file; there are 51 across 11 files (F-15). |
| G-07 | Yes | Mock fixed. Code `shell.c` L325 still says `[F] Quick`. | The audit blames only the mock. |
| G-08 | Yes | Mock: 6 digits. | New issues: PIN unreadable in lime (F-03), inconsistent examples, PIN shown permanently in a file row. |
| G-09 | Yes | **No** — the V2 mock still shows 4 tiles | See F-21. |
| G-10 | Yes | No | ES §10 is a good, actionable list. |
| G-11 | Yes | Not in mock | Misses unconfirmed destructive face-button shortcuts (F-30). |
| G-12–14 | Yes (feature not built) | No | These are backlog items rather than UX gaps. IDs are out of order, and there is no owner or status column. |

**What it missed entirely:** F-01 to F-14, F-18 to F-20, and F-22 to F-30. That covers focus visibility, the accent grammar, Light Lime contrast, X/Y consistency, OSK charset, library scale, type calibration, Continue on Home, lock-switch desync, date / time, CJK, toast occlusion, subtitle overlap, stack overflow, missing states and truncation.

---

## 6. What is genuinely good — keep these

- **The dark hero on a light canvas** (Light Lime Home, Control Center). It is the strongest visual idea and reads at a glance.
- **The keycap hint bar** with a single accent `A` — learnable, consistent and cheap in SDL.
- **The "visible control and shortcut" principle** (README §1.4), which is right for a gamepad-only device.
- **The empty-state philosophy** (ES §1, §3.5–3.6, §10): no fake data, one action or none, calm copy, a banned-word list, and "loading is not empty". This is the best-written part of the docs. Only its tokens and rects are stale.
- **Default focus on Cancel**, explicit-verb confirm buttons, and the non-destructive history copy (Ch2 L355–358).
- **Emulator settings rows**: friendly label, plain description, inheritance badge and apply-timing (mock `emu-settings`). This is better than any shipping CFW.
- **The three-channel mixer contract** (session-scoped Music, saveable Game, explicit disabled states). The semantics are right; only the labels need work.
- **The Recent Activity rules**: non-jumping refresh banner, `Unavailable` rather than deleted, and Resume only when a valid save exists.
- **Always-dark lock screen, auto screen-off, and the rejection flash.**
- **Hardware honesty** — omitting absent hardware rather than disabling it — and the clear power-state vocabulary (Display Off vs Suspend).
- **Horizontal wrap in the OSK**, clamped lists, and the remembered column across Home zones.
- **The exact geometry arithmetic** (`308×3 + 18×2 = 960`). The discipline is valuable even where the numbers should change.

---

## 7. Prioritised fix roadmap

### Quick wins (document and token edits, hours each)

1. **Tokens.** Add `accent_ink` and `border_strong`; change dark `focus_border` to `#F4F3EF`; fix light `ok` and `danger`; use `warn_fg` for all warn text. Update Ch0 §3.1 and the mock `:root` blocks together (F-01, F-03, F-14, F-29).
2. **Focus grammar.** Add the four-row focus / on / primary / selected-unfocused table to Ch0 §3.2 (F-02).
3. **X/Y grammar.** Write one table in Ch0 §4.1, fix Music Library and Recent, and update `AGENTS.md` (F-06).
4. **Precedence line and glossary** in `docs/ux/README.md`. Mark ES §2, §4.1, §5 and §8.2 as stale (F-04, F-31).
5. **Small corrections.** L1+R1 row typo, battery thresholds, contrast figures, Reader cover dimensions, settings rail at 56 px, six rows under pills, the Follow Master definition, power short-press default (F-34, F-18, F-20, F-22).
6. **Toasts into the hint bar** and the subtitle margin rule (F-24, F-25).
7. **Meta slot rule**; strip jargon (F-32).
8. **Code hygiene.** Add the `check-architecture.sh` greps for the font floor and raw `"[A]` literals; replace `[F] Quick` (F-15).

### Structural (design, then build)

1. **Land G-02 with the corrected tokens**, plus a role-based type API (`TYPE_TITLE`, `TYPE_ROW`, `TYPE_META`) so sizes are not literals (F-15, F-09).
2. **Re-rhythm lists and grids.** 66 px rows with 24 / 18 type, the Reader cover wall, the 4×2 games grid, the letter-jump overlay, and the focused-row marquee (F-08, F-09, F-18, F-19, F-28).
3. **OSK v2.** Five rows, full ASCII, L2/R2 layers, SELECT cancel, live results, with a mock first (F-05, F-16).
4. **Home v2.** Continue carousel in the hero and Search / Recent / Settings pills, then reconcile the mock, ES and code to it (F-10, F-04).
5. **Fullscreen HUD state machine** and a single Fullscreen button (F-07, F-17).
6. **Lock model** tied to the FN switch, with a two-plane software unlock (F-11).
7. **System category** (language, time, text size), the clock-unset state, and a CJK fallback chain (F-12, F-13).
8. **Control Center** as a true overlay with 8 tiles; the in-game overlay as a tile grid (F-21, F-22).
9. **Mock completeness.** Add the 8 missing screens and a long-string / CJK stress board, then re-run the gap audit against the V2 mock only (F-16, F-27).
10. **Identity pass.** Make the dot-matrix motif structural and decide the lip treatment in dark themes (F-29, F-35).
