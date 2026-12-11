# SMI_Projet — cross-platform game

One C game codebase:

- **PC (Linux)** — SDL2 window with keyboard input, built with gcc.
- **STM32F429I-DISC1** — FreeRTOS game task, board LCD and UART5 controls.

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
│ platform/stm32/        │
│ LCD + UART5 + FreeRTOS │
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
| `just linux-run` | Build + run the SDL2 window on the PC     |
| `just linux-build` | Build the PC game using system SDL2     |
| `just nix-run`   | Build + run the PC game using Nix         |
| `just test`      | Headless game-core tests (no SDL, no HW)  |
| `just build`     | Build the STM32 firmware and game         |
| `just`           | Build + flash the board (OpenOCD)         |
| `just monitor`   | Serial console (USART1 via ST-LINK)       |
| `just debug`     | Flash + GDB attach                        |

PC controls:

- In the menu, **W/S** selects one or two players and **Enter** starts.
- Player 1: **WASD** moves and **E** drops a bomb.
- Player 2: **arrow keys** move and **Space** drops a bomb.
- **B** quits to the menu from a game or its result screen; **Enter** also
  returns after a game. Close the window to quit the app.

Two-player games on the PC are local versus matches. Each player has three lives;
bombs can damage either player. The last player with lives remaining wins, or the
match is a draw if both lose their last life at the same time.

On STM32, the menu also offers **Multiplayer** for two boards on the same
Ethernet network, whether connected directly with a crossover cable or through a
switch or router. Selecting it sends an invitation; the other player accepts with
Start or declines with Cancel. The inviter controls player 1. If both boards
invite each other, both players accept and the board IDs resolve the host.
An invitation received during a game is declined automatically. Start or Cancel
leaves the waiting screen. A lost connection pauses the match for up to 15 seconds;
Start or Cancel returns to the menu instead. Both boards must run the same firmware.
The W5500 gets its address from the network's DHCP server; if no DHCP server
answers, it falls back to automatically assigned link-local addresses, so two
boards can also be connected directly. Discovery uses raw Ethernet broadcasts,
which a switch or router forwards to every board on the LAN.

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
  stm32/platform_stm32.c  LCD and UART5 backend
platform/test/test_game.c headless logic tests
```

## Connections Note

### UART game controls

Connect a 3.3 V USB-to-UART adapter's TX to **PD2 (UART5_RX)** and its GND to
board GND. UART5 is receive-only: PC12 (UART5_TX) is used by the keypad.
Configure the terminal for **115200 baud, 8 data bits, even parity, 1 stop bit,
no flow control**. For example, replace the device below with your adapter:

```sh
tio /dev/ttyUSB0 -b 115200 -d 8 -p even -s 1 -f none
```

Use W/S to select a menu option, Enter to start or return, WASD/E to move and
place bombs, and Q to return to the menu. In local two-player mode,
arrow keys/Space control player 2. In Ethernet multiplayer each board uses
WASD/E for its own player; arrow keys/Space do not control the remote player.
Escape does not quit the firmware. The terminal must send keys immediately and
use standard ANSI arrow-key sequences.

The keypad uses 2/8/4/6 for directions, 5 for a bomb, # for Start and * to
return to the menu. On the guitar, strum up/down moves up/down, yellow/blue
move left/right, green places a bomb, orange is Start and red returns to the
menu. These devices control the local player in Ethernet multiplayer.

Serial terminals do not send key releases. Each direction lasts 200 ms after
the last received character; keyboard repeat extends it. There may be a pause
before repeat starts, and simultaneous movement keys may not repeat reliably.
The game owns UART5 and the LCD while running. `just monitor` targets
USART1, not UART5.

### Ethernet:

All boards in a match must use the same firmware. The host shares a seed to
set up the arena, then relays button inputs for each numbered game tick. Every
board simulates movement, bombs, and scoring locally. All players schedule
input three ticks ahead; if an input is missing, the shared simulation waits
rather than letting the host act early. Losing a board ends the match for the
remaining players; start a new lobby to play again.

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

The keypad wiring must match `Core/Inc/main.h`: rows PC8, PC11, PC12, PB7;
columns PB4, PG2, PG3. The keypad pin assignments in `SMI_Projet.ioc` are stale
and conflict with Ethernet, so regenerating the project can overwrite the
working pin configuration and Ethernet integration.

## Upgrade paths (kept out for now, on purpose)

- **No tearing**: swap the STM32 framebuffers at vsync rather than immediately;
  the game code does not change, only `plat_present()`.
- **Audio**: add an `plat_audio_*` function pair to `platform.h` and implement
  per target (PC: SDL audio).
- **Bigger game**: `game/` is yours — the state machine pattern in
  `bomber.c` (`ST_MENU/ST_PLAY/...`) and the tile grid are ready to grow.
