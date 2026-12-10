#include "numpad.h"
#include "main.h"
#include "cmsis_os.h"
#include "affichage.h"
#include <stdint.h>

static GPIO_TypeDef * const row_ports[4] = {
  NumPadR1_GPIO_Port, NumPadR2_GPIO_Port,
  NumPadR3_GPIO_Port, NumPadR4_GPIO_Port
};

static const uint16_t row_pins[4] = {
  NumPadR1_Pin, NumPadR2_Pin, NumPadR3_Pin, NumPadR4_Pin
};

static GPIO_TypeDef * const column_ports[3] = {
  NumPadC1_GPIO_Port, NumPadC2_GPIO_Port, NumPadC3_GPIO_Port
};

static const uint16_t column_pins[3] = {
  NumPadC1_Pin, NumPadC2_Pin, NumPadC3_Pin
};

static const char key_map[4][3] = {
  {'1', '2', '3'},
  {'4', '5', '6'},
  {'7', '8', '9'},
  {'*', '0', '#'}
};

static char candidate_key;
static char stable_key;
static uint8_t candidate_samples;
static NumpadGameCallback_t game_callback;
static volatile uint8_t display_enabled = 1U;

void Numpad_SetGameCallback(NumpadGameCallback_t callback)
{
  game_callback = callback;
}

void Numpad_SetDisplayEnabled(uint8_t enabled)
{
  display_enabled = (enabled != 0U) ? 1U : 0U;
}

static void Numpad_SetAllRows(GPIO_PinState state)
{
  uint8_t row;

  for (row = 0U; row < 4U; row++)
  {
    HAL_GPIO_WritePin(row_ports[row], row_pins[row], state);
  }
}

static char Numpad_ScanRaw(void)
{
  uint8_t row;
  uint8_t column;
  char key = '\0';

  Numpad_SetAllRows(GPIO_PIN_SET);

  for (row = 0U; row < 4U; row++)
  {

    HAL_GPIO_WritePin(row_ports[row], row_pins[row], GPIO_PIN_RESET);

    for (column = 0U; column < 3U; column++)
    {
      if (HAL_GPIO_ReadPin(column_ports[column], column_pins[column]) == GPIO_PIN_RESET)
      {
        key = key_map[row][column];
        break;
      }
    }

    HAL_GPIO_WritePin(row_ports[row], row_pins[row], GPIO_PIN_SET);

    if (key != '\0')
    {
      break;
    }
  }

  Numpad_SetAllRows(GPIO_PIN_SET);
  return key;
}

void Numpad_Init(void)
{
  candidate_key = '\0';
  stable_key = '\0';
  candidate_samples = 0U;
  Numpad_SetAllRows(GPIO_PIN_SET);
}

char Numpad_ReadKey(void)
{
  char raw_key = Numpad_ScanRaw();

  if (raw_key != candidate_key)
  {
    candidate_key = raw_key;
    candidate_samples = 1U;
    return '\0';
  }

  if (candidate_samples < 3U)
  {
    candidate_samples++;
  }

  // 3 Lectures identiques = touche appuyée
  if ((candidate_samples >= 3U) && (stable_key != candidate_key))
  {
    stable_key = candidate_key;
    return stable_key;
  }

  return '\0';
}

void StartNumpadTask(void *argument)
{
  (void)argument;

  //Gpio already configured
  Numpad_Init();

  for (;;)
  {
    char key = Numpad_ReadKey();

    if (key != '\0')
    {
      if (display_enabled != 0U)
      {
        Affichage_TraiterOctet((uint8_t)key);
      }

      //On call le game ici TODO
      if (game_callback != NULL)
      {
        game_callback(key);
      }
    }

    osDelay(10U);
  }
}
