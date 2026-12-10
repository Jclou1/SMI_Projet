/*
 * affichage.h
 *
 *  Created on: 2 nov. 2026
 *      Author: jeanc
 */

#ifndef AFFICHAGE_H_
#define AFFICHAGE_H_

#include "stdint.h"

void Affichage_Init(void);
void Affichage_EcrireCaractere(uint8_t caractere);
void Affichage_TraiterOctet(uint8_t octet);
void Affichage_TerminerReception(void);

#endif /* AFFICHAGE_H_ */
