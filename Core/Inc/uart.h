/*
 * uart.h
 *
 *  Created on: 22 oct. 2026
 *      Author: jeanc
 */

#ifndef UART_H_
#define UART_H_

#include <stdint.h>

void UART5_Config(uint32_t baudrate);
void UART5_InitFIFO(void);
char UART5_LireOctet(uint8_t *octet);
void UART5_SendOctet(uint8_t octet);
void UART5_SendChaine(char *chaine);

#endif /* UART_H_ */
