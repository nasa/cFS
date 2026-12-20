#include "blackbox_app.h"
#include "blackbox_eventids.h"

#define BLACKBOX_PIPE_DEPTH 32

BLACKBOX_Data_t BLACKBOX_Data;

/* (4.2) Init does the one-time setup and returns a status instead of
 * deciding what to do about a failure. The caller decides. */
static int32 BLACKBOX_Init(void)
{
    int32 status;

    /* (4.3) Start from a known state. A cFS app that is restarted gets fresh
     * memory anyway, but code should not depend on that. JPL rule 13 and
     * Power of 10 rule 6 ask for data to have the smallest scope that works.
     * An app needs one shared struct, so we keep exactly one and make
     * everything else in the file static. */
    memset(&BLACKBOX_Data, 0, sizeof(BLACKBOX_Data));
    BLACKBOX_Data.RunStatus = CFE_ES_RunStatus_APP_RUN;

    status = CFE_EVS_Register(NULL, 0, CFE_EVS_EventFilter_BINARY);
    if (status != CFE_SUCCESS)
    {
        /* EVS itself is not working, so an event would go nowhere. The
         * system log is the one place that is always there. */
        CFE_ES_WriteToSysLog("BLACKBOX: could not register with EVS, 0x%08lX\n", (unsigned long)status);
        return status;
    }

    /* (4.4) A pipe is our mailbox. Messages other apps publish are copied
     * here, up to the depth we ask for, and wait until we read them. */
    status = CFE_SB_CreatePipe(&BLACKBOX_Data.Pipe, BLACKBOX_PIPE_DEPTH, "BLACKBOX_PIPE");
    if (status != CFE_SUCCESS)
    {
        CFE_EVS_SendEvent(BLACKBOX_PIPE_ERR_EID,
                          CFE_EVS_EventType_ERROR,
                          "Black Box: cannot create pipe, 0x%08lX",
                          (unsigned long)status);
        return status;
    }

    CFE_EVS_SendEvent(BLACKBOX_INIT_INF_EID, CFE_EVS_EventType_INFORMATION, "Black Box started");
    return CFE_SUCCESS;
}

void BLACKBOX_AppMain(void)
{
    CFE_SB_Buffer_t *buf;
    int32            status;

    if (BLACKBOX_Init() != CFE_SUCCESS)
    {
        BLACKBOX_Data.RunStatus = CFE_ES_RunStatus_APP_ERROR;
    }

    /* (4.5) The main loop is the one loop Power of 10 rule 2 and JPL rule 3
     * allow to have no upper bound: it lives as long as the app. ES can end
     * it from outside, because CFE_ES_RunLoop returns false once the run
     * status changes. */
    while (CFE_ES_RunLoop(&BLACKBOX_Data.RunStatus))
    {
        /* (4.6) Wait up to a second for a message. The timeout is what lets
         * ES stop us politely: without it we would sit here forever and
         * never look at RunStatus again. */
        status = CFE_SB_ReceiveBuffer(&buf, BLACKBOX_Data.Pipe, 1000);

        /* (4.7) Three outcomes, and each one gets an answer. A message is
         * handled (next chapter), a timeout is normal, and anything else
         * means the pipe is broken. Ignoring that third case would turn the
         * loop into a busy loop that never sleeps. (Power of 10 rule 7) */
        if (status != CFE_SUCCESS && status != CFE_SB_TIME_OUT)
        {
            CFE_EVS_SendEvent(BLACKBOX_PIPE_ERR_EID,
                              CFE_EVS_EventType_ERROR,
                              "Black Box: pipe read failed, 0x%08lX, app will exit",
                              (unsigned long)status);
            BLACKBOX_Data.RunStatus = CFE_ES_RunStatus_APP_ERROR;
        }
    }

    CFE_ES_ExitApp(BLACKBOX_Data.RunStatus);
}
