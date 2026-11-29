#include "game_task.h"

#include "ili9341.h"
#include "platform.h"

const osThreadAttr_t gameTask_attributes = {
    .name = "gameTask",
    .priority = osPriorityNormal,
    .stack_size = 3072, /* bytes; render code uses small locals */
};

void StartGameTask(void *argument) {
    (void)argument;

    /* Switch the panel to RGB mode so the LTDC output is visible. */
    ili9341_init();

    /* Portable game loop; never returns on this platform. */
    for (;;)
        app_main();
}
