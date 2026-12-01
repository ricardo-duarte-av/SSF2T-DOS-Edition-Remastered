# Builds ssf2t.exe (32-bit Windows). Needs a MinGW-w64 i686 compiler:
#   Linux:   apt install gcc-mingw-w64-i686   then   make
#   Windows: MSYS2 "MINGW32" shell, pacman -S mingw-w64-i686-gcc make   then   make CC=gcc
CC      ?= i686-w64-mingw32-gcc
WINDRES ?= $(patsubst %gcc,%windres,$(CC))
CFLAGS  ?= -O2 -Wall -Wno-unused-function
LIBS     = -lwinmm -lgdi32 -luser32 -lole32 -lshell32 -lcomdlg32
LZMA     = $(wildcard third_party/lzma/*.c)
SRC      = src/loader.c src/unpack7z.c third_party/blast.c third_party/stb_vorbis.c third_party/puff.c $(LZMA)
HDR      = $(wildcard src/*.h) $(wildcard third_party/*.h) $(wildcard third_party/lzma/*.h)

ifeq ($(CC),cc)
CC = i686-w64-mingw32-gcc
WINDRES = i686-w64-mingw32-windres
endif

all: ssf2t.exe

ssf2t.exe: $(SRC) $(HDR) res/ssf2t.res.o
	$(CC) $(CFLAGS) -o $@ $(SRC) res/ssf2t.res.o $(LIBS) -static-libgcc

res/ssf2t.res.o: res/ssf2t.rc res/ssf2t.ico
	$(WINDRES) -i res/ssf2t.rc -o $@

dist: ssf2t.exe
	rm -rf dist && mkdir -p dist/ssf2t/artwork
	cp ssf2t.exe dist/ssf2t/
	cp artwork/example_cabinet.png dist/ssf2t/artwork/
	cp README.md README.it.md LICENSE THIRD_PARTY.md CHANGELOG.md dist/ssf2t/
	cd dist && zip -r ssf2t.zip ssf2t

clean:
	rm -rf ssf2t.exe dist res/ssf2t.res.o

.PHONY: all dist clean

# ------------------------------------------------------------------------------------------------------------
# Native Linux build (no Wine): two programs, see docs/LINUX.md
#   build/ssf2t-core  32-bit, static: runs the game (needs gcc-multilib)
#   build/ssf2t       64-bit window, SDL3 + OpenGL (SDL3 is downloaded and built static on the first run: needs
#                     cmake and the X11 / Wayland / audio development headers listed in docs/LINUX.md)
#   make linux        both programs, runnable from build/
#   make appimage     build/SSF2T-x86_64.AppImage
LCC      ?= gcc
# the hardening Ubuntu's gcc turns on by default (the CI builds there), so local builds behave the same
LFLAGS   ?= -O2 -Wall -Wno-unused-function -Wno-format-truncation -Wno-discarded-qualifiers \
            -U_FORTIFY_SOURCE -D_FORTIFY_SOURCE=2 -fstack-protector-strong
SDL3_VER  = 3.2.26
SDL3_SHA  = dad488474a51a0b01d547cd2834893d6299328d2e30f479a3564088b5476bae2
SDL3      = build/sdl3
FE_SRC    = src/frontend_sdl.c src/unpack7z.c third_party/blast.c third_party/stb_vorbis.c third_party/puff.c $(LZMA)
APPIMAGETOOL ?= build/appimagetool-x86_64.AppImage
APPDIR    = build/AppDir
# DejaVu Sans for the move list panels (Debian/Ubuntu: fonts-dejavu-core), shipped in the AppImage
DEJAVU    ?= /usr/share/fonts/truetype/dejavu
DEJAVU_LICENSE ?= /usr/share/doc/fonts-dejavu-core/copyright

linux: build/ssf2t-core build/ssf2t

build/ssf2t-core: src/core_linux.c $(HDR)
	@mkdir -p build
	$(LCC) -m32 $(LFLAGS) -D_FILE_OFFSET_BITS=64 -static -o $@ src/core_linux.c -lpthread

build/ssf2t: $(FE_SRC) $(HDR) $(SDL3)/lib/libSDL3.a
	$(LCC) $(LFLAGS) -I$(SDL3)/include -o $@ $(FE_SRC) $(SDL3)/lib/libSDL3.a -lm -lpthread -ldl

$(SDL3)/lib/libSDL3.a:
	@mkdir -p build
	cd build && [ -f SDL3-$(SDL3_VER).tar.gz ] || curl -fsSL -o SDL3-$(SDL3_VER).tar.gz \
		https://github.com/libsdl-org/SDL/releases/download/release-$(SDL3_VER)/SDL3-$(SDL3_VER).tar.gz
	cd build && echo "$(SDL3_SHA)  SDL3-$(SDL3_VER).tar.gz" | sha256sum -c - && tar xzf SDL3-$(SDL3_VER).tar.gz
	cmake -S build/SDL3-$(SDL3_VER) -B build/sdl3-build -DCMAKE_BUILD_TYPE=Release -DSDL_SHARED=OFF -DSDL_STATIC=ON \
		-DSDL_TESTS=OFF -DSDL_EXAMPLES=OFF -DCMAKE_POSITION_INDEPENDENT_CODE=ON -DCMAKE_INSTALL_PREFIX=$(CURDIR)/$(SDL3)
	cmake --build build/sdl3-build -j$$(nproc)
	cmake --install build/sdl3-build

$(APPIMAGETOOL):
	@mkdir -p build
	curl -fsSL -o $@ https://github.com/AppImage/appimagetool/releases/download/continuous/appimagetool-x86_64.AppImage
	chmod +x $@

appimage: linux $(APPIMAGETOOL)
	mkdir -p $(APPDIR)/usr/bin $(APPDIR)/usr/share/ssf2t/artwork $(APPDIR)/usr/share/applications \
		$(APPDIR)/usr/share/icons/hicolor/256x256/apps
	cp -f build/ssf2t build/ssf2t-core $(APPDIR)/usr/bin/ && strip $(APPDIR)/usr/bin/ssf2t $(APPDIR)/usr/bin/ssf2t-core
	cp -f artwork/example_cabinet.png artwork/example_panels.png $(APPDIR)/usr/share/ssf2t/artwork/
	mkdir -p $(APPDIR)/usr/share/ssf2t/fonts
	cp -f $(DEJAVU)/DejaVuSans.ttf $(DEJAVU)/DejaVuSans-Bold.ttf $(APPDIR)/usr/share/ssf2t/fonts/
	cp -f $(DEJAVU_LICENSE) $(APPDIR)/usr/share/ssf2t/fonts/DejaVu-LICENSE
	cp -f README.md README.it.md LICENSE THIRD_PARTY.md CHANGELOG.md $(APPDIR)/usr/share/ssf2t/
	cp -f res/ssf2t.desktop $(APPDIR)/ && cp -f res/ssf2t.desktop $(APPDIR)/usr/share/applications/
	cp -f res/ssf2t.png $(APPDIR)/ && cp -f res/ssf2t.png $(APPDIR)/usr/share/icons/hicolor/256x256/apps/
	ln -sfn ssf2t.png $(APPDIR)/.DirIcon && ln -sfn usr/bin/ssf2t $(APPDIR)/AppRun
	ARCH=x86_64 APPIMAGE_EXTRACT_AND_RUN=1 $(APPIMAGETOOL) --no-appstream $(APPDIR) build/SSF2T-x86_64.AppImage

.PHONY: linux appimage
