# PocketOS Common Workflows (Wayfinding Recipes)

## Recipe 1: Work on the Music / Media Player in Isolation
1. **Background playback / IPC:** Edit `daemons/pocket-musicd/main.c` and `daemons/pocket-musicd/audio_engine.c`.
2. **UI state & 3-channel mixer:** Edit `frontend/src/domains/media/media_session.c`.
3. **Full Music & Videos screen:** Edit `frontend/src/domains/media/media_screen.c`.
4. **Verify:** Run `./scripts/check-architecture.sh` (builds all 3 binaries with `-Werror` and checks boundaries).

## Recipe 2: Add a New Frontend Domain Screen
1. Add a new enum value (e.g. `DOMAIN_SETTINGS`) to `domain_id_t` in `frontend/src/core/types.h`.
2. Create `frontend/src/domains/<name>/<name>_screen.h` declaring `const screen_vtable_t *<name>_screen_vtable(void);`.
3. Create `frontend/src/domains/<name>/<name>_screen.c` implementing `on_enter`, `on_action`, and `render` using only `core/` headers (and `domains/media/media_session.h` if needed).
4. Add `src/domains/<name>/<name>_screen.c` to `SRCS` in `frontend/Makefile`.
5. Include `<name>_screen.h` and call `shell_register(shell, <name>_screen_vtable());` in `frontend/src/main.c`.
6. Run `./scripts/check-architecture.sh` and confirm all 4 checks pass.

## Recipe 3: Add a Sheet, Dialog or Background Job
Both interfaces come from the same call; write `ui_console() ? a : b` only for a size no helper covers.

| You need | Use |
|---|---|
| Panel | `kb_panel()` (`core/kb.h`), placed with `ui_centre_x()` / `ui_centre_y()` |
| Type sizes in it | `ui_title_px()`, `ui_label_px()`, `ui_value_px()`, `ui_meta_px()` (`core/kb_form.h`) |
| Row background | `kb_list_row()`; text colours from `kb_row_fg()` / `kb_row_muted()` |
| Row of keys | `kb_buttons()` (as wide as the label) or `kb_buttons_fill()` (equal widths); icon with `KB_BTN_ICON(ICON_…)` |
| "Are you sure?" | `kb_confirm()`; focus cancel first |
| Title + one line + two keys in Files | `fs_ask_sheet()` (`files_priv.h`) |
| Title band of a media sheet | `media_sheet_title()` (`media_ui.h`) |
| Decode or load off the main thread | `job1_t` (`core/job1.h`): submit, then take the result in render |
| Save a small file | `fsx_write()`, or `fsx_begin()` + `fprintf` + `fsx_commit()` (`core/fsx.h`); `durable` = 1 only for what the user made |

Files draws one set of facts twice: what the list shows is in `files_view_data.c`, how it looks in `files_view.c` (Modern UI) and `files_view_c.c` (Console UI). Change words, counts and scrolling in the first one only.

## Recipe 4: Add or Move a Settings Row
Rows are found by id everywhere, so names, order and category can change without touching saved settings.

1. `settings_priv.h`: add a `SID_…` to `set_id_t`.
2. `settings_rows.c`: add its line at the place it should be shown: category, heading (only on the first row under it), name, help, everyday words for find, kind, choices, factory value. One saved value = one row. `FAC_NONE` = never counted as changed.
3. Saved in `settings.conf`: a field in `sys_prefs_t` (`core/sys_hw.h`) and its key in `core/prefs.c`, then one line in `BINDS` (`settings_prefs.c`), with an apply function if it must act at once and a value map when the order shown is not 0, 1, 2. The factory value must equal the default in `core/prefs.c`.
4. A page: `open_page()` in `settings_data.c`; the value in words: `set_format()`; a live help line: `set_help()`.
5. Open a row from another domain: `open_request_set(DOMAIN_SETTINGS, "row:<id>", NULL)` with the id from `core/set_index.h`; inside settings `settings_goto(SID_…)`.

Look at it in both interfaces and at `text size` extra large: the help must fit its lines and the name must not meet the value.
