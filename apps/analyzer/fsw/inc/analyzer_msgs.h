#ifndef ANALYZER_MSGS_H
#define ANALYZER_MSGS_H

#include "cfe.h"
#include "cfe_core_api_base_msgids.h"

/* (D5.3) Topics 0xD0 and 0xD1 are Black Box's. 0xD2 and 0xD3 were free in this
 * build, which we checked by searching the other apps for them. */
#define ANALYZER_CMD_MID     CFE_PLATFORM_CMD_TOPICID_TO_MIDV(0xD2)
#define ANALYZER_SEND_HK_MID CFE_PLATFORM_CMD_TOPICID_TO_MIDV(0xD3)
#define ANALYZER_HK_TLM_MID  CFE_PLATFORM_TLM_TOPICID_TO_MIDV(0xD2)

#define ANALYZER_NOOP_CC    0
#define ANALYZER_ANALYZE_CC 1 /* (D5.4) look at the recording now */

typedef struct
{
    CFE_MSG_CommandHeader_t CommandHeader;
} ANALYZER_NoArgsCmd_t;

/* (D10.5) Housekeeping, the same idea as in Black Box: a few numbers that say
 * the app is alive and what it has been doing. 1+1+2+2+2+4+4 = 16 bytes. */
typedef struct
{
    uint8  CommandCounter;
    uint8  ErrorCounter;
    uint16 Analyses;     /* how many times we looked at the recording */
    uint16 Incidents;    /* how many of those found trouble */
    uint16 Spare;        /* explicit, so there is no hidden padding */
    uint32 LastIncident; /* sequence number where the latest incident began */
    int32  LastReport;   /* what became of its report, 1 is a written file */
} ANALYZER_HkPayload_t;

typedef struct
{
    CFE_MSG_TelemetryHeader_t TelemetryHeader;
    ANALYZER_HkPayload_t      Payload;
} ANALYZER_HkTlm_t;

#endif /* ANALYZER_MSGS_H */
