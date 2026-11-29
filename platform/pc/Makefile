# PC (SDL2) build of the portable game.
# Normally you don't call make directly: `just pc-build` / `just pc-run`
# wrap this in a nix shell that provides the SDL2 dev files.

CC       ?= cc
CFLAGS   ?= -O2 -Wall -Wextra -std=c11
SDL2     := $(shell pkg-config --cflags --libs sdl2) -lm
INCLUDES := -I.. -I../../game

# portable loop + game core + SDL2 backend
SRC := main.c \
       ../app.c \
       ../../game/framebuffer.c \
       ../../game/font5x7.c \
       ../../game/bomber.c \
       ../../game/bomber_draw.c

BIN := bomber

$(BIN): $(SRC) $(wildcard ../../*.h)
	$(CC) $(CFLAGS) $(INCLUDES) -o $@ $(SRC) $(SDL2)

.PHONY: clean
clean:
	rm -f $(BIN)
