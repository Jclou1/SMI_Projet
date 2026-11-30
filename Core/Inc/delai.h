/*
 * delai.h
 *
 *  Created on: 12 sept. 2026
 *      Author: jeanc
 */

#ifndef DELAI_H_
#define DELAI_H_
#include <stdint.h>

void SysTick_Init(void);
uint32_t SysTick_Now(void);
void SysTick_Delay(int);

#endif /* DELAI_H_ */
