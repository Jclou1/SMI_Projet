/*
 * uart.c
 *
 *  Created on: 23 oct. 2026
 *      Author: jeanc
 */


#include "main.h"
#include "uart.h"
#include "gpio.h"
#include "macros_utiles.h"
#define Taille_FIFO 4096

static volatile uint8_t fifo[Taille_FIFO];

static volatile uint32_t tete = 0;
static volatile uint32_t queue = 0;

void UART5_Config(uint32_t baudrate)
{
	__HAL_RCC_GPIOD_CLK_ENABLE();
	__HAL_RCC_UART5_CLK_ENABLE();
	GPIO_ConfigAlternateWrap(GPIOD, 2, 8);

	UART5_InitFIFO();
	UART5->CR1 = 0;
	UART5->CR2 = 0;
	UART5->CR3 = 0;
	UART5->BRR = (HAL_RCC_GetPCLK1Freq() + baudrate / 2u) / baudrate;
	NVIC_SetPriority(UART5_IRQn, 5);
	NVIC_EnableIRQ(UART5_IRQn);
	UART5->CR1 = USART_CR1_UE | USART_CR1_M | USART_CR1_PCE |
	             USART_CR1_RXNEIE | USART_CR1_RE;
}

void UART5_IRQHandler(void)
{
	uint32_t status = UART5->SR;

	if (status & (USART_SR_RXNE | USART_SR_ORE | USART_SR_NE | USART_SR_FE | USART_SR_PE)) {
		uint8_t octet = (uint8_t)UART5->DR;

		if ((status & USART_SR_RXNE) && !(status & (USART_SR_NE | USART_SR_FE | USART_SR_PE))) {
			uint32_t prochaineTete = (tete + 1u) % Taille_FIFO;

			if (prochaineTete != queue) {
				fifo[tete] = octet;
				tete = prochaineTete;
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
