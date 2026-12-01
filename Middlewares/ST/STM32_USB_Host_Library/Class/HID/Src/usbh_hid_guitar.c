#include "usbh_hid_guitar.h"
#include "usbh_hid.h"
#include "FreeRTOS.h"
#include "task.h"
#include <string.h>

static uint8_t rx_report[USBH_HID_GUITAR_MAX_REPORT];
static uint8_t fifo_storage[USBH_HID_GUITAR_MAX_REPORT * 4U];
static uint8_t latest_report[USBH_HID_GUITAR_MAX_REPORT];
static uint8_t report_descriptor[USBH_HID_GUITAR_MAX_DESCRIPTOR];

static volatile uint8_t latest_length;
static volatile uint32_t report_sequence;
static uint16_t descriptor_length;

USBH_StatusTypeDef USBH_HID_GuitarInit(USBH_HandleTypeDef *phost)
{
  HID_HandleTypeDef *hid =
      (HID_HandleTypeDef *)phost->pActiveClass->pData;

  if ((hid == NULL) || (hid->length == 0U) ||
      (hid->length > USBH_HID_GUITAR_MAX_REPORT))
  {
    return USBH_FAIL;
  }

  memset(rx_report, 0, sizeof(rx_report));
  memset(fifo_storage, 0, sizeof(fifo_storage));
  USBH_HID_FifoInit(&hid->fifo, fifo_storage, sizeof(fifo_storage));
  hid->pData = rx_report;
  hid->DataReady = 0U;

  return USBH_OK;
}

void USBH_HID_EventCallback(USBH_HandleTypeDef *phost)
{
  HID_HandleTypeDef *hid;
  uint32_t received;
  uint32_t i;

  if ((phost == NULL) || (phost->pActiveClass == NULL) ||
      (phost->pActiveClass->pData == NULL))
  {
    return;
  }

  hid = (HID_HandleTypeDef *)phost->pActiveClass->pData;
  received = USBH_LL_GetLastXferSize(phost, hid->InPipe);
  if (received > USBH_HID_GUITAR_MAX_REPORT)
  {
    received = USBH_HID_GUITAR_MAX_REPORT;
  }
  if (received == 0U)
  {
    return;
  }

  taskENTER_CRITICAL();
  for (i = 0U; i < received; i++)
  {
    latest_report[i] = rx_report[i];
  }
  latest_length = (uint8_t)received;
  report_sequence++;
  taskEXIT_CRITICAL();
}

void USBH_HID_Guitar_SaveReportDescriptor(const uint8_t *src, uint16_t length)
{
  uint16_t i;

  if (src == NULL)
  {
    return;
  }
  if (length > USBH_HID_GUITAR_MAX_DESCRIPTOR)
  {
    length = USBH_HID_GUITAR_MAX_DESCRIPTOR;
  }

  taskENTER_CRITICAL();
  for (i = 0U; i < length; i++)
  {
    report_descriptor[i] = src[i];
  }
  descriptor_length = length;
  taskEXIT_CRITICAL();
}

uint16_t USBH_HID_Guitar_GetReportDescriptor(uint8_t *dst, uint16_t capacity)
{
  uint16_t n;
  uint16_t i;

  if (dst == NULL)
  {
    return 0U;
  }

  taskENTER_CRITICAL();
  n = descriptor_length;
  if (n > capacity)
  {
    n = capacity;
  }
  for (i = 0U; i < n; i++)
  {
    dst[i] = report_descriptor[i];
  }
  taskEXIT_CRITICAL();

  return n;
}

uint8_t USBH_HID_Guitar_GetLatestReport(uint8_t *dst,
                                        uint8_t capacity,
                                        uint8_t *length,
                                        uint32_t *sequence)
{
  uint8_t n;
  uint8_t i;

  if ((dst == NULL) || (length == NULL))
  {
    return 0U;
  }

  taskENTER_CRITICAL();
  n = latest_length;
  if (n > capacity)
  {
    n = capacity;
  }
  for (i = 0U; i < n; i++)
  {
    dst[i] = latest_report[i];
  }
  *length = n;
  if (sequence != NULL)
  {
    *sequence = report_sequence;
  }
  taskEXIT_CRITICAL();

  return (report_sequence != 0U) ? 1U : 0U;
}
