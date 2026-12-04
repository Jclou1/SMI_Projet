/*
 * ethernet.h
 *
 *  Created on: 3 dec. 2026
 *      Author: antoine
 */

#ifndef ETHERNET_H_
#define ETHERNET_H_

#include "stdint.h"
#include "macros_utiles.h"

void ETH_Init(void);
void ETH_Port_Init(void);
void ETH_Reset(void);

void ETH_SPI_Select(void);
void ETH_SPI_Deselect(void);
uint8_t ETH_SPI_ReadByte(void);
void ETH_SPI_WriteByte(uint8_t data);

#endif /* ETHERNET_H_ */
