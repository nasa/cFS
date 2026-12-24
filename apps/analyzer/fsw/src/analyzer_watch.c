#include "analyzer_app.h"
#include "analyzer_eventids.h"

/* (D10.13) Black Box saves a capture when it sees a trigger, and counts those
 * saves in its housekeeping packet. We read that packet like anyone else on
 * the Software Bus. When the count goes up there is a fresh capture, and that
 * is the moment to take a look. Nothing has to be added to Black Box for
 * this: it does not know we exist. */
void ANALYZER_WatchBlackBox(const CFE_SB_Buffer_t *buf)
{
    const BLACKBOX_HkTlm_t *hk   = (const BLACKBOX_HkTlm_t *)buf;
    CFE_MSG_Size_t          size = 0;

    /* (D10.14) A message with the right ID and the wrong size is somebody's
     * mistake, and reading it as a BLACKBOX_HkTlm_t would be reading memory
     * that is not part of it. Same rule as for commands: size first. */
    if (CFE_MSG_GetSize(&buf->Msg, &size) != CFE_SUCCESS || size != sizeof(BLACKBOX_HkTlm_t))
    {
        ANALYZER_Data.ErrorCounter++;
        CFE_EVS_SendEvent(ANALYZER_WATCH_ERR_EID,
                          CFE_EVS_EventType_ERROR,
                          "Analyzer: Black Box housekeeping has %u bytes, expected %u",
                          (unsigned)size,
                          (unsigned)sizeof(BLACKBOX_HkTlm_t));
        return;
    }

    /* (D10.15) The first packet only tells us where the counter stands. */
    if (ANALYZER_Data.HaveAutoSaves && hk->Payload.AutoSaves != ANALYZER_Data.BlackBoxAutoSaves)
    {
        ANALYZER_RunAnalysis(ANALYZER_Data.LastIncident);
    }
    ANALYZER_Data.BlackBoxAutoSaves = hk->Payload.AutoSaves;
    ANALYZER_Data.HaveAutoSaves     = true;
}
