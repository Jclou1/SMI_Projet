/*
 * uart.c
 *
 *  Created on: 23 oct. 2026
 *      Author: jeanc
 */


#include "stm32f4xx.h"
#include "uart.h"
#include "macros_utiles.h"
#include "lcd_driver.h"
#define Taille_FIFO 128

static volatile uint8_t fifo[Taille_FIFO];

static volatile uint32_t tete = 0;
static volatile uint32_t queue = 0;

//Le handler de l'interruption

void UART5_IRQHandler(void){
	/*
	GPIOG->BSRRL = BIT13; //Debut led on
	uint32_t status = UART5->SR;

	if (status & (BIT5 | BIT3)){
		uint8_t octet = (uint8_t)(UART5->DR & 0x000000FF);

		//Explications

		if ((status & BIT5) && !(status & (BIT0 | BIT1 | BIT2))) {
			uint32_t prochaineTete = (tete + 1u) % Taille_FIFO;

			if (prochaineTete != queue) {
				fifo[tete] = octet;
				tete = prochaineTete;
			}
			for (volatile uint32_t i = 0; i < 520; i++) {
			}
		}
	}
	GPIOG->BSRRH = BIT13; //Fin led off
	*/

	static uint16_t x = 0;
	static uint16_t y = 0;
	uint32_t status = UART5->SR;

	if (status & (BIT5 | BIT3)) {
		uint8_t octet = (uint8_t)(UART5->DR & 0x000000FF);

		if ((status & BIT5) && !(status & (BIT0 | BIT1 | BIT2))) {
			if (octet == '\r') {
	                x = 0;
	            }
			else if (octet == '\n') {
	                y += 16;
	                if (y >= 320) {
	                    y = 0;
	                }
	            }
			else if (octet >= 32 && octet <= 126) {
				//Skip une ligne si depasssement
				if (x + 11 > 240) {
					x = 0;
					y += 16;
				}

				//Retour au tp si depass
				if (y >= 320) {
					y = 0;
				}

				//Mesurer LCD_Writechar
				GPIOG->BSRR = (uint32_t)BIT13;; //Led On

				LCD_WriteChar(octet, 0x0000, 0xFFFF, x, y);

				GPIOG->BSRR = ((uint32_t)BIT13 << 16); //Led off

				x += 11;
			}
		}
	}
}

void UART5_InitFIFO(void){
	tete = 0;
	queue = 0;
}


char UART5_LireOctet(uint8_t *octet){
	if (tete == queue){
		//FIFO vide
		return 0;
	}
	else{
		*octet = fifo[queue];
		queue = (queue + 1) % Taille_FIFO; // %Taille Fifo pour revenir � 0 au bout
		return 1;
	}
}
void UART5_SendOctet(uint8_t octet){

	//Wait que le registre pour send soit libre
	while ((UART5->SR & BIT7) == 0u) {}
	//Mettre l'octet dans le registre pour send
	UART5->DR = octet;
}
void UART5_SendChaine(char *chaine){
	//Fin du chaine == \0
	while (*chaine |= '\0'){
		//Send l'octet � la position de *chaine
		UART5_SendOctet((uint8_t)*chaine);
		chaine++;
	}
}
