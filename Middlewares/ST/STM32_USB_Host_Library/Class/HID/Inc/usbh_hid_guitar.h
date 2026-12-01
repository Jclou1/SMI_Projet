#ifndef USBH_HID_GUITAR_H
#define USBH_HID_GUITAR_H

#include "usbh_core.h"

#define USBH_HID_GUITAR_MAX_REPORT       64U
#define USBH_HID_GUITAR_MAX_DESCRIPTOR  512U

/* Assign this as HID_Handle->Init for a generic HID interface (subclass 0). */
USBH_StatusTypeDef USBH_HID_GuitarInit(USBH_HandleTypeDef *phost);

/* Strong override of Cube's weak USBH_HID_EventCallback(). */
void USBH_HID_EventCallback(USBH_HandleTypeDef *phost);

/* Save/read the report descriptor fetched by the HID class driver. */
void USBH_HID_Guitar_SaveReportDescriptor(const uint8_t *src, uint16_t length);
uint16_t USBH_HID_Guitar_GetReportDescriptor(uint8_t *dst, uint16_t capacity);

/* Copy the newest interrupt-IN report. Returns 1 if at least one report arrived. */
uint8_t USBH_HID_Guitar_GetLatestReport(uint8_t *dst,
                                        uint8_t capacity,
                                        uint8_t *length,
                                        uint32_t *sequence);

#endif /* USBH_HID_GUITAR_H */
