#pragma once

#include <stdint.h>
#include "game_api.h"

void multiplayer_init(void);
int multiplayer_update(Input *input, uint32_t now);
