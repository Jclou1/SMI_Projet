# AGENTS.md

## Commands
- `just test`: headless game-core test; compiles `platform/test/test_game.c` plus the portable sources listed in `justfile` into `build/test_game`.
- `just linux-build`: PC SDL2 build via `platform/pc/Makefile`, output `platform/pc/bomber`.
- `just build`: STM32 firmware build, output `build/SMI_Projet.elf`; requires `arm-none-eabi-gcc`.
- `just`, `just run`, `just debug`, and `just erase` touch the board through OpenOCD; do not run them unless hardware interaction is intended.
- The PC Makefile only depends on root-level headers, not `game/*.h`; after header-only changes, run `make -C platform/pc clean` before `just linux-build`.
- Good verification order for portable game changes: `just test`, then `just linux-build`, then `just build`.

## Architecture
- `game/` must stay pure C: no SDL, HAL, FreeRTOS, or platform headers. It receives only `Input`, `Framebuffer`, and the 60 Hz tick contract from `game/game_api.h`.
- `platform/app.c` is the shared fixed-timestep loop. Backends implement the `plat_*` contract in `platform/platform.h`.
- PC entrypoint: `platform/pc/main.c` calls `app_main()`.
- STM32 entrypoint: `Core/Src/main.c` creates `GameTask`, which calls `app_main()`; the STM32 backend and Ethernet multiplayer live in `platform/stm32/`.
- STM32-only multiplayer hooks in `platform/app.c` are guarded by `STM32F429xx`.
- New files are not wired automatically on PC: update `platform/pc/Makefile` and the source list in `just test` when adding portable `.c` files. The firmware recipe auto-finds `.c`/`.s` files under `game/` and `platform/stm32/`.

## Firmware gotchas
- Preserve CubeMX `USER CODE BEGIN/END` regions in generated files.
- Do not regenerate from `SMI_Projet.ioc` casually: its keypad pins are stale and conflict with Ethernet. The working keypad mapping is in `Core/Inc/main.h`.
- Game controls use UART5 RX on PD2 at 115200 8E1; `just monitor` opens USART1 on `/dev/ttyACM0`, not the game-control UART.
- `Debug/` contains tracked CubeIDE artifacts, but the `justfile` builds into ignored `build/`.
- `.clangd` contains absolute include paths from another machine, so editor diagnostics may not reflect the real build; trust `justfile`.
