#ifndef BLACKBOX_MSGS_H
#define BLACKBOX_MSGS_H

#include "cfe.h"
#include "cfe_core_api_base_msgids.h"

/* (8.3) A message ID says "what kind of message is this". It is built from a
 * topic number, which we pick, plus a base that depends on whether the
 * message is a command or telemetry. 0xD0 and 0xD1 were free in this build,
 * which we checked by searching the other apps for them. */
#define BLACKBOX_CMD_MID     CFE_PLATFORM_CMD_TOPICID_TO_MIDV(0xD0)
#define BLACKBOX_SEND_HK_MID CFE_PLATFORM_CMD_TOPICID_TO_MIDV(0xD1)
#define BLACKBOX_HK_TLM_MID  CFE_PLATFORM_TLM_TOPICID_TO_MIDV(0xD0)

/* (8.4) Inside one command message, a function code picks the action. */
#define BLACKBOX_NOOP_CC           0
#define BLACKBOX_RESET_COUNTERS_CC 1
#define BLACKBOX_CLEAR_CC          2 /* (10.1) forget everything recorded so far */
#define BLACKBOX_FREEZE_CC         3 /* (10.2) stop recording, keep what we have */
#define BLACKBOX_RESUME_CC         4
#define BLACKBOX_SAVE_CC           5 /* (13.2) write the recording to a file */

/* (8.5) Commands that carry nothing but the header all share one shape. */
typedef struct
{
    CFE_MSG_CommandHeader_t CommandHeader;
} BLACKBOX_NoArgsCmd_t;

/* (13.3) Save carries one argument, the name of the file to write. The
 * array has a fixed size so the whole command always has the same length,
 * which is what makes the length check in the handler possible. */
#define BLACKBOX_FILENAME_LEN 64

typedef struct
{
    CFE_MSG_CommandHeader_t CommandHeader;
    char                    Filename[BLACKBOX_FILENAME_LEN];
} BLACKBOX_SaveCmd_t;

/* (8.6) Housekeeping: the few numbers the ground checks to see we are alive.
 * Sizes are chosen so that there are no hidden padding bytes, 1+1+2+4+1+1+2+4+4 = 20. */
typedef struct
{
    uint8  CommandCounter;
    uint8  ErrorCounter;
    uint16 RecordCount;
    uint32 EventsSeen;
    uint8  Frozen;         /* (10.3) 1 while recording is stopped */
    uint8  AutoSaves;      /* (15.2) files written by a trigger since the last reset */
    uint8  Spare[2];       /* keeps the whole thing a multiple of four bytes */
    int32  LastSaveStatus; /* (17.3) result of the most recent save, 0 for success */
    uint32 EventsDropped;  /* (16.1) events sent to us that never arrived, see blackbox_app.c */
} BLACKBOX_HkPayload_t;

typedef struct
{
    CFE_MSG_TelemetryHeader_t TelemetryHeader;
    BLACKBOX_HkPayload_t      Payload;
} BLACKBOX_HkTlm_t;

#endif /* BLACKBOX_MSGS_H */
