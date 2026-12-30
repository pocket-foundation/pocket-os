# RetroAchievements

Live. Preview: `docs/retroachievements-mock.html` (approved 2026-12-28). Built for 1.0.3.

## What the player sees

- **Sign in:** Settings › Games & apps › RetroAchievements: user name, password, Sign in. The password is sent once and never kept; the card holds the key the site gives back (`<SD1>/.pocketos/achievements/account`, readable by the system only, never in a backup). Same page: points, cards on or off, sign out, how many are waiting to be sent.
- **Without an account** nothing is read or sent; the in-game menu says "Sign in".
- **A card when a game starts** that has some: "6 achievements, 3 unlocked", without a sound. Never for a game that has none.
- **A card** at the top left for each unlock, with one quiet sound mixed into the game (`retroarch_chime.c`). It never covers the menu and never stops the game.
- **The list:** in-game menu › Game options › Achievements ("3 of 6"), and `X` in About this game. Games details have one line, "Achievements 3 of 6", once a game was started with an account.
- **Is this game followed?** The line in Game options is there on every system in the list below and says it (`achv_why()`):

  | Line | Meaning | `A` |
  |---|---|---|
  | 3 of 6 | followed | opens the list |
  | 3 of 6 · Offline | followed from what the card has, sent later | opens the list |
  | Checking... | just started, asking the site | |
  | None for this game | the site has none for exactly this file (another region, a patch, a translation) | says so |
  | Not for this file | a kind of file without a fingerprint (`.pbp`, `.cdi`) | says so |
  | No connection | the site did not answer; tried again automatically 4 times | tries again now |
  | Sign in, Sign in again | no account, or the site no longer takes the key | says where |
  | Incognito | nothing is sent | says so |

## Rules

- **Casual only.** Hardcore needs the site's approval after 6 months in public (end of June 2027): it is not shown and not named.
- **Needs Wi-Fi when the game starts** (5 tries, one every 30 s), unless the card has the game's achievements ("Without Wi-Fi" below). An unlock without Wi-Fi is kept in `achievements/unsent.tsv` before it is sent and goes out later, with the time it was earned; the account that earned it stays with it.
- **Progress goes with a save state** (`<state>.ach`) and with rewind; reset starts it again. What is unlocked is never lost by loading an older state.
- **What the site is told:** the fingerprint of the game, what is unlocked, and every two minutes that it is being played (all emulators do this). Never file names. Nothing for a game started in private (Incognito).
- The emulator names itself honestly: `PocketOS/<version> (Linux) <core>/<version>`.

## Without Wi-Fi

Built 2026-12-28 after `docs/achievements-offline-mock.html`. **Games › Emulation settings › Achievements:** one press gets the achievements of all games (or of one system); later only the new ones. It pauses while a game runs, goes on when the page is left, and can be paused or stopped. `Y`: get again, remove from the card.

- **At the start of a game** the first of its three requests decides: no answer, a site that is down or the login page of a Wi-Fi network, and all three come from the card. The card at the start says "Offline, sent later".
- **Every start with Wi-Fi keeps the same** for that game, without a visit to the page.
- **Unlocks** wait in `unsent.tsv` and are remembered in the game's `.got`, so nothing is earned twice. They are sent at the next start of a game, when the page's job starts, or within a minute once Wi-Fi is there and no game runs.
- **Considerate to the site:** one request a second, one after another; only files whose fingerprint is in the site's own list and that have achievements are asked for; the player's unlocks only where there are some; never "is playing". Pictures are not fetched here: 746 games have 52,287 of them, about 300 MB to download and 6.4 GB on a card with 128 KB blocks (measured 2026-12-28). They come when a game is started with Wi-Fi, and when a list of achievements is opened with Wi-Fi the missing ones of that list are fetched (`achv_pic_want()`).
- **On the card** (`achievements/offline/`, not in a backup, can be fetched again): `<fingerprint>.set` the site's answer, packed; `<fingerprint>.got` what is unlocked, with the account's name; `games.tsv` which files were looked at, without names.
- **Proven on the handheld (2026-12-28)** on all nine systems with test games of our own and a made-up site: everything fetched (requests at least 1.04 s apart), then with nobody answering each game started from the card, unlocked, and its unlock waited to be sent. The real site and a real library work too (746 games, 2026-12-28). `Start` goes on with the systems that are not finished, then looks for new games in the others. While files are told apart the row counts them ("Checking 19 of 40", no bar); a bar only stands on the system games are being got for, so it never fills twice. The number on top has no total until the job ends.
- **Decided 2026-12-28 (the owner): the RetroAchievements team is not asked first.** Nothing of the site is shipped in PocketOS; each user gets the achievements with their own account. The site's rules say casual play needs no approval ("Any emulator can integrate RetroAchievements in casual mode without prior approval", its Hardcore Compliance page). Its FAQ still says "We don't currently support a fully offline mode": if the team objects, this tab is what to switch off.

## Systems

NES, SNES, Mega Drive, GB, GBC, GBA, PlayStation, PSP, Dreamcast, and Nintendo 64 (2026-12-30, .z64 and .zip; .n64 and .v64 give the same fingerprint). Each was proven on the handheld with its real emulator and a test game of our own (2026-12-28): right fingerprint, right place in memory, exactly one unlock. A new system goes into `SYS[]` in `achv.c` only after the same proof.

Discs: `.cue` / `.bin`, `.gdi`, `.iso`, `.cso`, `.chd` (any track, `achv_chd.c`) and `.m3u` (its first disc). **Not PlayStation `.pbp` or Dreamcast `.cdi`**: no fingerprint, so no achievements; the game itself plays as before.

Cost on the handheld (SNES, idle clock): 0.5 ms a frame with 102 achievements.

## Code

`achv.c` the engine around the `rcheevos` library (`frontend/vendor/rcheevos`, MIT, unchanged) · `achv_mem.c` the game's memory · `achv_hash.c` the fingerprint, on a worker · `achv_chd.c` packed discs (`frontend/vendor/libchdr`, BSD, as in PCSX ReARMed) · `achv_req.c` the requests, on a worker · `achv_keep.c` what the card has for playing without Wi-Fi · `achv_off.c` the job that gets it for all games, `achv_off_ask.c` its requests, `achv_off_list.c` the files it looked at, `achv_off_tab.c` the tab · `achv_data.c` what is kept on the card · `achv_card.c`, `achv_pic.c`, `achv_list.c` what is drawn · `core/achv_net.c` curl, `core/achv_account.c` the account · `settings/settings_achv.c`.

The library is compiled as gnu11: with c11 its `strdup()` is not declared, and on ARM64 the pointer loses half of itself (crashed on the handheld, never on the Mac).

## Tests

`scripts/test-achievements.sh`: the real UI with a made-up site and a made-up emulator. Not tried: a real account (the owner's), a real game.
