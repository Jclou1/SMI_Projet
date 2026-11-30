/*
 * sdram.c
 *
 *  Created on: 9 nov. 2026
 *      Author: jeanc
 */


#include "stm32f4xx.h"
#include "sdram.h"
#include "gpio.h"
#include "delai.h"
#include "macros_utiles.h"

void SDRAM_Init(void){
	//init
	SysTick_Init();

	//Clock GPIO
	RCC->AHB1ENR |= BIT1 | BIT2 | BIT3 | BIT4 | BIT5 | BIT6;

	//Les Ax
	GPIO_ConfigAlternateWrap(GPIOF, 0, 12);
	GPIO_ConfigAlternateWrap(GPIOF, 1, 12);
	GPIO_ConfigAlternateWrap(GPIOF, 2, 12);
	GPIO_ConfigAlternateWrap(GPIOF, 3, 12);
	GPIO_ConfigAlternateWrap(GPIOF, 4, 12);
	GPIO_ConfigAlternateWrap(GPIOF, 5, 12);
	GPIO_ConfigAlternateWrap(GPIOF, 12, 12);
	GPIO_ConfigAlternateWrap(GPIOF, 13, 12);
	GPIO_ConfigAlternateWrap(GPIOF, 14, 12);
	GPIO_ConfigAlternateWrap(GPIOF, 15, 12);
	GPIO_ConfigAlternateWrap(GPIOG, 0, 12);
	GPIO_ConfigAlternateWrap(GPIOG, 1, 12);

	//Les D
	GPIO_ConfigAlternateWrap(GPIOD, 14, 12);
	GPIO_ConfigAlternateWrap(GPIOD, 15, 12);
	GPIO_ConfigAlternateWrap(GPIOD, 0, 12);
	GPIO_ConfigAlternateWrap(GPIOD, 1, 12);
	GPIO_ConfigAlternateWrap(GPIOE, 7, 12);
	GPIO_ConfigAlternateWrap(GPIOE, 8, 12);
	GPIO_ConfigAlternateWrap(GPIOE, 9, 12);
	GPIO_ConfigAlternateWrap(GPIOE, 10, 12);
	GPIO_ConfigAlternateWrap(GPIOE, 11, 12);
	GPIO_ConfigAlternateWrap(GPIOE, 12, 12);
	GPIO_ConfigAlternateWrap(GPIOE, 13, 12);
	GPIO_ConfigAlternateWrap(GPIOE, 14, 12);
	GPIO_ConfigAlternateWrap(GPIOE, 15, 12);
	GPIO_ConfigAlternateWrap(GPIOD, 8, 12);
	GPIO_ConfigAlternateWrap(GPIOD, 9, 12);
	GPIO_ConfigAlternateWrap(GPIOD, 10, 12);

	//Commandes
	GPIO_ConfigAlternateWrap(GPIOC, 0, 12);
	GPIO_ConfigAlternateWrap(GPIOG, 8, 12);
	GPIO_ConfigAlternateWrap(GPIOF, 11, 12);
	GPIO_ConfigAlternateWrap(GPIOG, 15, 12);
	GPIO_ConfigAlternateWrap(GPIOB, 5, 12);
	GPIO_ConfigAlternateWrap(GPIOB, 6, 12);

	//Banques
	GPIO_ConfigAlternateWrap(GPIOG, 4, 12);
	GPIO_ConfigAlternateWrap(GPIOG, 5, 12);

	//NBL
	GPIO_ConfigAlternateWrap(GPIOE, 0, 12);
	GPIO_ConfigAlternateWrap(GPIOE, 1, 12);


	////
	//Étape 1
	//Activer horloge du FMC
	RCC->AHB3ENR |= BIT0;

	//Horloge à hclk/2 -> sdclk à 0b10
	FMC_Bank5_6->SDCR[0] &= ~(BIT10 | BIT11);
	FMC_Bank5_6->SDCR[0] |= BIT11;

	//Latence CAS = 0b11
	FMC_Bank5_6->SDCR[1] |= BIT7 | BIT8;

	//Rpipe ;a 1
	FMC_Bank5_6->SDCR[0] &= ~(BIT13 | BIT14);
	FMC_Bank5_6->SDCR[0] |= BIT13;

	//4 banques : NB = 1
	FMC_Bank5_6->SDCR[1] |= BIT6;

	//12 bits de rangee : NR = 01
	FMC_Bank5_6->SDCR[1] &= ~(BIT2 | BIT3);
	FMC_Bank5_6->SDCR[1] |= BIT2;

	// 8 bits de colonne : NC = 00
	FMC_Bank5_6->SDCR[1] &= ~(BIT0 | BIT1);

	// Donnees sur 16 bits : MWID à 01
	FMC_Bank5_6->SDCR[1] &= ~(BIT4 | BIT5);
	FMC_Bank5_6->SDCR[1] |= BIT4;

    //Desactiver Burst mode
    FMC_Bank5_6->SDCR[0] &= ~BIT12;

    //Desactiver Write protection
    FMC_Bank5_6->SDCR[1] &= ~BIT9;

    //Étape 2
    //TRC - 3 cycles = 0b0010 dans le premier sdtr comme trp
    FMC_Bank5_6->SDTR[0] &= ~(BIT15 | BIT14 | BIT13 | BIT12);
    FMC_Bank5_6->SDTR[0] |= BIT13;

    //trp 1 cycle = 0b0000
    FMC_Bank5_6->SDTR[0] &= ~(BIT23 | BIT22 | BIT21 | BIT20);

    //TMRD 2 cycles = 0b0001
    FMC_Bank5_6->SDTR[1] &= ~(BIT3 | BIT2 | BIT1| BIT0);
    FMC_Bank5_6->SDTR[1] |= BIT0;

    //TXSR 3 cycles = 0b0010
    FMC_Bank5_6->SDTR[1] &= ~(BIT7 | BIT6 | BIT5 | BIT4);
    FMC_Bank5_6->SDTR[1] |= BIT5;

    //TRAS 2 cycles = 0b0001
    FMC_Bank5_6->SDTR[1] &= ~(BIT11 | BIT10 | BIT9 | BIT8);
    FMC_Bank5_6->SDTR[1] |= BIT8;

    //TWR 2 cycles = 0b0001
    FMC_Bank5_6->SDTR[1] &= ~(BIT19 | BIT18 | BIT17 | BIT16);
    FMC_Bank5_6->SDTR[1] |= BIT16;

    //TRCD 1 cycle = 0b0000
    FMC_Bank5_6->SDTR[1] &= ~(BIT27 | BIT26 | BIT25 | BIT24);

    //Étape 3 Mode à 001
    while (FMC_Bank5_6->SDSR & FMC_SDSR_BUSY) {}
    FMC_Bank5_6->SDCMR = BIT3 | BIT0;

    //Étape 4, wait la fin et 1ms (plus petit wait possible avec le delai)
    while (FMC_Bank5_6->SDSR & FMC_SDSR_BUSY) {}
    SysTick_Delay(1);

    //Étape 5 Mode à 010
    while (FMC_Bank5_6->SDSR & FMC_SDSR_BUSY) {}
    FMC_Bank5_6->SDCMR = BIT3 | BIT1;

    //Étape 6 Mode 011 avec 8 refresh
    while (FMC_Bank5_6->SDSR & FMC_SDSR_BUSY) {}
    FMC_Bank5_6->SDCMR = BIT3 | BIT1 | BIT0 | BIT5 | BIT6 | BIT7;

    //Étape 7 Mode 100 et 0x231 dans MRD
    while (FMC_Bank5_6->SDSR & FMC_SDSR_BUSY) {}
    FMC_Bank5_6->SDCMR = BIT3 | BIT2 | (0x231u << 9);

    //Étape 8 écrire 543 dans SDRTR (36MHz * (0.064/4096) - 20) arrondi au supp = 543
    while (FMC_Bank5_6->SDSR & FMC_SDSR_BUSY) {}
    FMC_Bank5_6->SDRTR = 543u << 1;

}

void SDRAM_EcrireOctet(uint32_t address, uint8_t data){
	//Recup le ptr de la mem à l'adresse et on write donnee dans la mem
    volatile uint8_t *memoire = (volatile uint8_t *)address;
    *memoire = data;
}

uint8_t SDRAM_LireOctet(uint32_t address){
	//Recup le ptr de la mem à l'adresse et on retourne la donnee qui est dans la mem
	volatile uint8_t *memoire = (volatile uint8_t *)address;
	return *memoire;

}
void SDRAM_EcrireTableau(uint32_t address, const uint8_t *tableau, uint32_t size){
	for (uint32_t i = 0; i < size; i++) {
	        SDRAM_EcrireOctet(address + i, tableau[i]);
	    }
}

