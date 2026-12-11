/*
 * uart.c
 *
 *  Created on: Nov 2, 2026
 *      Author: Felix
 */
#include "stm32f4xx.h"
#include "uart.h"
#include "macros_utiles.h"

#define APB1_CLOCK_HZ 42000000
#define BUFFER_LENGTH 64

static volatile uint8_t buffer[BUFFER_LENGTH];
static volatile int head;
static volatile int tail;

void UART5_Config(uint32_t baudrate){
	RCC->APB1ENR |= BIT20;

	uint32_t usartdiv_times_16 = APB1_CLOCK_HZ / baudrate;
	uint32_t usartdiv_mantissa = usartdiv_times_16 / 16;
	uint32_t usartdiv_fraction = usartdiv_times_16 % 16;

	UART5->CR1 &= ~USART_CR1_OVER8;
	UART5->BRR = (usartdiv_mantissa << 4) | usartdiv_fraction;
	UART5->CR1 |= BIT13 | BIT12 | BIT10 | BIT5 | BIT3 | BIT2;
	NVIC_EnableIRQ(UART5_IRQn);
}

bool UART5_Lire(uint8_t *octet){
	if (head == tail) return false;
	*octet = buffer[tail];
	tail++;
	if (tail == BUFFER_LENGTH) tail = 0;
	return true;
}

void UART5_Envoyer(uint8_t octet){
	while (!(UART5->SR & USART_SR_TXE));
	UART5->DR = octet;
}

void UART5_IRQHandler(void){
	if (UART5->SR & USART_SR_RXNE){ // RX
		buffer[head] = (uint8_t)(UART5->DR & 0xFF); // lire DR efface RXNE
		head++;
		if (head == BUFFER_LENGTH) head = 0;
#ifdef PARTIE1
		UART5->CR1 |= BIT7; // TXEIE : demarre l'envoi de l'echo
#endif
	}
	if ((UART5->CR1 & BIT7) && (UART5->SR & USART_SR_TXE)){ // TX buffer empty
		if (head != tail){
			UART5->DR = buffer[tail];
			tail++;
			if (tail == BUFFER_LENGTH) tail = 0;
		}
		else {
			UART5->CR1 &= ~BIT7; // plus rien a envoyer
		}
	}
}
