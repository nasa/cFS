#ifndef BLACKBOX_TBL_H
#define BLACKBOX_TBL_H

#include "cfe.h"
#include "blackbox_lib.h"

/* (11.3) A table is a block of settings that lives in a file on the "disk".
 * The ground can replace the file and tell us to reload, so we can change
 * what we record without building a new program. That is the whole reason
 * tables exist. */
typedef struct
{
    uint16 MinType;                          /* ignore events with a lower severity: 1 debug ... 4 critical */
    uint16 TriggerType;                      /* events at or above this one start a capture (used later) */
    uint16 PostTrigger;                      /* how many records to keep after the trigger (used later) */
    uint16 Spare;                            /* explicit padding, so the layout is the same everywhere */
    char   IgnoreApp[BLACKBOX_APP_NAME_LEN]; /* never record events from this app, "" for none */
} BLACKBOX_Config_t;

#endif /* BLACKBOX_TBL_H */
