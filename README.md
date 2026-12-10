# SMI_Projet — cross-platform game (PC)

One C game codebase:

- **PC (Linux)** — SDL2 window with keyboard input, built with gcc.

The STM32 target was removed for now (it lives in git history); the repo still
contains the CubeMX firmware skeleton (`Core/`, `Drivers/`, ...) that `just build`
compiles.

The game currently included is **Bomber**: drop bombs, blow up soft blocks and avoid getting burned. It exists to prove the structure works end to end — replace it with your own game inside `game/`.

## Architecture

```
┌─────────────────────────────────────────────┐
│  game/                (portable, pure C)    │
│                                             │
│  game_api.h     contract: game_init/        │
│                 update/render + Input type  │
│  bomber.c       logic (grid, bombs, ...)    │
│  bomber_draw.c  state -> framebuffer        │
│  framebuffer.c  RGB565 draw primitives      │
│  font5x7.c      tiny bitmap font            │
└──────────────┬──────────────────────────────┘
               │platform.h
               ▼
┌────────────────────────┐
│ platform/pc/  (SDL2)   │
│ main.c    SDL window,  │
│           keyboard,    │
│           60 fps pace  │
├────────────────────────┤
│ platform/app.c  shared │
│ game loop (fixed 60 Hz │
│ logic + render)        │
└────────────────────────┘
```

**The one rule that makes this work:** everything in `game/` is pure C —
no `SDL.h`, no HAL, no FreeRTOS includes. The game only ever sees:

- `Input` — which abstract buttons (`BTN_UP`... `BTN_START`) each player holds or presses,
- `Framebuffer` — an RGB565 pixel buffer to draw into,
- a fixed tick rate (`GAME_TICK_HZ = 60`).

Each platform implements the six `plat_*` functions in `platform/platform.h`;
`platform/app.c` is the shared main loop (accumulate time, run logic ticks at
60 Hz, render, present, yield).

Data flow of one frame:

```
OS/hardware event  ->  plat_poll_input()  ->  Input bitfield
                          │
             60x per second: game_update(&in)      (logic, identical everywhere)
                          │
                          └─> game_render(fb)       (draws pixels)
                                └─> plat_present(fb)  (SDL texture update)
```

## Building and running

| Command          | What it does                              |
|------------------|-------------------------------------------|
| `just pc-run`    | Build + run the SDL2 window on the PC     |
| `just pc-build`  | Build only (uses a nix shell for SDL2)    |
| `just test`      | Headless game-core tests (no SDL, no HW)  |
| `just build`     | Build the CubeMX firmware (no game task)  |
| `just`           | Build + flash the board (OpenOCD)         |
| `just monitor`   | Serial console (USART1 via ST-LINK)       |
| `just debug`     | Flash + GDB attach                        |

PC controls:

- In the menu, **W/S** selects one or two players and **Enter** starts.
- Player 1: **WASD** moves and **E** drops a bomb.
- Player 2: **arrow keys** move and **right Shift** drops a bomb.
- **Enter** returns to the menu after a game; **Esc** quits.

Two-player games are local versus matches on one PC. Each player has three lives;
bombs can damage either player. The last player with lives remaining wins, or the
match is a draw if both lose their last life at the same time.

## Files

```
game/                     portable game — replace/extend this with your game
  game_api.h              the platform <-> game contract (Input, tick rate)
  bomber.h / bomber.c     game logic (state machine, grid, bombs, enemies)
  bomber_draw.c           renderer
  framebuffer.h / .c      RGB565 framebuffer + primitives
  font5x7.h / .c          bitmap font
platform/
  platform.h              the six plat_* functions each target implements
  app.c                   shared game loop (fixed timestep)
  pc/main.c               SDL2 backend
  pc/Makefile, shell.nix  PC build (+ nix env for SDL2)
platform/test/test_game.c headless logic tests
```

## Connections Note

### Ethernet:
| Ethernet/SPI adpator pin | STM32 dev kit pin | Wire Color |
| ------------------------ | ----------------- | ---------- |
| INT                      | PD4 (GPIO)        | GREEN      |
| RST                      | PD5 (GPIO)        | BROWN      |
| SCK                      | PE2 (SPI4_SCK)    | YELLOW     |
| MI                       | PE5 (SPI4_MISO)   | RED        |
| MO                       | PE6 (SPI4_MOSI)   | ORANGE     |
| CS                       | PE4 (GPIO)        | PURPLE     |
| V (all)                  | 3V                | WHITE      |
| G (all)                  | GND               | BLACK      |

## Upgrade paths (kept out for now, on purpose)

- **No tearing**: allocate a second buffer, draw there, and copy/swap at
  vsync — the game code does not change, only `plat_present()`.
- **Audio**: add an `plat_audio_*` function pair to `platform.h` and implement
  per target (PC: SDL audio).
- **Bigger game**: `game/` is yours — the state machine pattern in
  `bomber.c` (`ST_MENU/ST_PLAY/...`) and the tile grid are ready to grow.
