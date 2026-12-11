#ifndef NUMPAD_H
#define NUMPAD_H

#include <stdint.h>

typedef void (*NumpadGameCallback_t)(char key);

/* À appeler après MX_GPIO_Init(). */
void Numpad_Init(void);

/* Retourne une touche une seule fois par appui, ou '\0' si rien de nouveau. */
char Numpad_ReadKey(void);

/* Callback de jeu appelée une fois quand une nouvelle touche est détectée. */
void Numpad_SetGameCallback(NumpadGameCallback_t callback);

/* Fonction de tâche FreeRTOS/CMSIS à passer à osThreadNew(). */
void StartNumpadTask(void *argument);

#endif /* NUMPAD_H */
