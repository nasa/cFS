#ifndef ANALYZER_APP_H
#define ANALYZER_APP_H

#include "cfe.h"
#include "blackbox_lib.h"
#include "analyzer_core.h"
#include "analyzer_msgs.h"

/* (D1.4) What the app remembers between turns of its loop, in one struct,
 * exactly like Black Box does it. */
typedef struct
{
    uint32           RunStatus;
    CFE_SB_PipeId_t  Pipe;
    uint8            CommandCounter;
    uint8            ErrorCounter;
    ANALYZER_Rules_t Rules;

    /* (D4.1) The copy of the ring that Rust fills in. Twelve kilobytes is too
     * much for a task stack, so it lives here, in the app's own memory. Init
     * zeroes the whole struct, which also makes this buffer initialised, one of
     * the things Rust needs to be true before it may look at it. */
    BLACKBOX_Record_t Snapshot[BLACKBOX_LIB_CAPACITY];
} ANALYZER_Data_t;

extern ANALYZER_Data_t ANALYZER_Data;

void ANALYZER_ProcessCommand(const CFE_SB_Buffer_t *buf);
void ANALYZER_AppMain(void);

#endif /* ANALYZER_APP_H */
