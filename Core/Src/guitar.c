#include "guitar.h"
#include "cmsis_os2.h"
#include "lcd_driver.h"
#include "usbh_hid_guitar.h"
#include <stddef.h>

//Constantes
#define GUITAR_LCD_BG          0x0000U
#define GUITAR_LCD_FG          0xFFFFU
#define GUITAR_LCD_CHAR_WIDTH  11U
#define GUITAR_LCD_LINE_CHARS  28U

#define GUITAR_REPORT_IDLE     0x80U
#define GUITAR_REPORT_STRUM_DN 0xFFU
#define GUITAR_REPORT_STRUM_UP 0x00U

static GuitarGameCallback_t game_callback = NULL;
static volatile uint8_t display_enabled = 1U;

//Call le jeu
static void Guitar_NotifyGame(GuitarEventType_t event,
                              uint8_t frets,
                              uint8_t changed_frets,
                              GuitarStrumDirection_t direction)
{
  if (game_callback != NULL)
  {
    game_callback(event, frets, changed_frets, direction);
  }
}

void Guitar_SetGameCallback(GuitarGameCallback_t callback)
{
  game_callback = callback;
}

void Guitar_SetDisplayEnabled(uint8_t enabled)
{
  display_enabled = (enabled != 0U) ? 1U : 0U;
}

//Affichage pour debug
static void GuitarLCD_WriteLine(const char *text, uint16_t y)
{
  uint16_t i;

  for (i = 0U; (i < GUITAR_LCD_LINE_CHARS) && (text[i] != '\0'); i++)
  {
    LCD_WriteChar((uint8_t)text[i], GUITAR_LCD_BG, GUITAR_LCD_FG,
                  (uint16_t)(i * GUITAR_LCD_CHAR_WIDTH), y);
  }

  for (; i < GUITAR_LCD_LINE_CHARS; i++)
  {
    LCD_WriteChar((uint8_t)' ', GUITAR_LCD_BG, GUITAR_LCD_FG,
                  (uint16_t)(i * GUITAR_LCD_CHAR_WIDTH), y);
  }
}
//Affichage pour debug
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
//Affichage pour debug
static void GuitarLCD_ShowStrum(uint8_t frets,
                                GuitarStrumDirection_t direction)
{
  char line[GUITAR_LCD_LINE_CHARS + 1U];
  const char *prefix = (direction == GUITAR_STRUM_DOWN)
                         ? "JOUE BAS: " : "JOUE HAUT: ";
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

static void Guitar_HandleStrum(uint8_t frets, uint8_t raw_strum)
{
  GuitarStrumDirection_t direction;

  if (raw_strum == GUITAR_REPORT_STRUM_DN)
  {
    direction = GUITAR_STRUM_DOWN;
  }
  else
  {
    direction = GUITAR_STRUM_UP;
  }

  // Call le jeu ici
  Guitar_NotifyGame(GUITAR_EVENT_STRUM, frets, 0U, direction);

  if (display_enabled != 0U)
  {
    GuitarLCD_ShowStrum(frets, direction);
  }
}

void StartGuitarTask(void *argument)
{
  uint8_t report[USBH_HID_GUITAR_MAX_REPORT];
  uint8_t length = 0U;
  uint8_t frets;
  uint8_t strum;
  uint8_t lastFrets = 0U;
  uint8_t fretsInitialized = 0U;
  uint8_t strumArmed = 0U;
  uint8_t connectedMessageSent = 0U;
  uint32_t sequence = 0U;
  uint32_t lastSequence = 0U;

  (void)argument;

  if (display_enabled != 0U)
  {
    GuitarLCD_WriteLine("GUITARE USB: EN ATTENTE", 0U);
    GuitarLCD_WriteLine("FRETTES: - - - - -", 20U);
    GuitarLCD_WriteLine("JOUE: -", 40U);
  }

  for (;;)
  {
    if ((USBH_HID_Guitar_GetLatestReport(report, sizeof(report),
                                         &length, &sequence) != 0U) &&
        (sequence != lastSequence) && (length > 7U))
    {
      lastSequence = sequence;
      frets = report[2] & GUITAR_FRET_MASK;
      strum = report[7];

      if ((display_enabled != 0U) && (connectedMessageSent == 0U))
      {
        GuitarLCD_WriteLine("GUITARE USB: CONNECTEE", 0U);
        connectedMessageSent = 1U;
      }

      if (fretsInitialized == 0U)
      {
        //Sync l'init
        lastFrets = frets;
        fretsInitialized = 1U;
        if (display_enabled != 0U)
        {
          GuitarLCD_ShowFrets(frets);
        }
      }
      else if (frets != lastFrets)
      {
        uint8_t changed = frets ^ lastFrets;
        uint8_t pressed = changed & frets;
        uint8_t released = changed & lastFrets;

        if (pressed != 0U)
        {
          Guitar_NotifyGame(GUITAR_EVENT_FRET_PRESSED, frets, pressed,
                            GUITAR_STRUM_NONE);
        }
        if (released != 0U)
        {
          Guitar_NotifyGame(GUITAR_EVENT_FRET_RELEASED, frets, released,
                            GUITAR_STRUM_NONE);
        }

        lastFrets = frets;
        if (display_enabled != 0U)
        {
          GuitarLCD_ShowFrets(frets);
        }
      }

      if (strum == GUITAR_REPORT_IDLE)
      {
        strumArmed = 1U;
      }
      else if (((strum == GUITAR_REPORT_STRUM_DN) ||
                (strum == GUITAR_REPORT_STRUM_UP)) &&
               (strumArmed != 0U))
      {
        Guitar_HandleStrum(frets, strum);
        strumArmed = 0U;
      }
    }

    osDelay(1U);
  }
}
