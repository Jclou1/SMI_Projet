/*
 * FreeRTOS wrapper: runs the portable game loop in its own task.
 * The task is created from main.c (USER CODE BEGIN RTOS_THREADS) so a
 * CubeMX regeneration keeps it.
 */
#pragma once
#include "cmsis_os2.h"

extern const osThreadAttr_t gameTask_attributes;
void StartGameTask(void *argument);
