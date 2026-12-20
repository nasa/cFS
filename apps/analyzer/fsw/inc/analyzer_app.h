#ifndef ANALYZER_APP_H
#define ANALYZER_APP_H

#include "cfe.h"
#include "blackbox_lib.h"

/* (D1.4) What the app remembers between turns of its loop, in one struct,
 * exactly like Black Box does it. */
typedef struct
{
    uint32          RunStatus;
    CFE_SB_PipeId_t Pipe;
} ANALYZER_Data_t;

extern ANALYZER_Data_t ANALYZER_Data;

void ANALYZER_AppMain(void);

#endif /* ANALYZER_APP_H */
