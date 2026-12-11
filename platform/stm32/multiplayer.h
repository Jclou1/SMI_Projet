#pragma once

#include <stdint.h>
#include "game_api.h"

typedef enum {
    MULTIPLAYER_LOCAL, MULTIPLAYER_HANDLED, MULTIPLAYER_WAITING
} MultiplayerStep;

void multiplayer_init(void);
void multiplayer_poll(uint32_t now);
MultiplayerStep multiplayer_update(const Input *input, uint32_t now);
