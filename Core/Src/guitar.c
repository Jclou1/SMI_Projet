#include "guitar.h"
#include "cmsis_os2.h"
#include "usbh_hid_guitar.h"
#include <stddef.h>

//Constantes
#define GUITAR_REPORT_IDLE     0x80U
#define GUITAR_REPORT_STRUM_DN 0xFFU
#define GUITAR_REPORT_STRUM_UP 0x00U

static GuitarGameCallback_t game_callback = NULL;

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
  uint32_t sequence = 0U;
  uint32_t lastSequence = 0U;

  (void)argument;

  for (;;)
  {
    if ((USBH_HID_Guitar_GetLatestReport(report, sizeof(report),
                                         &length, &sequence) != 0U) &&
        (sequence != lastSequence) && (length > 7U))
    {
      lastSequence = sequence;
      frets = report[2] & GUITAR_FRET_MASK;
      strum = report[7];

      if (fretsInitialized == 0U)
      {
        //Sync l'init
        lastFrets = frets;
        fretsInitialized = 1U;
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
