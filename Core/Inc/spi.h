/*
 * spi.h
 *
 *  Created on: 2 nov. 2026
 *      Author: jeanc
 */

#ifndef SPI_H_
#define SPI_H_

#include "stdint.h"

void SPI_InitLCD(void);
void SPI_InitGPIO(void);
void SPI_Transmit(uint8_t *data, uint32_t taille);

#endif /* SPI_H_ */
