/*
 * ethernet.c
 *
 *  Created on: 3 dec. 2026
 *      Author: antoine
 */

#include "ethernet.h"
#include "wizchip_conf.h"

#include "gpio.h"
#include "spi.h"
#include "delai.h"

#include "stm32f4xx.h"

#define ETH_INT_PORT GPIOD
#define ETH_INT_PIN  4

#define ETH_RST_PORT GPIOD
#define ETH_RST_PIN  5

#define ETH_CS_PORT  GPIOE
#define ETH_CS_PIN   4


void ETH_Port_Init(void)
{
    // Enable GPIOD and GPIOE clocks
    RCC->AHB1ENR |= BIT3 | BIT4;

    // Configure INT as input
    GPIO_InitPin(ETH_INT_PORT, ETH_INT_PIN, 0);

    // Configure RESET as output
    GPIO_WritePin(ETH_RST_PORT, ETH_RST_PIN, 1);
    GPIO_InitPin(ETH_RST_PORT, ETH_RST_PIN, 1);

    // Configure CS as output
    GPIO_WritePin(ETH_CS_PORT, ETH_CS_PIN, 1);
    GPIO_InitPin(ETH_CS_PORT, ETH_CS_PIN, 1);

    // Initialize SPI4
    SPI4_Init();
}

void ETH_Reset(void)
{
    GPIO_WritePin(GPIOD, 5, 0);
    SysTick_Delay(2);

    GPIO_WritePin(GPIOD, 5, 1);
    SysTick_Delay(2);
}

void ETH_SPI_Select(void)
{
    GPIO_WritePin(ETH_CS_PORT, ETH_CS_PIN, 0);
}


void ETH_SPI_Deselect(void)
{
    GPIO_WritePin(ETH_CS_PORT, ETH_CS_PIN, 1);
}


uint8_t ETH_SPI_ReadByte(void)
{
    return SPI4_TransferByte(0xFF);
}


void ETH_SPI_WriteByte(uint8_t data)
{
    SPI4_TransferByte(data);
}


void ETH_Init(void)
{
    uint8_t txsize[8] = {2, 2, 2, 2, 2, 2, 2, 2};
    uint8_t rxsize[8] = {2, 2, 2, 2, 2, 2, 2, 2};

    ETH_Port_Init();

    ETH_Reset();

    // Register SPI callbacks
    reg_wizchip_cs_cbfunc(
        ETH_SPI_Select,
        ETH_SPI_Deselect
    );

    reg_wizchip_spi_cbfunc(
        ETH_SPI_ReadByte,
        ETH_SPI_WriteByte
    );

    // Initialize W5500
    if (wizchip_init(txsize, rxsize) != 0)
        return;

    // Verify chip
    if (getVERSIONR() != 0x04)
        return;

    // Configure network
    wiz_NetInfo net_info = {
        .mac  = {0x00, 0x08, 0xDC, 0xAB, 0xCD, 0xEF},
        .ip   = {192, 168, 0, 50},
        .sn   = {255, 255, 255, 0},
        .gw   = {192, 168, 0, 1},
        .dns  = {8, 8, 8, 8},
        .dhcp = NETINFO_STATIC
    };

    ctlnetwork(CN_SET_NETINFO, &net_info);
}
