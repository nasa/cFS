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

/* (8.5) Commands that carry nothing but the header all share one shape. */
typedef struct
{
    CFE_MSG_CommandHeader_t CommandHeader;
} BLACKBOX_NoArgsCmd_t;

/* (8.6) Housekeeping: the few numbers the ground checks to see we are alive.
 * Sizes are chosen so that there are no hidden padding bytes, 1+1+2+4 = 8. */
typedef struct
{
    uint8  CommandCounter;
    uint8  ErrorCounter;
    uint16 RecordCount;
    uint32 EventsSeen;
} BLACKBOX_HkPayload_t;

typedef struct
{
    CFE_MSG_TelemetryHeader_t TelemetryHeader;
    BLACKBOX_HkPayload_t      Payload;
} BLACKBOX_HkTlm_t;

#endif /* BLACKBOX_MSGS_H */
