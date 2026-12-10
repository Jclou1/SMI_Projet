/*
 * uart.h
 *
 *  Created on: Nov 2, 2026
 *      Author: Felix
 */

#ifndef UTILS_UART_H_
#define UTILS_UART_H_

#include <stdbool.h>
#include <stdint.h>

#define PARTIE3

void UART5_Config(uint32_t baudrate);
bool UART5_Lire(uint8_t *octet);
void UART5_Envoyer(uint8_t octet);

#endif /* UTILS_UART_H_ */
