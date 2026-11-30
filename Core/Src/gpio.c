/*
 * gpio.c
 *
 *  Created on: 8 sept. 2026
 *      Author: jeanc
 */

#include "stm32f4xx.h"

void GPIO_InitPin(GPIO_TypeDef *port, uint8_t pin, uint8_t config){
	//4 cas de figure (00,01,10,11)
	port->MODER = port->MODER & ~(0b11 << (pin*2)); //Mets 00 à l'endroit de pin - décale de 2 car 2 bits par pin
	if(config == 0){
		//Ne change rien
	}
	else if(config == 1){
		port->MODER = port->MODER | (0b01 << (pin*2)); //Mets 01 à l'endroit de pin - Ajoute le 1 en gros
	}
	else if(config == 2){
		port->MODER = port->MODER | (0b10 << (pin*2)); //Mets 10 à l'endroit de pin
	}
	else if(config == 3){
		port->MODER = port->MODER | (0b11 << (pin*2)); //Mets 11 à l'endroit de pin
	}

}

void GPIO_WritePin(GPIO_TypeDef *port, uint8_t pin, char value){
	if(value == 0){
		port->ODR = port->ODR & ~(0b1 << pin); //On décale de juste 1 car 1 bit par pin
	}
	else if (value == 1) {
		port->ODR = port->ODR | (0b1 << pin); //On décale de juste 1 car 1 bit par pin
	}
}

char GPIO_ReadPin(GPIO_TypeDef *port, uint8_t pin){

	char temp = (port->IDR >> pin) & 0b1;

	return temp;
}

void GPIO_ConfigAlternateWrap(GPIO_TypeDef *port, uint8_t pin, uint32_t fonction){
	//Wrapper pour config lab4

	port->OTYPER &= ~(1 << pin); //Pushpull 0
	port->OSPEEDR |= (3 << (pin * 2)); //Very hygh speed 0b11
	port->PUPDR &= ~(3 << (pin * 2)); //Pas de pullup/down

	//Pour use AFR0 ou 1
	uint8_t decal = 4 * (pin % 8);

	if(pin > 7){
		port->AFR[1] = port->AFR[1] & ~(15 << decal);
		port->AFR[1] = port->AFR[1] | (fonction << decal);
	}
	else{
		port->AFR[0] = port->AFR[0] & ~(15 << decal);
		port->AFR[0] = port->AFR[0] | (fonction << decal);
	}

	GPIO_InitPin(port, pin, 2);

}
