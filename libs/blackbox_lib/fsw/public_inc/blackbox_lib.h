#ifndef BLACKBOX_LIB_H
#define BLACKBOX_LIB_H

#include "cfe.h"

/* (5.5) One remembered event. The sizes are fixed on purpose: a record that
 * is always the same size can sit in an array and be written to a file
 * without any cleverness. 96 bytes is a number we picked, not a rule. */
#define BLACKBOX_APP_NAME_LEN 20
#define BLACKBOX_TEXT_LEN     64

typedef struct
{
    uint32 Seconds;                    /* when the event was sent, mission time */
    uint16 EventID;                    /* unique inside the app that sent it */
    uint16 Type;                       /* 1 debug, 2 info, 3 error, 4 critical */
    char   App[BLACKBOX_APP_NAME_LEN]; /* who sent it */
    char   Text[BLACKBOX_TEXT_LEN];    /* what it said, cut short if needed */
} BLACKBOX_Record_t;

/* (1.3) cFE calls this once when it loads the library, before any app starts. */
int32 BLACKBOX_LIB_Init(void);

#endif /* BLACKBOX_LIB_H */
