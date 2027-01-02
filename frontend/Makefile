CC ?= gcc
PKG_CONFIG ?= pkg-config
MUSICD_DIR ?= ../daemons/pocket-musicd

# The handheld: device.h and the platform sources (devices/README.md). `make DEVICE=<folder in devices/>`
DEVICES_DIR ?= ../devices
OBJDIR      ?= build/obj
DEVICE_H_DIR = $(OBJDIR)/device
all:   # stays the default goal
include $(DEVICES_DIR)/device.mk
PLAT_SRCS = $(wildcard src/platform/$(DEV_SOC_FAMILY)/*.c src/platform/$(DEV_SOC)/*.c)
ifeq ($(wildcard src/platform/$(DEV_SOC)/*.c),)
$(error $(DEVICE): no src/platform/$(DEV_SOC)/ yet (devices/README.md))
endif

# libmpv: Homebrew's mpv.pc lists a dependency by file path, which pkgconf
# rejects; fall back to the .pc variables (no Requires walk) when it fails.
MPV_CFLAGS := $(shell $(PKG_CONFIG) --cflags mpv 2>/dev/null || echo "-I$$($(PKG_CONFIG) --variable=includedir mpv)")
MPV_LIBS   := $(shell $(PKG_CONFIG) --libs mpv 2>/dev/null || echo "-L$$($(PKG_CONFIG) --variable=libdir mpv) -lmpv")

SDL_CFLAGS := $(shell $(PKG_CONFIG) --cflags sdl2 freetype2) $(MPV_CFLAGS)
SDL_LIBS   := $(shell $(PKG_CONFIG) --libs sdl2 freetype2 zlib) $(MPV_LIBS)

CFLAGS  ?= -O2 -Wall -Wextra -std=c11
# gcc only warns about an undeclared function, then cuts a returned pointer to 32 bits.
override CFLAGS  += -Werror=implicit-function-declaration -Werror=int-conversion
override CFLAGS  += $(SDL_CFLAGS) -Isrc -I$(DEVICE_H_DIR) -I$(MUSICD_DIR) -isystem vendor -isystem vendor/rcheevos/include -isystem vendor/rcheevos/src -isystem vendor/libchdr/include
override LDFLAGS += $(SDL_LIBS) -lm -ldl

# macOS desktop preview: expose BSD APIs hidden by _POSIX_C_SOURCE, and map
# Linux's st_[am]tim to Darwin's st_[am]timespec. Linux builds are unchanged.
ifeq ($(shell uname -s),Darwin)
override CFLAGS  += -D_DARWIN_C_SOURCE -Dst_mtim=st_mtimespec -Dst_atim=st_atimespec
endif

# Reader extras, detected so a desktop build works without them:
#   libarchive -> CBR / CB7 / CBT comics (CBZ never needs it)
#   libjpeg    -> DCT-scaled JPEG decode for comic pages and covers (else stb)
#   MuPDF      -> PDF (Buildroot installs headers to staging; on a desktop
#                 pass MUPDF_CFLAGS=-I<src>/include MUPDF_LIBS="-L<lib> -lmupdf -lmupdf-third")
HAVE_LIBARCHIVE ?= $(shell $(PKG_CONFIG) --exists libarchive && echo 1)
ifeq ($(HAVE_LIBARCHIVE),1)
override CFLAGS  += $(shell $(PKG_CONFIG) --cflags libarchive) -DPOCKET_HAVE_LIBARCHIVE
override LDFLAGS += $(shell $(PKG_CONFIG) --libs libarchive)
endif
HAVE_LIBJPEG ?= $(shell $(PKG_CONFIG) --exists libjpeg && echo 1)
ifeq ($(HAVE_LIBJPEG),1)
override CFLAGS  += $(shell $(PKG_CONFIG) --cflags libjpeg) -DPOCKET_HAVE_LIBJPEG
override LDFLAGS += $(shell $(PKG_CONFIG) --libs libjpeg)
endif
MUPDF_LIBS ?= -lmupdf
HAVE_MUPDF ?= $(shell printf '\043include <mupdf/fitz.h>\n' | $(CC) $(MUPDF_CFLAGS) -E -x c - >/dev/null 2>&1 && echo 1)
ifeq ($(HAVE_MUPDF),1)
override CFLAGS  += $(MUPDF_CFLAGS) -DPOCKET_HAVE_MUPDF
override LDFLAGS += $(MUPDF_LIBS)
endif

SRCS = \
	src/main.c \
	src/main_idle.c \
	src/main_screen.c \
	src/main_hud.c \
	src/main_jack.c \
	src/main_exit.c \
	src/main_btaudio.c \
	src/dev_snapshot.c \
	src/main_repeat.c \
	src/main_power.c \
	src/main_wait.c \
	src/core/wake.c \
	src/core/still.c \
	src/core/moves.c \
	src/core/moves_sheet.c \
	src/core/page_move.c \
	src/shell/shell_page.c \
	src/core/busy.c \
	src/core/vblank.c \
	src/main_input.c \
	src/core/draw.c \
	src/core/dots.c \
	src/core/dots_face.c \
	src/core/dots_art.c \
	src/core/dkit.c \
	src/core/dkit_row.c \
	src/core/home_data.c \
	src/core/kb.c \
	src/core/kb_media.c \
	src/core/kb_signal.c \
	src/core/fun_color.c \
	src/core/theme_con.c \
	src/core/fun_motion.c \
	src/core/fun_sticker.c \
	src/core/fun_ill.c \
	src/core/logo.c \
	src/core/webd_client.c \
	src/core/net_power.c \
	src/core/sys_notice.c \
	src/core/font.c \
	src/core/font_cache.c \
	src/core/font_fallback.c \
	src/core/font_pixel.c \
	src/core/icon_data.c \
	src/core/sprite.c \
	src/core/app_icon.c \
	src/core/art_job.c \
	src/core/art_job_parse.c \
	src/core/art_job_text.c \
	src/core/art_one.c \
	src/core/art_proc.c \
	src/core/art_cmd.c \
	src/core/art_fake.c \
	src/core/osk.c src/core/osk_dots.c \
	src/core/empty_state.c \
	src/core/osd.c \
	src/core/disc_refs.c \
	src/shell/control_center.c \
	src/shell/cc_draw.c src/shell/cc_dots.c src/shell/lock_dots.c src/shell/panels_dots.c \
	src/shell/cc_backdrop.c \
	src/shell/shell_music.c \
	src/shell/screenshot.c \
	src/shell/shell_notify.c \
	src/shell/lock_screen.c \
	src/shell/shell_keys.c \
	src/shell/switcher.c \
	src/shell/power_menu.c \
	src/shell/lock_draw.c \
	src/shell/lock_music.c \
	src/shell/lock_pad.c \
	src/shell/lock_wall.c \
	src/core/wallpaper.c \
	src/core/wall_list.c \
	src/core/png_write.c \
	src/core/lock.c \
	src/core/recents.c \
	src/core/companion.c \
	src/core/remote_pics.c \
	src/core/launcher.c \
	src/core/port_levels.c \
	src/core/open_request.c \
	src/core/later.c \
	src/core/light.c \
	src/core/tabbar.c src/core/ui.c src/core/motion.c src/core/stick.c src/core/vscroll.c src/core/fsx.c src/core/job1.c src/core/pic_file.c src/core/stb_image_impl.c src/core/rescan.c src/core/kb_slide.c src/core/kb_form.c \
	src/core/sys_hw.c \
	src/core/sys_power.c src/core/sys_amp.c src/core/sleep_log.c \
	src/core/leds.c \
	src/core/pad_test.c \
	src/core/sfx.c \
	src/core/side_switch.c \
	src/core/audio_out.c \
	src/core/prefs.c \
	src/core/clock.c \
	src/core/clock_tz.c \
	src/core/achv_net.c \
	src/core/achv_account.c \
	src/core/idle.c \
	src/core/hold.c \
	src/shell/shell.c \
	src/shell/shell_prof.c \
	src/shell/shell_hud.c \
	src/shell/shell_partial.c \
	src/shell/shell_chrome.c \
	src/shell/shell_art.c \
	src/shell/shell_power.c \
	src/shell/clock_prompt.c \
	src/shell/first_boot.c \
	src/shell/boot_handover.c \
	src/domains/home/home_screen.c \
	src/domains/home/home_main.c \
	src/domains/home/home_console.c \
	src/domains/home/home_dots.c \
	src/domains/home/home_dots_draw.c \
	src/domains/home/home_console_hero.c \
	src/domains/home/home_recent.c \
	src/domains/home/home_recent_draw.c src/domains/home/home_recent_dots.c \
	src/domains/files/files_screen.c \
	src/domains/files/files_view.c \
	src/domains/files/files_dots.c src/domains/files/files_dots_sheets.c src/domains/files/files_dots_xfer.c \
	src/domains/files/files_dots_trash.c src/domains/files/files_dots_net.c src/domains/files/files_dots_web.c \
	src/domains/files/files_view_c.c src/domains/files/files_view_data.c \
	src/domains/files/files_net.c \
	src/domains/files/files_list.c \
	src/domains/files/files_ops.c \
	src/domains/files/files_sheets.c \
	src/domains/files/files_name.c \
	src/domains/files/files_text.c \
	src/domains/files/files_text_draw.c \
	src/core/trash.c src/core/trash_age.c \
	src/domains/files/files_trash_ui.c \
	src/domains/files/files_xfer.c \
	src/domains/files/files_xfer_ops.c \
	src/domains/files/files_xfer_ui.c \
	src/domains/files/files_xfer_net.c \
	src/domains/files/files_netfs.c \
	src/domains/files/files_rnet.c \
	src/domains/files/files_rnet_disc.c \
	src/domains/files/files_rnet_draw.c \
	src/domains/files/files_rnet_form.c \
	src/domains/files/files_rnet_test.c \
	src/domains/files/files_rpics.c \
	src/domains/media/media_library.c \
	src/domains/media/video_player.c \
	src/domains/media/video_perf.c \
	src/domains/media/video_props.c \
	src/domains/media/video_info.c \
	src/domains/media/media_info.c \
	src/domains/media/media_info_draw.c \
	src/domains/media/video_tracks.c \
	src/domains/media/video_store.c \
	src/domains/media/media_vsheet.c \
	src/domains/media/media_vsheet_draw.c \
	src/domains/media/media_session.c \
	src/domains/media/media_music_lists.c \
	src/domains/media/media_playlists.c \
	src/domains/media/media_pl.c \
	src/domains/media/media_pl_draw.c \
	src/domains/media/media_queue.c \
	src/domains/media/media_video.c \
	src/domains/media/media_mixed.c src/domains/media/media_remote.c \
	src/domains/media/media_viz.c \
	src/domains/media/media_viz_fun.c \
	src/domains/media/media_sheets.c \
	src/domains/media/media_browse.c \
	src/domains/media/media_browse_files.c \
	src/domains/media/media_wall.c \
	src/domains/media/media_page.c \
	src/domains/media/media_vthumb.c \
	src/domains/media/media_browse_music.c \
	src/domains/media/media_screen.c \
	src/domains/media/media_art.c \
	src/domains/media/media_artwork.c \
	src/domains/media/media_artwork_load.c \
	src/domains/media/media_now.c src/domains/media/media_deck.c src/domains/media/media_pad.c src/domains/media/media_quick.c src/domains/media/media_card.c \
	src/domains/media/media_vctl.c src/domains/media/media_recent_art.c src/domains/media/video_thumb.c \
	src/domains/media/media_hud.c \
	src/domains/media/media_fs.c \
	src/domains/media/media_sheets_draw.c \
	src/domains/media/media_browse_draw.c \
	src/domains/media/media_browse_rows.c \
	src/domains/media/media_list.c \
	src/domains/media/media_dots_pic.c \
	src/domains/media/media_dots_lib.c \
	src/domains/media/media_dots_side.c \
	src/domains/media/media_dots_wall.c \
	src/domains/media/media_dots_bake.c \
	src/domains/media/media_dots_keys.c \
	src/domains/media/media_dots_play.c \
	src/domains/media/media_dots_list.c \
	src/domains/media/media_dots_sheet.c \
	src/domains/media/media_dots_pl.c \
	src/domains/media/media_dots_fs.c \
	src/domains/media/media_dots_viz.c \
	src/domains/media/media_dots_card.c \
	src/domains/games/games_systems.c \
	src/domains/games/games_bios.c \
	src/domains/games/games_md5.c \
	src/domains/games/games_state.c \
	src/domains/games/games_slots.c \
	src/domains/games/games_slots_dots.c \
	src/domains/games/games_prompt.c \
	src/domains/games/games_library.c \
	src/domains/games/games_rules.c \
	src/domains/games/games_gamelist.c \
	src/domains/games/games_cover.c \
	src/domains/games/games_cover_job.c \
	src/domains/games/games_hero.c \
	src/domains/games/games_open.c \
	src/domains/games/games_reel.c \
	src/domains/games/games_reel_dots.c \
	src/domains/games/games_home.c \
	src/domains/games/games_big.c \
	src/domains/games/games_dots.c \
	src/domains/games/games_dots_about.c \
	src/domains/games/games_dots_big.c \
	src/domains/games/games_dots_cover.c \
	src/domains/games/games_dots_menu.c \
	src/domains/games/games_dots_move.c \
	src/domains/games/games_dots_shelf.c \
	src/domains/games/games_dots_side.c \
	src/domains/games/games_dots_sum.c \
	src/domains/games/games_dots_wall.c \
	src/core/tilt.c src/domains/games/games_genre.c src/domains/games/games_pick.c \
	src/domains/games/games_suggest.c src/domains/games/games_suggest_move.c src/domains/games/games_suggest_card.c src/domains/games/games_suggest_dots.c \
	src/domains/games/games_switch.c \
	src/domains/games/games_shot.c \
	src/domains/games/retroarch_audio.c \
	src/domains/games/retroarch_tone.c src/domains/games/retroarch_stretch.c \
	src/domains/games/retroarch_drc.c \
	src/domains/games/retroarch_pace.c src/domains/games/retroarch_perf.c src/domains/games/retroarch_plan.c src/domains/games/retroarch_even.c src/domains/games/retroarch_pix.c src/domains/games/games_clock.c \
	src/domains/games/retroarch_input.c \
	src/domains/games/games_cover_port.c \
	src/domains/games/games_pico8.c src/domains/games/games_turbo.c src/domains/games/games_turbo_page.c src/domains/games/retroarch_turbo.c src/domains/games/retroarch_duo.c src/domains/games/retroarch_duo_art.c src/domains/games/games_ports.c src/domains/games/games_ports_page.c \
	src/domains/games/games_direct.c \
	src/domains/games/games_pm_install.c \
	src/domains/games/games_art.c \
	src/domains/games/art_details.c \
	src/domains/games/art_conf.c \
	src/domains/games/art_plan.c \
	src/domains/games/art_data.c src/domains/games/art_box.c \
	src/domains/games/games_code.c src/domains/games/covers_app.c src/domains/games/covers_model.c src/domains/games/covers_draw.c src/domains/games/covers_dots.c src/domains/games/covers_dots_sheet.c src/domains/games/covers_games.c \
	src/domains/games/covers_fix.c src/domains/games/covers_opts.c src/domains/games/covers_sheet.c \
	src/domains/games/art_fix.c \
	src/domains/games/art_fix_draw.c \
	src/domains/games/art_fix_big.c \
	src/domains/games/games_opts.c \
	src/domains/games/retroarch_fx.c \
	src/domains/games/retroarch_direct.c src/domains/games/retroarch_paint.c src/domains/games/retroarch_area.c src/domains/games/retroarch_lcd.c src/domains/games/retroarch_bezel.c src/domains/games/retroarch_view.c \
	src/domains/games/retroarch.c \
	src/domains/games/retroarch_disk.c src/domains/games/retroarch_hw.c src/domains/games/retroarch_show.c src/domains/games/retroarch_opt.c \
	src/domains/games/games_m3u.c \
	src/domains/games/games_archive.c \
	src/domains/games/games_browse.c src/domains/games/games_letters.c src/domains/games/games_fav.c src/domains/games/games_time.c \
	src/domains/games/games_days.c src/domains/games/games_marks.c src/domains/games/games_stats.c src/domains/games/games_dash.c src/domains/games/games_dash_draw.c src/domains/games/games_dash_dots.c src/domains/games/games_dash_achv.c src/domains/games/games_dash_sheet.c src/domains/games/games_thumbs.c src/domains/games/saves_scan.c src/domains/games/saves_app.c src/domains/games/saves_draw.c src/domains/games/saves_dots.c src/domains/games/saves_sheet.c src/domains/games/games_index.c \
	src/domains/games/games_view.c src/domains/games/games_saves.c src/domains/games/games_spot.c \
	src/domains/games/games_facts.c src/domains/games/games_cell.c src/domains/games/games_rows.c \
	src/domains/games/games_rail.c src/domains/games/games_wall_mod.c src/domains/games/games_about.c \
	src/domains/games/games_wall.c \
	src/domains/games/games_wall_big.c \
	src/domains/games/games_sysgrid.c \
	src/domains/games/games_look.c \
	src/domains/games/games_look_bake.c \
	src/domains/games/games_jump.c \
	src/domains/games/games_wall_detail.c \
	src/domains/games/games_bios_sheet.c \
	src/domains/games/games_bios_all.c \
	src/domains/games/games_sys_all.c src/domains/games/games_corever.c \
	src/domains/games/games_icons.c \
	src/domains/games/games_sysart.c \
	src/domains/games/games_refresh.c \
	src/domains/games/games_ui.c \
	src/domains/games/games_menu_sub.c \
	src/domains/games/games_core_opts.c \
	src/domains/games/games_pause.c \
	src/domains/games/games_pause_ui.c \
	src/domains/games/games_pause_list.c \
	src/domains/games/games_pause_nav.c \
	src/domains/games/games_pause_dots.c \
	src/domains/games/games_pause_card_dots.c \
	src/domains/games/games_apps_dots.c \
	src/domains/games/games_cheats.c \
	src/domains/games/games_cheats_draw.c \
	src/domains/games/games_cheats_dots.c \
	src/domains/games/games_cheats_pop.c \
	src/domains/games/games_cheats_pick.c \
	src/domains/games/cheat_form.c \
	src/domains/games/cheat_store.c \
	src/domains/games/cheat_store_io.c \
	src/domains/games/cheat_db.c \
	src/domains/games/cheat_psp_id.c \
	src/domains/games/cheat_sat_id.c \
	src/domains/games/games_hotkeys.c src/domains/games/games_rewind.c \
	src/domains/games/games_ff.c src/domains/games/games_mark_dots.c \
	src/domains/games/achv.c \
	src/domains/games/achv_req.c \
	src/domains/games/achv_keep.c \
	src/domains/games/achv_off.c \
	src/domains/games/achv_off_ask.c \
	src/domains/games/achv_off_list.c \
	src/domains/games/achv_off_tab.c \
	src/domains/games/achv_chd.c \
	src/domains/games/achv_hash.c \
	src/domains/games/achv_mem.c \
	src/domains/games/achv_data.c \
	src/domains/games/achv_card.c \
	src/domains/games/achv_pic.c \
	src/domains/games/achv_list.c \
	src/domains/games/achv_list_dots.c \
	src/domains/games/retroarch_chime.c \
	src/domains/games/games_fx_sys.c \
	src/domains/games/game_overlay_screen.c \
	src/domains/games/game_overlay_direct.c \
	src/domains/games/game_overlay_open.c \
	src/domains/ebook/ebook_screen.c \
	src/domains/ebook/ebook_meta.c \
	src/domains/ebook/ebook_shelf.c \
	src/domains/ebook/ebook_view.c \
	src/domains/ebook/ebook_wall.c \
	src/domains/ebook/ebook_now.c \
	src/domains/ebook/ebook_about.c \
	src/domains/ebook/ebook_dots.c src/domains/ebook/ebook_dots_about.c src/domains/ebook/ebook_dots_read.c src/domains/ebook/ebook_dots_menu.c \
	src/domains/ebook/ebook_read.c \
	src/domains/ebook/ebook_menu.c \
	src/domains/ebook/ebook_doc.c \
	src/domains/ebook/ebook_layout.c \
	src/domains/ebook/ebook_html.c \
	src/domains/ebook/ebook_epub.c \
	src/domains/ebook/ebook_toc.c \
	src/domains/ebook/ebook_turn.c \
	src/domains/ebook/ebook_xml.c \
	src/domains/ebook/ebook_zip.c \
	src/domains/ebook/ebook_store.c \
	src/domains/ebook/ebook_cover.c \
	src/domains/ebook/ebook_img.c \
	src/domains/ebook/ebook_arc.c \
	src/domains/ebook/ebook_pdf.c \
	src/domains/ebook/ebook_pages.c \
	src/domains/ebook/ebook_pgview.c \
	src/domains/ebook/ebook_strip.c \
	src/domains/ebook/ebook_stripdraw.c \
	src/domains/ebook/ebook_stripview.c \
	src/domains/ebook/ebook_marks.c \
	src/domains/ebook/ebook_find.c \
	src/domains/ebook/ebook_menu_list.c \
	src/domains/ebook/ebook_menu_toc.c \
	src/domains/photos/photos_screen.c \
	src/domains/photos/photos_grid.c src/domains/photos/photos_sheet.c src/domains/photos/photos_trash.c \
	src/domains/photos/photos_dots.c src/domains/photos/photos_dots_view.c \
	src/domains/photos/photos_viewer.c \
	src/domains/photos/photos_vdraw.c \
	src/domains/photos/photos_pump.c \
	src/domains/photos/photos_worker.c \
	src/domains/photos/photos_decode.c \
	src/domains/photos/photos_cache.c \
	src/domains/search/search_screen.c \
	src/domains/search/search_view.c src/domains/search/search_dots.c \
	src/domains/search/search_open.c \
	src/domains/search/search_job.c \
	src/domains/search/search_index.c \
	src/domains/search/search_src.c \
	src/domains/search/search_meta.c \
	src/domains/search/search_discs.c \
	src/domains/settings/settings_net.c \
	src/domains/settings/settings_net_api.c \
	src/domains/settings/settings_net_fake.c \
	src/domains/settings/settings_wifi.c \
	src/domains/settings/settings_wifi_draw.c \
	src/domains/settings/settings_wifi_sheet.c \
	src/domains/settings/settings_osk.c \
	src/domains/settings/settings_bt.c \
	src/domains/settings/settings_ssh.c \
	src/domains/settings/settings_usb.c \
	src/domains/settings/settings_usb_view.c \
	src/domains/settings/settings_screen.c \
	src/domains/settings/settings_data.c \
	src/domains/settings/settings_view.c \
	src/domains/settings/settings_view_con.c \
	src/domains/settings/settings_dots.c \
	src/domains/settings/settings_view_grid.c \
	src/domains/settings/settings_prefs.c \
	src/domains/settings/settings_time.c \
	src/domains/settings/settings_time_edit.c \
	src/domains/settings/ctrl_conf.c \
	src/domains/settings/settings_ctrl.c \
	src/domains/settings/settings_check.c \
	src/domains/settings/settings_check_judge.c \
	src/domains/settings/settings_check_draw.c \
	src/domains/settings/settings_check_dots.c \
	src/domains/settings/settings_check_pics.c \
	src/domains/settings/settings_check_text.c \
	src/domains/settings/settings_sticks.c \
	src/domains/settings/settings_remap.c \
	src/domains/settings/settings_hotkeys.c \
	src/domains/settings/settings_lights.c \
	src/domains/settings/settings_wall.c \
	src/domains/settings/settings_wall_draw.c \
	src/domains/settings/settings_side.c \
	src/domains/settings/settings_sys.c \
	src/domains/settings/settings_job.c \
	src/domains/settings/settings_update.c \
	src/domains/settings/settings_update_draw.c \
	src/domains/settings/settings_update_auto.c \
	src/domains/settings/settings_update_fake.c \
	src/domains/settings/settings_storage.c \
	src/domains/settings/settings_backup.c \
	src/domains/settings/settings_reset.c \
	src/domains/settings/settings_history.c \
	src/domains/settings/settings_about.c src/domains/settings/settings_achv.c src/domains/settings/settings_kofi.c \
	src/domains/settings/settings_setup.c \
	src/domains/settings/settings_setup_draw.c src/domains/settings/settings_setup_dots.c src/domains/settings/settings_setup_look.c \
	src/core/set_index.c \
	src/domains/settings/settings_rows.c \
	src/domains/settings/settings_choice.c \
	src/domains/settings/settings_find.c \
	$(PLAT_SRCS) \
	$(MUSICD_DIR)/music_client.c \
	$(MUSICD_DIR)/viz_shm.c \
	$(MUSICD_DIR)/folder_scan.c \
	$(MUSICD_DIR)/music_tags.c \
	$(MUSICD_DIR)/music_tags_xiph.c

TARGET = pocketos-ui

# One object per source (build/obj, gitignored): `make -jN` compiles in parallel
# and ccache (Buildroot) reuses every unchanged file. A single gcc call over all
# sources was serial and uncacheable (~4 min for any one-line change).
APP_SRCS = $(filter src/%,$(SRCS))
EXT_SRCS = $(filter-out src/%,$(SRCS))
# The library of retroachievements.org, as it comes (vendor/rcheevos): not our code, so its
# warnings are off, but never the two errors above: its strdup() needs gnu11, else its pointers are cut in half.
RC_SRCS  = $(wildcard vendor/rcheevos/src/*.c vendor/rcheevos/src/*/*.c)
RC_FLAGS = -std=gnu11 -Wno-all -Wno-extra -DRC_DISABLE_LUA -DRC_CLIENT_SUPPORTS_HASH -Ivendor/rcheevos/include -Ivendor/rcheevos/src -Ivendor/rcheevos/libretro
# Packed discs (.chd): libchdr and what it needs, as PCSX ReARMed has them (vendor/libchdr).
CHD_SRCS  = $(wildcard vendor/libchdr/src/*.c) vendor/libchdr/deps/lzma-26.02/src/LzmaDec.c vendor/libchdr/deps/zstd-1.5.7/zstddeclib.c
CHD_FLAGS = -std=gnu11 -Wno-all -Wno-extra -DCHDR_SYSTEM_ZLIB -Ivendor/libchdr/include -Ivendor/libchdr/deps/lzma-26.02/include
OBJS     = $(RC_SRCS:%.c=$(OBJDIR)/%.o) $(CHD_SRCS:%.c=$(OBJDIR)/%.o) $(APP_SRCS:%.c=$(OBJDIR)/%.o) $(addprefix $(OBJDIR)/ext/,$(notdir $(EXT_SRCS:.c=.o)))

.PHONY: all clean

all: $(TARGET)

$(TARGET): $(OBJS)
	$(CC) $(CFLAGS) -o $@ $(OBJS) $(LDFLAGS)

# The full libretro.h is for this one alone (it clashes with retroarch_abi.h).
$(OBJDIR)/src/domains/games/achv_mem.o: override CFLAGS += -isystem vendor/rcheevos/libretro

$(OBJDIR)/vendor/rcheevos/%.o: vendor/rcheevos/%.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) $(RC_FLAGS) -MMD -MP -c $< -o $@

$(OBJDIR)/vendor/libchdr/%.o: vendor/libchdr/%.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) $(CHD_FLAGS) -MMD -MP -c $< -o $@

$(OBJDIR)/%.o: %.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -MMD -MP -c $< -o $@

$(OBJDIR)/ext/%.o: $(MUSICD_DIR)/%.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -MMD -MP -c $< -o $@

$(OBJS): | $(DEVICE_H)   # the .d files know who really uses it

-include $(OBJS:.o=.d)

clean:
	rm -rf $(OBJDIR) $(TARGET)
