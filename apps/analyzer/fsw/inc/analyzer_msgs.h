#ifndef ANALYZER_MSGS_H
#define ANALYZER_MSGS_H

#include "cfe.h"
#include "cfe_core_api_base_msgids.h"

/* (D5.3) Topics 0xD0 and 0xD1 are Black Box's. 0xD2 and 0xD3 were free in this
 * build, which we checked by searching the other apps for them. */
#define ANALYZER_CMD_MID CFE_PLATFORM_CMD_TOPICID_TO_MIDV(0xD2)

#define ANALYZER_NOOP_CC    0
#define ANALYZER_ANALYZE_CC 1 /* (D5.4) look at the recording now */

typedef struct
{
    CFE_MSG_CommandHeader_t CommandHeader;
} ANALYZER_NoArgsCmd_t;

#endif /* ANALYZER_MSGS_H */
