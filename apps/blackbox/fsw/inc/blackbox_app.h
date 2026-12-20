#ifndef BLACKBOX_APP_H
#define BLACKBOX_APP_H

#include "cfe.h"
#include "cfe_msgids.h"
#include "cfe_evs_msg.h"
#include <string.h>
#include "blackbox_lib.h"

/* (4.1) Everything the app remembers between two turns of the loop lives in
 * one struct. One global of this type is easier to follow than a dozen loose
 * variables, and it is what the sample app does too. */
typedef struct
{
    uint32          RunStatus;
    CFE_SB_PipeId_t Pipe;
} BLACKBOX_Data_t;

extern BLACKBOX_Data_t BLACKBOX_Data;

/* cFE looks for exactly this function name, because the startup script
 * will name it. Nobody else calls it. */
void BLACKBOX_AppMain(void);

#endif /* BLACKBOX_APP_H */
