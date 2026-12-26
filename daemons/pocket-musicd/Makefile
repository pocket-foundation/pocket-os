CC ?= gcc
CFLAGS ?= -O2 -Wall -Wextra -std=c11
PKG_CONFIG ?= pkg-config
# FFmpeg decodes what miniaudio cannot (Opus, AAC / ALAC, Ogg Vorbis: ffdec.h);
# the image builds it for mpv anyway.
FF_PKGS    = libavformat libavcodec libavutil
FF_CFLAGS := $(shell $(PKG_CONFIG) --cflags $(FF_PKGS))
override LDFLAGS += $(shell $(PKG_CONFIG) --libs $(FF_PKGS)) -lpthread -lm -ldl

# macOS desktop preview: vendored miniaudio uses CoreAudio names Apple
# deprecated in macOS 12; the warning is not ours to fix (engine object only).
ifeq ($(shell uname -s),Darwin)
ENGINE_CFLAGS = -Wno-deprecated-declarations
endif

TARGET = pocket-musicd

.PHONY: all clean

all: $(TARGET)

# Keep the shared warning contract (-Wall -Wextra -Werror via CFLAGS) on the
# vendored engine wrapper too; it was previously compiled with a bare -O2.
audio_engine.o: audio_engine.c audio_engine.h player.h remote_out.h eq.h viz_tap.h miniaudio.h
	$(CC) $(CFLAGS) $(ENGINE_CFLAGS) -c -o $@ audio_engine.c

ffdec.o: ffdec.c ffdec.h miniaudio.h
	$(CC) $(CFLAGS) $(FF_CFLAGS) -c -o $@ ffdec.c

SRCS = main.c music_info.c music_client.c folder_scan.c music_lists.c music_playlists.c eq.c music_tags.c music_tags_xiph.c tag_cache.c player.c viz_tap.c viz_shm.c remote_out.c

$(TARGET): $(SRCS) music_info.h folder_scan.h music_lists.h music_playlists.h eq.h music_client.h music_tags.h music_tags_priv.h tag_cache.h player.h viz_tap.h viz_shm.h remote_out.h audio_engine.h audio_engine.o ffdec.h ffdec.o
	$(CC) $(CFLAGS) -o $@ $(SRCS) audio_engine.o ffdec.o $(LDFLAGS)

clean:
	rm -f $(TARGET) *.o
