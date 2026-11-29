#pragma once
#include <stdint.h>

#define PIANO_TOUCH_MAGIC 0x48435450u /* 'PTCH' */
#define PIANO_MAX_CONTACTS 12

typedef struct _PIANO_CONTACT {
    uint16_t x;       /* 0..3200 */
    uint16_t y;       /* 0..2136 */
    uint8_t  slot;    /* 0..11 */
    uint8_t  active;  /* 0 or 1 */
    uint16_t pad;
} PIANO_CONTACT;

typedef struct _PIANO_TOUCH_STATE {
    uint32_t magic;
    uint32_t seq;
    int32_t  init_rc;     /* 1 = initializing, 0 = ready, <0 = error */
    uint32_t frames;
    uint32_t panel;       /* 0 = CSOT, 1 = BOE */
    uint32_t count;       /* active contacts */
    PIANO_CONTACT contacts[PIANO_MAX_CONTACTS];
    char     log[1024];
} PIANO_TOUCH_STATE;
