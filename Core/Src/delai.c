/*
 * delai.c
 *
 *  Created on: 12 sept. 2026
 *      Author: jeanc
 */

#include "delai.h"
#include "stm32f4xx_hal.h"

void SysTick_Init(void)
{
    /* SysTick est réservé à FreeRTOS.
       CubeMX configure la base de temps HAL sur un timer. */
}

uint32_t SysTick_Now(void)
{
    return HAL_GetTick();
}

void SysTick_Delay(int delay)
{
    if (delay > 0)
    {
        HAL_Delay((uint32_t)delay);
    }
}
