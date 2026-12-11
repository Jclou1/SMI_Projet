# SMI_Projet — STM32F429I-DISC1 (STM32F429ZITx, FreeRTOS + USB Host)
#
# `just`        = build + flash the board and run
# `just build`  = compile only
# `just monitor`= see the board's serial output (Ctrl-a q to quit)
# `just debug`  = build, flash and drop into a GDB session

set shell := ["bash", "-c"]

# ── Toolchain ────────────────────────────────────────────────────────────────
CC   := "arm-none-eabi-gcc"
SIZE := "arm-none-eabi-size"
GDB  := "arm-none-eabi-gdb"

MCU  := "-mcpu=cortex-m4 -mthumb -mfpu=fpv4-sp-d16 -mfloat-abi=hard"
DEFS := "-DUSE_HAL_DRIVER -DSTM32F429xx"
INCS := "-ICore/Inc \
-IUSB_HOST/App \
-IUSB_HOST/Target \
-IDrivers/STM32F4xx_HAL_Driver/Inc \
-IDrivers/STM32F4xx_HAL_Driver/Inc/Legacy \
-IMiddlewares/Third_Party/FreeRTOS/Source/include \
-IMiddlewares/Third_Party/FreeRTOS/Source/CMSIS_RTOS_V2 \
-IMiddlewares/Third_Party/FreeRTOS/Source/portable/GCC/ARM_CM4F \
-IMiddlewares/ST/STM32_USB_Host_Library/Core/Inc \
-IMiddlewares/ST/STM32_USB_Host_Library/Class/HID/Inc \
-IDrivers/CMSIS/Device/ST/STM32F4xx/Include \
-IDrivers/CMSIS/Include \
-IDrivers/ioLibrary_Driver-master/Ethernet \
-IDrivers/ioLibrary_Driver-master/Ethernet/W5500 \
-IDrivers/ioLibrary_Driver-master/Internet/DHCP \
-Igame \
-Iplatform"

CFLAGS  := MCU + " " + DEFS + " " + INCS + " -O0 -g3 -Wall -ffunction-sections -fdata-sections"
LDFLAGS := MCU + " -TSTM32F429ZITX_FLASH.ld --specs=nosys.specs --specs=nano.specs -Wl,--gc-sections -Wl,-Map=build/SMI_Projet.map -static -Wl,--start-group -lc -lm -Wl,--end-group"

BUILD := "build"
ELF   := BUILD + "/SMI_Projet.elf"

# Serial port of the board's ST-LINK VCP (USART1)
PORT := "/dev/ttyACM0"
BAUD := "115200"

# Default: build, flash and run on the board
default: flash

# Alias, same thing
run: flash

# Build the firmware into build/SMI_Projet.elf
build:
    #!/usr/bin/env bash
    set -euo pipefail
    mkdir -p {{BUILD}}
    OBJS=""
    for src in $(find Core Drivers/STM32F4xx_HAL_Driver/Src Middlewares USB_HOST game platform/stm32 \( -name '*.c' -o -name '*.s' \)) \
        platform/app.c \
        Drivers/ioLibrary_Driver-master/Ethernet/wizchip_conf.c \
        Drivers/ioLibrary_Driver-master/Ethernet/socket.c \
        Drivers/ioLibrary_Driver-master/Ethernet/W5500/w5500.c \
        Drivers/ioLibrary_Driver-master/Internet/DHCP/dhcp.c; do
        obj="{{BUILD}}/${src%.*}.o"
        mkdir -p "$(dirname "$obj")"
        echo "CC  $src"
        opt=()
        case "$src" in
            game/*) opt=(-O2) ;;
        esac
        {{CC}} -c "$src" -o "$obj" {{CFLAGS}} "${opt[@]}"
        OBJS="$OBJS $obj"
    done
    echo "LD  {{ELF}}"
    {{CC}} -o {{ELF}} $OBJS {{LDFLAGS}}
    {{SIZE}} {{ELF}}

# Flash the board over ST-LINK and let it run
flash: build
    openocd -f board/stm32f429discovery.cfg -c "program {{ELF}} verify reset exit"

# Open a serial terminal on the board (exit with Ctrl-a q)
monitor:
    tio {{PORT}} -b {{BAUD}}

# Build, flash, then attach GDB (Ctrl-d detaches and exits)
debug: flash
    #!/usr/bin/env bash
    set -e
    openocd -f board/stm32f429discovery.cfg > /dev/null 2>&1 &
    OC_PID=$!
    trap 'kill $OC_PID 2>/dev/null' EXIT
    for _ in $(seq 1 25); do
        if (echo > /dev/tcp/127.0.0.1/3333) 2>/dev/null; then break; fi
        sleep 0.2
    done
    {{GDB}} -q {{ELF}} \
        -ex 'target remote localhost:3333' \
        -ex 'monitor reset halt' \
        -ex 'break main' \
        -ex 'continue'

# Wipe the whole flash
erase:
    openocd -f board/stm32f429discovery.cfg -c "init; reset halt; flash erase_sector stm32f2x 0 11; shutdown"

# Remove build artifacts
clean:
    rm -rf {{BUILD}}

# ── PC version (SDL2) ────────────────────────────────────────────────────────
PC_DIR := "platform/pc"

# Build the PC version (SDL2). The nix shell provides the SDL2 dev files.
nix-build:
    nix-shell {{PC_DIR}}/shell.nix --run 'make -C {{PC_DIR}}'

# Build and run the PC version in a window
nix-run: nix-build
    ./{{PC_DIR}}/bomber

# Build the PC version using the system SDL2 development files
linux-build:
    make -C {{PC_DIR}}

# Build and run the PC version on Linux
linux-run: linux-build
    ./{{PC_DIR}}/bomber

# Headless test of the portable game core (no SDL, no hardware)
test:
    #!/usr/bin/env bash
    set -euo pipefail
    mkdir -p {{BUILD}}
    cc -O1 -Wall -Wextra -std=c11 -Igame -o {{BUILD}}/test_game \
        platform/test/test_game.c game/bomber.c game/bomber_draw.c \
        game/framebuffer.c game/font5x7.c -lm
    ./{{BUILD}}/test_game
