# SMI_Projet — cross-platform game (STM32F429I-DISC1 + PC)

One C game codebase, two targets:

- **STM32F429I-DISC1** — 240x320 LCD (LTDC + SDRAM framebuffer), FreeRTOS task, built with the ARM toolchain and flashed with OpenOCD.
- **PC (Linux)** — SDL2 window with keyboard input, built with gcc.

The game currently included is **Bomber**: drop bombs, blow up soft blocks, find the hidden exit, avoid the red walkers. It exists to prove the structure works end to end — replace it with your own game inside `game/`.

## Architecture

```
┌─────────────────────────────────────────────┐
│  game/                (portable, pure C)    │
│                                             │
│  game_api.h     contract: game_init/         │
│                 update/render + Input type  │
│  bomber.c       logic (grid, bombs, ...)    │
│  bomber_draw.c  state -> framebuffer        │
│  framebuffer.c  RGB565 draw primitives      │
│  font5x7.c      tiny bitmap font            │
└──────────────┬──────────────────┬───────────┘
               │                  │
      game_api.h│                  │platform.h
               ▼                  ▼
┌────────────────────────┐ ┌─────────────────────────────────┐
│ platform/pc/  (SDL2)   │ │ platform/stm32/  (FreeRTOS+HAL) │
│ main.c    SDL window,  │ │ platform_stm32.c  fb=SDRAM      │
│           keyboard,    │ │ ili9341.c  panel -> RGB mode    │
│           60 fps pace  │ │ input_stm32.c  input seam (TBD) │
├────────────────────────┤ │ game_task.c   FreeRTOS task     │
│ platform/app.c  shared │ ├─────────────────────────────────┤
│ game loop (fixed 60 Hz │ │ Core/, Drivers/, ...  CubeMX    │
│ logic + render)        │ │ firmware, just build/flash      │
└────────────────────────┘ └─────────────────────────────────┘
```

**The one rule that makes this work:** everything in `game/` is pure C —
no `SDL.h`, no HAL, no FreeRTOS includes. The game only ever sees:

- `Input` — which abstract buttons (`BTN_UP`... `BTN_START`) are held/pressed,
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
                                └─> plat_present(fb)  (SDL texture / LTDC scanout)
```

## Building and running

| Command          | What it does                              |
|------------------|-------------------------------------------|
| `just pc-run`    | Build + run the SDL2 window on the PC     |
| `just pc-build`  | Build only (uses a nix shell for SDL2)    |
| `just test`      | Headless game-core tests (no SDL, no HW)  |
| `just build`     | Build the STM32 firmware                  |
| `just`           | Build + flash the board (OpenOCD)         |
| `just monitor`   | Serial console (USART1 via ST-LINK)       |
| `just debug`     | Flash + GDB attach                        |

PC controls: **arrows/WASD** move, **Space/Z** drops a bomb, **Enter** starts, **Esc** quits.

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
  stm32/platform_stm32.c  STM32 backend (SDRAM fb, HAL tick, osDelay)
  stm32/ili9341.c/.h      LCD bring-up (SPI5 commands -> RGB-DE mode)
  stm32/board_input.h     input seam contract
  stm32/input_stm32.c     input sources (to be implemented)
  stm32/game_task.c/.h    FreeRTOS task running app_main()
platform/test/test_game.c headless logic tests
```

## Notes on the STM32 side

- **Display**: CubeMX configured LTDC (RGB565, 240x320) with the layer
  framebuffer at `0xD0000000` in the 8 MiB SDRAM. The game draws directly into
  that buffer; the LTDC streams it out continuously (simple, may tear — see
  upgrade path below). `ili9341_init()` sends the SPI5 command sequence that
  switches the panel controller into external-RGB mode; it runs once at task
  start.
- **The game task** is created in `Core/Src/main.c` inside
  `USER CODE BEGIN RTOS_THREADS`, so regenerating code in CubeMX keeps it.
  All other STM32 files live outside `Core/` for the same reason.
- **Input is not implemented on the board yet** (by choice). The seam is
  `board_input_get()` in `platform/stm32/input_stm32.c`: fill the button
  bitfield from any source — B1 (`PA0`), the L3GD20 gyro on SPI5, or USB CDC
  bytes from a companion device. Commented recipes are in the file.
- `ili9341.c` is the only hardware-touching file that can't be verified
  without the board; if the screen stays dark, its header comment lists what
  to check first (backlight Enable, SPI clock phase, power register values).

## Upgrade paths (kept out for now, on purpose)

- **No tearing**: allocate a second buffer in SDRAM, draw there, and use
  DMA2D (already initialized by CubeMX) to copy/swap at vsync — the game code
  does not change, only `plat_present()`.
- **More input**: implement `board_input_get()` (see above).
- **Audio**: add an `plat_audio_*` function pair to `platform.h` and implement
  per target (PC: SDL audio; STM32: I2S/DAC + timer).
- **Bigger game**: `game/` is yours — the state machine pattern in
  `bomber.c` (`ST_MENU/ST_PLAY/...`) and the tile grid are ready to grow.
