/*
 * gpio.h
 *
 *  Created on: 8 sept. 2026
 *      Author: jeanc
 */
#include "stm32f4xx.h"

#ifndef GPIO_H_
#define GPIO_H_

void GPIO_InitPin(GPIO_TypeDef *port, uint8_t pin, uint8_t config);
void GPIO_WritePin(GPIO_TypeDef *port, uint8_t pin, char value);
char GPIO_ReadPin(GPIO_TypeDef *port, uint8_t pin);
void GPIO_ConfigAlternateWrap(GPIO_TypeDef *port, uint8_t pin, uint32_t fonction);

#endif /* GPIO_H_ */
