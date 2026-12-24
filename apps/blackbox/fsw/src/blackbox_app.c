#include "blackbox_app.h"
#include "blackbox_eventids.h"

#define BLACKBOX_PIPE_DEPTH        32
#define BLACKBOX_DEFAULT_MSG_LIMIT 4

/* (16.2) The limit is how many copies of one message ID the bus will queue
 * for us at a time. Commands arrive one by one, so 4 is plenty. Boot is a
 * burst of events from every app at once, so for events we ask for more. The
 * pipe itself must be deep enough to hold that many too. */
#define BLACKBOX_EVENT_MSG_LIMIT 32

BLACKBOX_Data_t BLACKBOX_Data;

/* (8.7) Subscribing is done three times, and every time we want the same
 * thing if it fails: an event that says which message ID it was. That was
 * three copies of eleven lines, and the first Init had grown past the 60
 * lines that Power of 10 rule 4 and JPL rule 25 allow a function, so the
 * copies became one function. "Limit" is how many copies of this message
 * the bus may queue for us at once; 4 is what a plain CFE_SB_Subscribe uses. */
static int32 BLACKBOX_Subscribe(uint32 mid_value, uint16 limit)
{
    int32 status = CFE_SB_SubscribeEx(CFE_SB_ValueToMsgId(mid_value), BLACKBOX_Data.Pipe, CFE_SB_DEFAULT_QOS, limit);

    if (status != CFE_SUCCESS)
    {
        CFE_EVS_SendEvent(BLACKBOX_SUB_ERR_EID,
                          CFE_EVS_EventType_ERROR,
                          "Black Box: cannot subscribe to 0x%X, 0x%08lX",
                          (unsigned)mid_value,
                          (unsigned long)status);
    }
    return status;
}

/* (4.4) A pipe is our mailbox. Messages other apps publish are copied
 * here, up to the depth we ask for, and wait until we read them. */
static int32 BLACKBOX_CreatePipe(void)
{
    int32 status = CFE_SB_CreatePipe(&BLACKBOX_Data.Pipe, BLACKBOX_PIPE_DEPTH, "BLACKBOX_PIPE");

    if (status != CFE_SUCCESS)
    {
        CFE_EVS_SendEvent(BLACKBOX_PIPE_ERR_EID,
                          CFE_EVS_EventType_ERROR,
                          "Black Box: cannot create pipe, 0x%08lX",
                          (unsigned long)status);
    }
    return status;
}

/* (11.4) Register the table, then load its first contents from the file
 * the build installed. Registering says "this table exists and looks
 * like this"; loading puts values in it. */
static int32 BLACKBOX_SetupTable(void)
{
    int32 status = CFE_TBL_Register(&BLACKBOX_Data.ConfigHandle,
                                    "Config",
                                    sizeof(BLACKBOX_Config_t),
                                    CFE_TBL_OPT_DEFAULT,
                                    BLACKBOX_ValidateConfig);

    if (status == CFE_SUCCESS)
    {
        status = CFE_TBL_Load(BLACKBOX_Data.ConfigHandle, CFE_TBL_SRC_FILE, "/cf/blackbox_config.tbl");
    }
    if (status != CFE_SUCCESS)
    {
        CFE_EVS_SendEvent(BLACKBOX_TBL_ERR_EID,
                          CFE_EVS_EventType_ERROR,
                          "Black Box: table setup failed, 0x%08lX",
                          (unsigned long)status);
    }
    return status;
}

/* (11.5) Init had grown past 60 lines, the length of one printed page.
 * Power of 10 rule 4 and JPL rule 25 both set that limit, because a function
 * that does not fit on a page is hard to read and harder to review. The
 * three subscriptions are one job, so they move out into a function of their
 * own, and Init is back to a list of steps. */
static int32 BLACKBOX_SubscribeAll(void)
{
    int32 status;

    /* (8.9) Commands from the ground, and the "send your housekeeping" ask. */
    status = BLACKBOX_Subscribe(BLACKBOX_CMD_MID, BLACKBOX_DEFAULT_MSG_LIMIT);
    if (status == CFE_SUCCESS)
    {
        status = BLACKBOX_Subscribe(BLACKBOX_SEND_HK_MID, BLACKBOX_DEFAULT_MSG_LIMIT);
    }

    /* (5.1) Ask the Software Bus to copy every long-format event into our
     * pipe. Nobody has to change: the apps keep calling CFE_EVS_SendEvent
     * and have no idea we are listening. */
    if (status == CFE_SUCCESS)
    {
        status = BLACKBOX_Subscribe(CFE_EVS_LONG_EVENT_MSG_MID, BLACKBOX_EVENT_MSG_LIMIT);
    }

    return status;
}

/* (17.4) The save-error event is special, see WatchForTrigger, so we need
 * to recognise our own events among everyone's. The system knows us by a
 * name chosen in the startup script, not by anything in our code. */
static void BLACKBOX_RememberOwnName(void)
{
    CFE_ES_AppId_t id;

    if (CFE_ES_GetAppID(&id) != CFE_SUCCESS
        || CFE_ES_GetAppName(BLACKBOX_Data.AppName, id, sizeof(BLACKBOX_Data.AppName)) != CFE_SUCCESS)
    {
        BLACKBOX_Data.AppName[0] = '\0'; /* unknown: nothing will match it */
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
    BLACKBOX_RememberOwnName();

    status = CFE_EVS_Register(NULL, 0, CFE_EVS_EventFilter_BINARY);
    if (status != CFE_SUCCESS)
    {
        /* EVS itself is not working, so an event would go nowhere. The
         * system log is the one place that is always there. */
        CFE_ES_WriteToSysLog("BLACKBOX: could not register with EVS, 0x%08lX\n", (unsigned long)status);
        return status;
    }

    status = BLACKBOX_CreatePipe();
    if (status != CFE_SUCCESS)
    {
        return status;
    }

    status = BLACKBOX_SetupTable();
    if (status != CFE_SUCCESS)
    {
        return status;
    }

    /* (8.8) Housekeeping starts life as an empty packet with the right ID
     * and size. MSG_Init fills in the header once, and we only change the
     * payload afterwards. */
    CFE_MSG_Init(CFE_MSG_PTR(BLACKBOX_Data.HkTlm.TelemetryHeader),
                 CFE_SB_ValueToMsgId(BLACKBOX_HK_TLM_MID),
                 sizeof(BLACKBOX_Data.HkTlm));

    status = BLACKBOX_SubscribeAll();
    if (status != CFE_SUCCESS)
    {
        return status;
    }

    CFE_EVS_SendEvent(BLACKBOX_INIT_INF_EID, CFE_EVS_EventType_INFORMATION, "Black Box started");
    return CFE_SUCCESS;
}

/* (16.3) How do we know what we never received? The sender numbers every
 * message of one kind 0, 1, 2 ... in order (the "sequence count" in the
 * header). If we see 41 and then 44, two messages were lost on the way to
 * us. The count is only 14 bits wide and wraps, so the subtraction is masked
 * to keep the answer right across the wrap. */
static void BLACKBOX_CountDropped(const CFE_SB_Buffer_t *buf)
{
    CFE_MSG_SequenceCount_t seq = 0;

    if (CFE_MSG_GetSequenceCount(&buf->Msg, &seq) != CFE_SUCCESS)
    {
        return;
    }

    /* (16.4) The very first message has nothing to compare with. */
    if (BLACKBOX_Data.HaveSequence)
    {
        BLACKBOX_Data.EventsDropped += (uint32)((seq - BLACKBOX_Data.LastSequence - 1) & 0x3FFF);
    }
    BLACKBOX_Data.LastSequence = seq;
    BLACKBOX_Data.HaveSequence = true;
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

/* (8.10) One pipe now carries two kinds of traffic. The message ID tells
 * them apart: events are recorded, everything else is an order. Splitting
 * this out of the main loop keeps both short (Power of 10 rule 4, JPL rule
 * 25: a function should fit on one printed page, about 60 lines). */
static void BLACKBOX_HandleMessage(const CFE_SB_Buffer_t *buf)
{
    CFE_SB_MsgId_t    id = CFE_SB_INVALID_MSG_ID;
    BLACKBOX_Record_t rec;

    if (CFE_MSG_GetMsgId(&buf->Msg, &id) != CFE_SUCCESS)
    {
        BLACKBOX_Data.ErrorCounter++;
        return;
    }

    if (CFE_SB_MsgIdToValue(id) != CFE_EVS_LONG_EVENT_MSG_MID)
    {
        BLACKBOX_ProcessCommand(buf);
        return;
    }

    BLACKBOX_CountDropped(buf);
    BLACKBOX_Decode(buf, &rec);
    BLACKBOX_Data.EventsSeen++;
    if (!BLACKBOX_Data.Frozen && BLACKBOX_ShouldRecord(&rec))
    {
        uint32 seq = BLACKBOX_LIB_Add(&rec);

        BLACKBOX_WatchForTrigger(&rec, seq);
    }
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
        /* (12.1) Tables are never changed behind our back. The ground can
         * load a new one, but it only becomes active when we call Manage, at a
         * moment we choose. This is where the validation function runs too. */
        CFE_TBL_Manage(BLACKBOX_Data.ConfigHandle);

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
            BLACKBOX_HandleMessage(buf);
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
