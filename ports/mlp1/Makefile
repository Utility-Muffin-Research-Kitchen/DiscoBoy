# Disco Boy cross-build. Runs inside the mlp1-toolchain or xylem-toolchain
# container with DiscoBoy and Catastrophe mounted under /workspace.
TC            := $(or $(TOOLCHAIN_DIR),/opt/mlp1-toolchain)
CC            := $(TC)/bin/aarch64-buildroot-linux-gnu-gcc
SYSROOT       := $(TC)/aarch64-buildroot-linux-gnu/sysroot
DISCOBOY      ?= /workspace/DiscoBoy
CATA          ?= /workspace/Catastrophe
CJSON         ?= /workspace/Jawaka/third_party/cjson
SRC           := $(DISCOBOY)/cmd/discoboy
OBJDIR        ?= $(DISCOBOY)/ports/mlp1/build
COMMON_OBJDIR ?= $(OBJDIR)
OUT           ?= $(DISCOBOY)/ports/mlp1/pak/bin/discoboy
PLATFORM_DEFINE     ?= -DPLATFORM_MLP1
COMMON_BOARD_DEFINE ?= $(PLATFORM_DEFINE)
EXTRA_CFLAGS        ?=

INCLUDES := -I$(SRC) -I$(DISCOBOY)/third_party -I$(CATA)/include -I$(CJSON) \
            -I$(SYSROOT)/usr/include -I$(SYSROOT)/usr/include/SDL2
COMMON        := -O2 $(PLATFORM_DEFINE) $(EXTRA_CFLAGS) $(INCLUDES)
COMMON_SHARED := -O2 $(COMMON_BOARD_DEFINE) $(EXTRA_CFLAGS) $(INCLUDES)
APP_CFLAGS           := -std=gnu11 -Wall -Wextra -Wno-unused-parameter $(COMMON)
COMMON_APP_CFLAGS    := -std=gnu11 -Wall -Wextra -Wno-unused-parameter $(COMMON_SHARED)
VENDOR_CFLAGS        := -std=gnu11 -w $(COMMON_SHARED)   # dr_*, stb_vorbis, cJSON: third-party, silence noise

# FFmpeg fallback decoder (disco_ff.c): vendored 4.4 headers, linked against tiny
# SONAME stub libs (third_party/ffmpeg/stub). At runtime the binary loads the
# FFmpeg 4.4 the pak ships in lib/ (scripts/build-mlp1-ffmpeg.sh), found through
# RUNPATH $ORIGIN/../lib: LoongOS 1.3 has FFmpeg 4.4 in /usr/lib, 1.4 has 6.1.
FF_INC   := -I$(DISCOBOY)/third_party/ffmpeg/include
FF_LIBS  := -L$(DISCOBOY)/third_party/ffmpeg/stub \
            -l:libavformat.so.58 -l:libavcodec.so.58 -l:libavutil.so.56 -l:libswresample.so.3 \
            -Wl,-rpath,'$$ORIGIN/../lib' -Wl,--enable-new-dtags

# Audio output is libasound (ALSA) direct, so it can target the `bluealsa` pcm for
# Bluetooth on stock MLP1 or ALSA `default` (PulseAudio) on Xylem. SDL is linked for the UI.
LDFLAGS  := -L$(SYSROOT)/usr/lib -lSDL2 -lSDL2_ttf -lSDL2_image -lasound -lm -lpthread $(FF_LIBS)

# Each decoder's IMPLEMENTATION lives in its own TU (compiled -w); disco_audio.c
# includes only the declaration side of each header (stb_vorbis via HEADER_ONLY).
# Only main.c depends on the board define; all other objects can be shared via COMMON_OBJDIR.
OBJ := $(OBJDIR)/main.o $(COMMON_OBJDIR)/disco_audio.o $(COMMON_OBJDIR)/disco_ff.o \
       $(COMMON_OBJDIR)/disco_inhibit.o $(COMMON_OBJDIR)/disco_meta.o \
       $(COMMON_OBJDIR)/disco_status.o \
       $(COMMON_OBJDIR)/disco_sources.o $(COMMON_OBJDIR)/dr_wav_impl.o \
       $(COMMON_OBJDIR)/dr_mp3_impl.o $(COMMON_OBJDIR)/dr_flac_impl.o \
       $(COMMON_OBJDIR)/stb_vorbis.o $(COMMON_OBJDIR)/cJSON.o

.PHONY: all clean
all: $(OUT)

$(OUT): $(OBJ)
	mkdir -p $(dir $(OUT))
	$(CC) -o $(OUT) $(OBJ) $(LDFLAGS)

$(OBJDIR)/main.o: $(SRC)/main.c | $(OBJDIR)
	$(CC) $(APP_CFLAGS) -c -o $@ $<
$(COMMON_OBJDIR)/disco_audio.o: $(SRC)/disco_audio.c | $(COMMON_OBJDIR)
	$(CC) $(COMMON_APP_CFLAGS) -c -o $@ $<
$(COMMON_OBJDIR)/disco_ff.o: $(SRC)/disco_ff.c | $(COMMON_OBJDIR)
	$(CC) $(COMMON_APP_CFLAGS) $(FF_INC) -c -o $@ $<
$(COMMON_OBJDIR)/disco_inhibit.o: $(SRC)/disco_inhibit.c | $(COMMON_OBJDIR)
	$(CC) $(COMMON_APP_CFLAGS) -c -o $@ $<
$(COMMON_OBJDIR)/disco_meta.o: $(SRC)/disco_meta.c | $(COMMON_OBJDIR)
	$(CC) $(COMMON_APP_CFLAGS) -c -o $@ $<
$(COMMON_OBJDIR)/disco_status.o: $(SRC)/disco_status.c | $(COMMON_OBJDIR)
	$(CC) $(COMMON_APP_CFLAGS) -c -o $@ $<
$(COMMON_OBJDIR)/disco_sources.o: $(SRC)/disco_sources.c | $(COMMON_OBJDIR)
	$(CC) $(COMMON_APP_CFLAGS) -c -o $@ $<
$(COMMON_OBJDIR)/dr_wav_impl.o: $(SRC)/dr_wav_impl.c | $(COMMON_OBJDIR)
	$(CC) $(VENDOR_CFLAGS) -c -o $@ $<
$(COMMON_OBJDIR)/dr_mp3_impl.o: $(SRC)/dr_mp3_impl.c | $(COMMON_OBJDIR)
	$(CC) $(VENDOR_CFLAGS) -c -o $@ $<
$(COMMON_OBJDIR)/dr_flac_impl.o: $(SRC)/dr_flac_impl.c | $(COMMON_OBJDIR)
	$(CC) $(VENDOR_CFLAGS) -c -o $@ $<
$(COMMON_OBJDIR)/stb_vorbis.o: $(DISCOBOY)/third_party/stb_vorbis.c | $(COMMON_OBJDIR)
	$(CC) $(VENDOR_CFLAGS) -c -o $@ $<
$(COMMON_OBJDIR)/cJSON.o: $(CJSON)/cJSON.c | $(COMMON_OBJDIR)
	$(CC) $(VENDOR_CFLAGS) -c -o $@ $<

$(OBJDIR):
	mkdir -p $(OBJDIR)

ifneq ($(COMMON_OBJDIR),$(OBJDIR))
$(COMMON_OBJDIR):
	mkdir -p $(COMMON_OBJDIR)
endif

clean:
	rm -rf $(OBJDIR) $(OUT)
