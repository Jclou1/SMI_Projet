/*
 * spi.c
 *
 *  Created on: 2 nov. 2026
 *      Author: jeanc
 */

#include "spi.h"
#include "stm32f4xx.h"
#include "gpio.h"
#include "macros_utiles.h"

#define SPI_LCD SPI5

void SPI_InitGPIO(void){

	RCC->AHB1ENR |= BIT5; //GPIOF

	GPIOF->OTYPER &= ~(BIT7 | BIT9);
	GPIOF->OSPEEDR = (GPIOF->OSPEEDR & ~(BIT14 | BIT15 | BIT18 | BIT19)) | BIT14 | BIT18;
	GPIOF->PUPDR &= ~(BIT14 | BIT15 | BIT18 | BIT19);

	//AF5
	GPIOF->AFR[0] = (GPIOF->AFR[0] & ~(BIT28 | BIT29 | BIT30 | BIT31)) | BIT28 | BIT30;
	GPIOF->AFR[1] = (GPIOF->AFR[1] & ~(BIT4 | BIT5 | BIT6 | BIT7)) | BIT4 | BIT6;

	GPIO_InitPin(GPIOF, 7, 2);
	GPIO_InitPin(GPIOF, 9, 2);
}


void SPI_InitLCD(void)
{
    SPI_InitGPIO();

    RCC->APB2ENR |= BIT20;//SPI5

    SPI_LCD->CR1 = BIT15 | BIT14 | BIT9 | BIT8 | BIT6 | BIT4 | BIT3 | BIT2;
    SPI_LCD->CR2 = 0;
}

void SPI_Transmit(uint8_t *donnees, uint32_t taille)
{
    if (taille == 0) {
        return;
    }

    for (uint32_t i = 0; i < taille; i++) {
        while ((SPI_LCD->SR & BIT1) == 0) {
        	//Wait le prochain octet
        }
        SPI_LCD->DR = donnees[i];
    }

    while ((SPI_LCD->SR & BIT1) == 0) {
        //Wait le dernier octet de leave
    }
    while ((SPI_LCD->SR & BIT7) != 0u) {
        //attendre le Busy
    }
}
