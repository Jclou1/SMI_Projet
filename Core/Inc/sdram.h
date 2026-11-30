/*
 * sdram.h
 *
 *  Created on: 9 nov. 2026
 *      Author: jeanc
 */

#ifndef SDRAM_H_
#define SDRAM_H_

#include <stdint.h>

#define SDRAM_ADDRESS 0xD0000000
//Le text commence à 0xD0026000 car l'image prend 257FF addresses à partir de 0xD0000000
#define SDRAM_ADDRESS_TXT 0xD0026000

void SDRAM_Init(void);
void SDRAM_EcrireOctet(uint32_t address, uint8_t data);
uint8_t SDRAM_LireOctet(uint32_t address);
void SDRAM_EcrireTableau(uint32_t address, const uint8_t *tableau, uint32_t size);

#endif /* SDRAM_H_ */
