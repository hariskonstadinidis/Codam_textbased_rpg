# One build command, as the brief asks.
#   make        -> the game
#   make sim    -> the headless simulation harness (spec 12)
#   make web    -> a single self-contained HTML page you can open in a browser
#   make all

CXX      ?= g++
CXXFLAGS ?= -std=c++17 -O2 -Wall -Wextra
RAYLIB   ?= -lraylib -lGL -lm -lpthread -ldl -lrt -lX11

CORE   := src/core/engine.cpp src/core/engine_combat.cpp src/core/combat.cpp src/core/daily.cpp src/core/content.cpp src/core/save.cpp
UI     := src/ui/app.cpp src/ui/cellgrid.cpp
SIMSRC := sim/main.cpp
# Every header: editing tunables.h must rebuild everything that includes it.
HDRS   := $(wildcard src/*/*.h sim/*.h)

all: codam codam-sim

codam: $(CORE) $(UI) $(HDRS)
	$(CXX) $(CXXFLAGS) -o $@ $(filter %.cpp,$^) $(RAYLIB)

codam-sim: $(CORE) $(SIMSRC) $(HDRS)
	$(CXX) $(CXXFLAGS) -pthread -o $@ $(filter %.cpp,$^)

sim: codam-sim

# --- Web build ---------------------------------------------------------------
# Needs emscripten >= 3.1.7x (the GLFW port shipped with older ones is missing
# symbols raylib 5.5 needs, and the link fails at runtime rather than at build
# time) plus a copy of raylib compiled for web:
#
#   git clone --depth 1 -b 5.5 https://github.com/raysan5/raylib
#   cd raylib/src && emmake make PLATFORM=PLATFORM_WEB
#   make web RAYLIB_WEB_SRC=/path/to/raylib/src
#
# The font and the sounds are embedded, so build/web/codam.html is fully self-contained: open it
# straight from disk or drop it on any static host.
RAYLIB_WEB_SRC ?= ../raylib/src
EMFLAGS := -sUSE_GLFW=3 -sASYNCIFY -sALLOW_MEMORY_GROWTH=1 \
           -sINITIAL_MEMORY=67108864 -sSINGLE_FILE=1

web: build/web/codam.html
# The same game with the new combat, as a page of its own.
web-new: build/web-new/codam.html
build/web-new/codam.js: WEBDEF := -DCODAM_NEW_COMBAT

build/web/codam.js build/web-new/codam.js: $(CORE) $(UI) $(HDRS) assets/JetBrainsMono-Medium.ttf assets/JetBrainsMono-Bold.ttf assets/sounds.wav Makefile
	@mkdir -p $(@D)
	emcc -std=c++17 -O2 -DPLATFORM_WEB $(WEBDEF) $(filter %.cpp,$^) \
	  -I$(RAYLIB_WEB_SRC) -L$(RAYLIB_WEB_SRC) -lraylib $(EMFLAGS) \
	  --embed-file assets/JetBrainsMono-Medium.ttf@font.ttf \
	  --embed-file assets/JetBrainsMono-Bold.ttf@bold.ttf \
	  --embed-file assets/sounds.wav@sounds.wav -o $@

build/%/codam.html: build/%/codam.js web/shell.html tools/bundle_web.py $(wildcard assets/machine*)
	python3 tools/bundle_web.py web/shell.html $< $@
	$(if $(findstring web-new,$@),sed -i 's|<title>.*</title>|<title>Codam Milestone 1: new combat</title>|' $@)
	@echo "open $@ in a browser"

# The two playable pages kept in git: run this after changing the game.
pages: web web-new
	@mkdir -p play
	cp build/web/codam.html play/codam-today.html
	cp build/web-new/codam.html play/codam-new-combat.html

clean:
	rm -f codam codam-sim
	rm -rf build

# The picture of the machine, only when tools/machine.py changes; see its header.
BLENDER_PYTHON ?= python3
machine:
	$(BLENDER_PYTHON) tools/machine.py assets/machine.webp

.PHONY: all sim web web-new pages machine clean
