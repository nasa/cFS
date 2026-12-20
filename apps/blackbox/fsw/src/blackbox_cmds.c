#include "blackbox_app.h"
#include "blackbox_eventids.h"

/* (8.11) Never trust the ground, or a bug in another app, to send the right
 * number of bytes. If the size is wrong we do not look at the contents at
 * all, because we would be reading memory that is not ours. */
static bool BLACKBOX_LengthIsOk(const CFE_SB_Buffer_t *buf, size_t expected)
{
    CFE_MSG_Size_t actual = 0;

    /* (8.12) JPL rule 15 asks every function to check what it is given before
     * using it. For a command, that means size first, contents second.
     * JPL rule 14 asks for the result of GetSize to be checked too. */
    if (CFE_MSG_GetSize(&buf->Msg, &actual) != CFE_SUCCESS || actual != expected)
    {
        CFE_EVS_SendEvent(BLACKBOX_LEN_ERR_EID,
                          CFE_EVS_EventType_ERROR,
                          "Black Box: bad command length, got %u bytes, expected %u",
                          (unsigned)actual,
                          (unsigned)expected);
        BLACKBOX_Data.ErrorCounter++;
        return false;
    }
    return true;
}

static void BLACKBOX_Noop(const CFE_SB_Buffer_t *buf)
{
    if (BLACKBOX_LengthIsOk(buf, sizeof(BLACKBOX_NoArgsCmd_t)))
    {
        BLACKBOX_Data.CommandCounter++;
        CFE_EVS_SendEvent(BLACKBOX_NOOP_INF_EID, CFE_EVS_EventType_INFORMATION, "Black Box: no-op command");
    }
}

static void BLACKBOX_ResetCounters(const CFE_SB_Buffer_t *buf)
{
    if (BLACKBOX_LengthIsOk(buf, sizeof(BLACKBOX_NoArgsCmd_t)))
    {
        BLACKBOX_Data.CommandCounter = 0;
        BLACKBOX_Data.ErrorCounter   = 0;
        CFE_EVS_SendEvent(BLACKBOX_RESET_INF_EID, CFE_EVS_EventType_INFORMATION, "Black Box: counters reset");
    }
}

/* (10.4) Clear, Freeze and Resume are three tiny commands with the same
 * shape, so they share one body: check the length, do one thing, report it. */
static void BLACKBOX_Clear(const CFE_SB_Buffer_t *buf)
{
    if (BLACKBOX_LengthIsOk(buf, sizeof(BLACKBOX_NoArgsCmd_t)))
    {
        BLACKBOX_LIB_Clear();
        BLACKBOX_Data.CommandCounter++;
        CFE_EVS_SendEvent(BLACKBOX_CLEAR_INF_EID, CFE_EVS_EventType_INFORMATION, "Black Box: recording cleared");
    }
}

/* (10.5) Why freeze? After a fault, the last thing you want is for the
 * evidence to be pushed out of the ring by the events the fault causes. */
static void BLACKBOX_SetFrozen(const CFE_SB_Buffer_t *buf, bool frozen)
{
    if (BLACKBOX_LengthIsOk(buf, sizeof(BLACKBOX_NoArgsCmd_t)))
    {
        BLACKBOX_Data.Frozen = frozen;
        BLACKBOX_Data.CommandCounter++;
        CFE_EVS_SendEvent(frozen ? BLACKBOX_FREEZE_INF_EID : BLACKBOX_RESUME_INF_EID,
                          CFE_EVS_EventType_INFORMATION,
                          frozen ? "Black Box: recording frozen" : "Black Box: recording resumed");
    }
}

/* (13.4) The file name comes from outside, so it gets the same suspicion as
 * a length does: it must end inside its array before anyone reads it as a
 * string. Whether the path is acceptable is for the save code to say. */
static void BLACKBOX_Save(const CFE_SB_Buffer_t *buf)
{
    const BLACKBOX_SaveCmd_t *cmd = (const BLACKBOX_SaveCmd_t *)buf;
    int32                     status;

    if (!BLACKBOX_LengthIsOk(buf, sizeof(BLACKBOX_SaveCmd_t)))
    {
        return;
    }

    if (memchr(cmd->Filename, '\0', sizeof(cmd->Filename)) == NULL)
    {
        CFE_EVS_SendEvent(BLACKBOX_SAVE_ERR_EID, CFE_EVS_EventType_ERROR, "Black Box: file name is not terminated");
        BLACKBOX_Data.ErrorCounter++;
        return;
    }

    status = BLACKBOX_SaveToFile(cmd->Filename, 0);
    if (status != OS_SUCCESS)
    {
        CFE_EVS_SendEvent(BLACKBOX_SAVE_ERR_EID,
                          CFE_EVS_EventType_ERROR,
                          "Black Box: cannot save to '%s', %d",
                          cmd->Filename,
                          (int)status);
        BLACKBOX_Data.ErrorCounter++;
        return;
    }

    BLACKBOX_Data.CommandCounter++;
    CFE_EVS_SendEvent(BLACKBOX_SAVE_INF_EID,
                      CFE_EVS_EventType_INFORMATION,
                      "Black Box: saved %u records to '%s'",
                      (unsigned)BLACKBOX_LIB_Count(),
                      cmd->Filename);
}

/* (8.13) Housekeeping goes out whenever somebody asks for it. Once the
 * scheduler knows about us (the next step) it asks every five seconds;
 * until then we can ask by hand. */
static void BLACKBOX_SendHousekeeping(const CFE_SB_Buffer_t *buf)
{
    if (BLACKBOX_LengthIsOk(buf, sizeof(BLACKBOX_NoArgsCmd_t)))
    {
        BLACKBOX_HkPayload_t *hk = &BLACKBOX_Data.HkTlm.Payload;

        hk->CommandCounter = BLACKBOX_Data.CommandCounter;
        hk->ErrorCounter   = BLACKBOX_Data.ErrorCounter;
        hk->RecordCount    = (uint16)BLACKBOX_LIB_Count();
        hk->EventsSeen     = BLACKBOX_Data.EventsSeen;
        hk->Frozen         = BLACKBOX_Data.Frozen;
        hk->AutoSaves      = BLACKBOX_Data.AutoSaves;
        hk->EventsDropped  = BLACKBOX_Data.EventsDropped;

        /* (8.14) Timestamp it, then put it on the bus. TransmitMsg copies the
         * data, so reusing the same struct next time is fine. */
        CFE_SB_TimeStampMsg(CFE_MSG_PTR(BLACKBOX_Data.HkTlm.TelemetryHeader));
        CFE_SB_TransmitMsg(CFE_MSG_PTR(BLACKBOX_Data.HkTlm.TelemetryHeader), true);
    }
}

static void BLACKBOX_ProcessGroundCommand(const CFE_SB_Buffer_t *buf)
{
    CFE_MSG_FcnCode_t code = 0;

    if (CFE_MSG_GetFcnCode(&buf->Msg, &code) != CFE_SUCCESS)
    {
        BLACKBOX_Data.ErrorCounter++;
        return;
    }

    switch (code)
    {
        case BLACKBOX_NOOP_CC:
            BLACKBOX_Noop(buf);
            break;
        case BLACKBOX_RESET_COUNTERS_CC:
            BLACKBOX_ResetCounters(buf);
            break;
        case BLACKBOX_SAVE_CC:
            BLACKBOX_Save(buf);
            break;
        case BLACKBOX_CLEAR_CC:
            BLACKBOX_Clear(buf);
            break;
        case BLACKBOX_FREEZE_CC:
            BLACKBOX_SetFrozen(buf, true);
            break;
        case BLACKBOX_RESUME_CC:
            BLACKBOX_SetFrozen(buf, false);
            break;
        default:
            /* (8.15) An unknown code is an error, and it is counted as one. */
            CFE_EVS_SendEvent(BLACKBOX_CC_ERR_EID,
                              CFE_EVS_EventType_ERROR,
                              "Black Box: unknown command code %d",
                              (int)code);
            BLACKBOX_Data.ErrorCounter++;
            break;
    }
}

void BLACKBOX_ProcessCommand(const CFE_SB_Buffer_t *buf)
{
    CFE_SB_MsgId_t id = CFE_SB_INVALID_MSG_ID;

    if (CFE_MSG_GetMsgId(&buf->Msg, &id) != CFE_SUCCESS)
    {
        BLACKBOX_Data.ErrorCounter++;
        return;
    }

    switch (CFE_SB_MsgIdToValue(id))
    {
        case BLACKBOX_CMD_MID:
            BLACKBOX_ProcessGroundCommand(buf);
            break;
        case BLACKBOX_SEND_HK_MID:
            BLACKBOX_SendHousekeeping(buf);
            break;
        default:
            CFE_EVS_SendEvent(BLACKBOX_MID_ERR_EID,
                              CFE_EVS_EventType_ERROR,
                              "Black Box: unexpected message ID 0x%X",
                              (unsigned)CFE_SB_MsgIdToValue(id));
            BLACKBOX_Data.ErrorCounter++;
            break;
    }
}
