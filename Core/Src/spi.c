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

void SPI4_Init(void)
{
    // Enable GPIOE and SPI4 clocks
    RCC->AHB1ENR |= BIT4;
    RCC->APB2ENR |= BIT13;

    // Configure PE2, PE5, PE6 as SPI4 alternate function AF5
    GPIO_ConfigAlternateWrap(GPIOE, 2, 5); // SCK
    GPIO_ConfigAlternateWrap(GPIOE, 5, 5); // MISO
    GPIO_ConfigAlternateWrap(GPIOE, 6, 5); // MOSI

    // Configure SPI4
    SPI4->CR1 = 0;
    SPI4->CR2 = 0;

    /*
     * Master mode
     * Baud rate: APB2 / 16
     * CPOL = 0
     * CPHA = 0
     * 8-bit data
     * Software NSS management
     * Full duplex
     */
    SPI4->CR1 =
          BIT2       // MSTR
        | BIT4 | BIT3 // BR = 011 (/16)
        | BIT8       // SSI
        | BIT9;      // SSM

    // Enable SPI4
    SPI4->CR1 |= BIT6;
}

uint8_t SPI4_TransferByte(uint8_t data)
{
    // Wait until transmit buffer is empty
    while ((SPI4->SR & BIT1) == 0);

    // Write one byte
    *(__IO uint8_t *)&SPI4->DR = data;

    // Wait until a byte has been received
    while ((SPI4->SR & BIT0) == 0);

    // Read received byte
    return *(__IO uint8_t *)&SPI4->DR;
}
