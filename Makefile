# One build command, as the brief asks.
#   make        -> the game
#   make sim    -> the headless simulation harness (spec 12)
#   make all

CXX      ?= g++
CXXFLAGS ?= -std=c++17 -O2 -Wall -Wextra
RAYLIB   ?= -lraylib -lGL -lm -lpthread -ldl -lrt -lX11

CORE   := src/core/engine.cpp src/core/content.cpp src/core/save.cpp
UI     := src/ui/app.cpp src/ui/cellgrid.cpp
SIMSRC := sim/main.cpp

all: codam codam-sim

codam: $(CORE) $(UI)
	$(CXX) $(CXXFLAGS) -o $@ $^ $(RAYLIB)

codam-sim: $(CORE) $(SIMSRC)
	$(CXX) $(CXXFLAGS) -o $@ $^

sim: codam-sim

clean:
	rm -f codam codam-sim

.PHONY: all sim clean
