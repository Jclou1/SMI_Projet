#include "stm32f4xx.h"
#include "utils/gpio.h"
#include "utils/delai.h"
#include "utils/uart.h"
#include "utils/macros_utiles.h"
#include "lcd_driver_src/lcd_driver.h"
#include "utils/spi.h"
#include "utils/affichage.h"

#define uartTX GPIO_ALT(GPIOC, 12, AF8_UART5)
#define uartRX GPIO_ALT(GPIOD, 2, AF8_UART5)

#define SCLK GPIO_ALT(GPIOF, 7, AF5_SPI5)
#define MISO GPIO_ALT(GPIOF, 8, AF5_SPI5)
#define MOSI GPIO_ALT(GPIOF, 9, AF5_SPI5)

#define COULEUR_ROUGE 0xF800
#define COULEUR_VERT  0x07E0
#define COULEUR_BLEU  0x001F


int main(void){
#ifdef PARTIE1
	Delai_ConfigSysTick();
	RCC->AHB1ENR |= BIT2 | BIT3;
	GPIO_Config(uartTX);
	GPIO_Config(uartRX);
	UART5_Config(115200);
#endif

#ifdef PARTIE2
	Delai_ConfigSysTick();
	LCD_InitGPIO();
	GPIO_Config(SCLK);
	GPIO_Config(MOSI);
	GPIO_Config(MISO);
	SPI5_Config();

	LCD_InitSerialInterface();

	const uint16_t couleurs[] = {COULEUR_ROUGE, COULEUR_VERT, COULEUR_BLEU};
#endif
#ifdef PARTIE3
	Delai_ConfigSysTick();
	LCD_InitGPIO();
	GPIO_Config(SCLK);
	GPIO_Config(MOSI);
	GPIO_Config(MISO);
	SPI5_Config();
	LCD_InitSerialInterface();
	LCD_CopyColorToFrameBuffer(0x0000);
	LCD_TransmitFrameBuffer();

	GPIO_Config(uartTX);
	GPIO_Config(uartRX);
	UART5_Config(115200);
#endif
	while(1){
#ifdef PARTIE1
		Delai_Attendre(500);
		for (const char *s = "Hello World!\r\n"; *s; s++){
			while (!(UART5->SR & USART_SR_TXE));
			UART5->DR = *s;
		}
#endif

#ifdef PARTIE2
		for (uint32_t i = 0; i < sizeof(couleurs) / sizeof(couleurs[0]); i++){
			LCD_CopyColorToFrameBuffer(couleurs[i]);
			LCD_TransmitFrameBuffer();
			Delai_Attendre(1000);
		}
#endif
#ifdef PARTIE3
		Affichage_Traiter();
#endif
	}
}

