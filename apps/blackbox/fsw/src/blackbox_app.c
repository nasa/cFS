#include "blackbox_app.h"
#include "blackbox_eventids.h"

#define BLACKBOX_PIPE_DEPTH 32

BLACKBOX_Data_t BLACKBOX_Data;

/* (6.1) The simplest memory there is: a fixed array and a counter. Sixteen
 * is small on purpose, so we hit the limit within one boot and can see what
 * happens when the memory is full. It is also how this app will always get
 * its memory: Power of 10 rule 3 and JPL rule 5 forbid malloc after startup,
 * because a heap can fragment and run out at the worst moment, hours into a
 * mission. An array of known size either fits or it does not, and you
 * find out on the ground. */
#define BLACKBOX_MAX_RECORDS 16

static BLACKBOX_Record_t BLACKBOX_Records[BLACKBOX_MAX_RECORDS];
static uint32            BLACKBOX_Count;

/* (6.2) Put one record at the end, if there is still room. */
static void BLACKBOX_Store(const BLACKBOX_Record_t *rec)
{
    if (BLACKBOX_Count < BLACKBOX_MAX_RECORDS)
    {
        BLACKBOX_Records[BLACKBOX_Count] = *rec;
        BLACKBOX_Count++;
    }
    else
    {
        /* (6.3) Full. Throwing the newest away is the worst choice for a
         * recorder, since the newest events are the ones near the crash.
         * We will fix this in the next step. */
        OS_printf("BLACKBOX: full, lost [%s/%u]\n", rec->App, (unsigned)rec->EventID);
    }
}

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

    /* (5.1) Ask the Software Bus to copy every long-format event into our
     * pipe. Nobody has to change: the apps keep calling CFE_EVS_SendEvent
     * and have no idea we are listening. */
    status = CFE_SB_Subscribe(CFE_SB_ValueToMsgId(CFE_EVS_LONG_EVENT_MSG_MID), BLACKBOX_Data.Pipe);
    if (status != CFE_SUCCESS)
    {
        CFE_EVS_SendEvent(BLACKBOX_SUB_ERR_EID,
                          CFE_EVS_EventType_ERROR,
                          "Black Box: cannot subscribe, 0x%08lX",
                          (unsigned long)status);
        return status;
    }

    CFE_EVS_SendEvent(BLACKBOX_INIT_INF_EID, CFE_EVS_EventType_INFORMATION, "Black Box started");
    return CFE_SUCCESS;
}

/* (5.2) Turn the raw EVS message into one of our own records. We copy
 * instead of keeping the pointer, because the buffer belongs to the
 * Software Bus and may be reused as soon as we read the next message. */
static void BLACKBOX_Decode(const CFE_SB_Buffer_t *buf, BLACKBOX_Record_t *rec)
{
    const CFE_EVS_LongEventTlm_t *evt = (const CFE_EVS_LongEventTlm_t *)buf;
    CFE_TIME_SysTime_t            time;

    memset(rec, 0, sizeof(*rec));

    CFE_MSG_GetMsgTime(CFE_MSG_PTR(evt->TelemetryHeader), &time);
    rec->Seconds = time.Seconds;
    rec->EventID = evt->Payload.PacketID.EventID;
    rec->Type    = evt->Payload.PacketID.EventType;

    /* (5.3) strncpy does not always add the final zero, so we copy one byte
     * less than fits and leave the last byte alone: the memset above already
     * made it a zero. A string without its terminator is how a reader ends up
     * running off the end of an array. */
    strncpy(rec->App, evt->Payload.PacketID.AppName, sizeof(rec->App) - 1);
    strncpy(rec->Text, evt->Payload.Message, sizeof(rec->Text) - 1);
}

void BLACKBOX_AppMain(void)
{
    CFE_SB_Buffer_t  *buf;
    BLACKBOX_Record_t rec;
    int32             status;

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
        if (status == CFE_SUCCESS)
        {
            BLACKBOX_Decode(buf, &rec);

            BLACKBOX_Store(&rec);
        }
        else if (status != CFE_SB_TIME_OUT)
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
