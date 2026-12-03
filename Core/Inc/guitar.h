#ifndef GUITAR_H
#define GUITAR_H

#include <stdint.h>

#define GUITAR_FRET_GREEN   0x80U
#define GUITAR_FRET_RED     0x02U
#define GUITAR_FRET_YELLOW  0x01U
#define GUITAR_FRET_BLUE    0x04U
#define GUITAR_FRET_ORANGE  0x08U
#define GUITAR_FRET_MASK    (GUITAR_FRET_GREEN | GUITAR_FRET_RED | \
                             GUITAR_FRET_YELLOW | GUITAR_FRET_BLUE | \
                             GUITAR_FRET_ORANGE)

typedef enum
{
  GUITAR_STRUM_NONE = 0,
  GUITAR_STRUM_DOWN,
  GUITAR_STRUM_UP
} GuitarStrumDirection_t;

/*
 * event: type d'événement;
 * frets: masque de toutes les frettes actuellement tenues;
 * changed_frets: frettes nouvellement pressées ou relâchées;
 * direction: direction du strum, ou GUITAR_STRUM_NONE pour une frette.
 */
typedef enum
{
  GUITAR_EVENT_FRET_PRESSED = 0,
  GUITAR_EVENT_FRET_RELEASED,
  GUITAR_EVENT_STRUM
} GuitarEventType_t;

typedef void (*GuitarGameCallback_t)(GuitarEventType_t event,
                                     uint8_t frets,
                                     uint8_t changed_frets,
                                     GuitarStrumDirection_t direction);

void StartGuitarDisplayTask(void *argument);

/* À appeler avant osKernelStart() pour relier les événements au jeu. */
void Guitar_SetGameCallback(GuitarGameCallback_t callback);

/* L'affichage LCD est activé par défaut; passe 0 pour le désactiver. */
void Guitar_SetDisplayEnabled(uint8_t enabled);

#endif /* GUITAR_H */
