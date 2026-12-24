#ifndef BLACKBOX_APP_H
#define BLACKBOX_APP_H

#include "cfe.h"
#include "cfe_msgids.h"
#include "cfe_evs_msg.h"
#include <string.h>
#include <stdio.h>
#include "blackbox_lib.h"
#include "blackbox_msgs.h"
#include "blackbox_tbl.h"

/* (4.1) Everything the app remembers between two turns of the loop lives in
 * one struct. One global of this type is easier to follow than a dozen loose
 * variables, and it is what the sample app does too. */
typedef struct
{
    uint32           RunStatus;
    CFE_SB_PipeId_t  Pipe;
    uint8            CommandCounter;
    uint8            ErrorCounter;
    uint32           EventsSeen;
    bool             Frozen;
    CFE_TBL_Handle_t ConfigHandle;
    uint32           TriggerSequence; /* (15.1) record that started a capture, 0 when idle */
    uint32           PostRemaining;   /* records still to collect before the capture is saved */
    uint8            AutoSaves;
    uint32           EventsDropped;
    int32            LastSaveStatus;                 /* (17.1) 0 is fine, anything else is an OSAL error code */
    char             AppName[BLACKBOX_APP_NAME_LEN]; /* (17.2) what the system calls us, see WatchForTrigger */
    uint16           LastSequence;
    bool             HaveSequence;
    BLACKBOX_HkTlm_t HkTlm;
} BLACKBOX_Data_t;

extern BLACKBOX_Data_t BLACKBOX_Data;

/* (8.2) The command code lives in its own file, as the sample app does. */
void BLACKBOX_ProcessCommand(const CFE_SB_Buffer_t *buf);

/* (11.2) The table check and the recording rules live in blackbox_filter.c. */
int32 BLACKBOX_ValidateConfig(void *table);
bool  BLACKBOX_ShouldRecord(const BLACKBOX_Record_t *rec);
bool  BLACKBOX_ReadConfig(BLACKBOX_Config_t *copy);
void  BLACKBOX_WatchForTrigger(const BLACKBOX_Record_t *rec, uint32 sequence);

/* (13.1) Writing the recording to disk lives in blackbox_save.c. Files may
 * only go into this directory, see the reason in blackbox_save.c. */
#define BLACKBOX_SAVE_DIR "/ram/"

int32 BLACKBOX_SaveToFile(const char *name, uint32 trigger);

/* cFE looks for exactly this function name, because the startup script
 * will name it. Nobody else calls it. */
void BLACKBOX_AppMain(void);

#endif /* BLACKBOX_APP_H */
