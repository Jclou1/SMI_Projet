#include "guitar_display_task.h"
#include "cmsis_os2.h"
#include "lcd_driver.h"
#include "usbh_hid_guitar.h"
#include <stdint.h>
#include <string.h>

#define GUITAR_LCD_BG          0x0000U
#define GUITAR_LCD_FG          0xFFFFU
#define GUITAR_LCD_CHAR_WIDTH  11U
#define GUITAR_LCD_LINE_CHARS  28U

#define GUITAR_FRET_GREEN      0x80U
#define GUITAR_FRET_RED        0x02U
#define GUITAR_FRET_YELLOW     0x01U
#define GUITAR_FRET_BLUE       0x04U
#define GUITAR_FRET_ORANGE     0x08U

static void GuitarLCD_WriteLine(const char *text, uint16_t y)
{
  uint16_t i;

  for (i = 0U; (i < GUITAR_LCD_LINE_CHARS) && (text[i] != '\0'); i++)
  {
    LCD_WriteChar((uint8_t)text[i], GUITAR_LCD_BG, GUITAR_LCD_FG,
                  (uint16_t)(i * GUITAR_LCD_CHAR_WIDTH), y);
  }

  /* Efface les caractères restants de l'ancien texte sur cette ligne. */
  for (; i < GUITAR_LCD_LINE_CHARS; i++)
  {
    LCD_WriteChar((uint8_t)' ', GUITAR_LCD_BG, GUITAR_LCD_FG,
                  (uint16_t)(i * GUITAR_LCD_CHAR_WIDTH), y);
  }
}

static void GuitarLCD_ShowFrets(uint8_t frets)
{
  char line[] = "FRETTES: G R J B O";

  line[9]  = ((frets & GUITAR_FRET_GREEN)  != 0U) ? 'G' : '-';
  line[11] = ((frets & GUITAR_FRET_RED)    != 0U) ? 'R' : '-';
  line[13] = ((frets & GUITAR_FRET_YELLOW) != 0U) ? 'J' : '-';
  line[15] = ((frets & GUITAR_FRET_BLUE)   != 0U) ? 'B' : '-';
  line[17] = ((frets & GUITAR_FRET_ORANGE) != 0U) ? 'O' : '-';

  GuitarLCD_WriteLine(line, 20U);
}

static void GuitarLCD_ShowStrum(uint8_t frets, uint8_t strum)
{
  char line[GUITAR_LCD_LINE_CHARS + 1U];
  const char *prefix = (strum == 0xFFU) ? "JOUE BAS: " : "JOUE HAUT: ";
  uint16_t i = 0U;
  uint8_t found = 0U;

  while ((prefix[i] != '\0') && (i < GUITAR_LCD_LINE_CHARS))
  {
    line[i] = prefix[i];
    i++;
  }

  if ((frets & GUITAR_FRET_GREEN) != 0U)
  {
    line[i++] = 'G'; found = 1U;
  }
  if ((frets & GUITAR_FRET_RED) != 0U)
  {
    if (found != 0U) line[i++] = '+';
    line[i++] = 'R'; found = 1U;
  }
  if ((frets & GUITAR_FRET_YELLOW) != 0U)
  {
    if (found != 0U) line[i++] = '+';
    line[i++] = 'J'; found = 1U;
  }
  if ((frets & GUITAR_FRET_BLUE) != 0U)
  {
    if (found != 0U) line[i++] = '+';
    line[i++] = 'B'; found = 1U;
  }
  if ((frets & GUITAR_FRET_ORANGE) != 0U)
  {
    if (found != 0U) line[i++] = '+';
    line[i++] = 'O'; found = 1U;
  }
  if (found == 0U)
  {
    line[i++] = '-';
  }
  line[i] = '\0';

  GuitarLCD_WriteLine(line, 40U);
}

void StartGuitarDisplayTask(void *argument)
{
  uint8_t report[USBH_HID_GUITAR_MAX_REPORT];
  uint8_t length = 0U;
  uint8_t frets;
  uint8_t strum;
  uint8_t lastFrets = 0xFFU;
  uint8_t strumArmed = 1U;
  uint32_t sequence = 0U;
  uint32_t lastSequence = 0U;

  (void)argument;
  GuitarLCD_WriteLine("GUITARE USB: EN ATTENTE", 0U);
  GuitarLCD_WriteLine("FRETTES: - - - - -", 20U);
  GuitarLCD_WriteLine("JOUE: -", 40U);

  for (;;)
  {
    if (USBH_HID_Guitar_GetLatestReport(report, sizeof(report),
                                        &length, &sequence) != 0U)
    {
      if ((sequence != lastSequence) && (length > 7U))
      {
        lastSequence = sequence;
        frets = report[2] & (GUITAR_FRET_GREEN | GUITAR_FRET_RED |
                             GUITAR_FRET_YELLOW | GUITAR_FRET_BLUE |
                             GUITAR_FRET_ORANGE);
        strum = report[7];

        GuitarLCD_WriteLine("GUITARE USB: CONNECTEE", 0U);

        if (frets != lastFrets)
        {
          GuitarLCD_ShowFrets(frets);
          lastFrets = frets;
        }

        if (strum == 0x80U)
        {
          strumArmed = 1U;
        }
        else if (((strum == 0xFFU) || (strum == 0x00U)) &&
                 (strumArmed != 0U))
        {
          GuitarLCD_ShowStrum(frets, strum);
          strumArmed = 0U;
        }
      }
    }

    osDelay(1U);
  }
}
