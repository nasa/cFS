#include "analyzer_app.h"
#include "analyzer_eventids.h"

/* (D5.7) The same habit as in Black Box: check how long the command is before
 * looking at anything inside it. */
static bool ANALYZER_LengthIsOk(const CFE_SB_Buffer_t *buf, size_t expected)
{
    CFE_MSG_Size_t actual = 0;

    if (CFE_MSG_GetSize(&buf->Msg, &actual) != CFE_SUCCESS || actual != expected)
    {
        CFE_EVS_SendEvent(ANALYZER_LEN_ERR_EID,
                          CFE_EVS_EventType_ERROR,
                          "Analyzer: bad command length, got %u bytes, expected %u",
                          (unsigned)actual,
                          (unsigned)expected);
        ANALYZER_Data.ErrorCounter++;
        return false;
    }
    return true;
}

static void ANALYZER_Noop(const CFE_SB_Buffer_t *buf)
{
    if (ANALYZER_LengthIsOk(buf, sizeof(ANALYZER_NoArgsCmd_t)))
    {
        ANALYZER_Data.CommandCounter++;
        CFE_EVS_SendEvent(ANALYZER_NOOP_INF_EID, CFE_EVS_EventType_INFORMATION, "Analyzer: no-op command");
    }
}

/* (D5.8) Rust fills in the summary, C decides what to say about it. The
 * summary is on our stack because it is only 32 bytes. */
static void ANALYZER_Analyze(const CFE_SB_Buffer_t *buf)
{
    ANALYZER_Summary_t summary;
    int32              status;

    if (!ANALYZER_LengthIsOk(buf, sizeof(ANALYZER_NoArgsCmd_t)))
    {
        return;
    }

    status = analyzer_analyze(ANALYZER_Data.Snapshot, BLACKBOX_LIB_CAPACITY, &ANALYZER_Data.Rules, &summary);
    if (status == ANALYZER_OK)
    {
        ANALYZER_Data.CommandCounter++;
        /* (D5.9) With no errors there is no "worst" app, and a line saying
         * "most from  (0)" would only confuse. */
        if (summary.Errors == 0)
        {
            CFE_EVS_SendEvent(ANALYZER_REPORT_INF_EID,
                              CFE_EVS_EventType_INFORMATION,
                              "Analyzer: %u records, no errors",
                              (unsigned)summary.Records);
        }
        else
        {
            CFE_EVS_SendEvent(ANALYZER_REPORT_INF_EID,
                              CFE_EVS_EventType_INFORMATION,
                              "Analyzer: %u records, %u errors, most from %s (%u), trouble began at #%u",
                              (unsigned)summary.Records,
                              (unsigned)summary.Errors,
                              summary.WorstApp,
                              (unsigned)summary.WorstErrors,
                              (unsigned)summary.TriggerSequence);
        }

        /* (D6.4) A pattern is only worth a line when there is one. */
        if (summary.BurstCount > 0 || summary.RepeatCount > 0)
        {
            CFE_EVS_SendEvent(ANALYZER_FINDING_INF_EID,
                              CFE_EVS_EventType_INFORMATION,
                              "Analyzer: burst of %u from %s, event %u from %s seen %u times",
                              (unsigned)summary.BurstCount,
                              summary.BurstApp,
                              (unsigned)summary.RepeatEvent,
                              summary.RepeatApp,
                              (unsigned)summary.RepeatCount);
        }
    }
    else
    {
        ANALYZER_Data.ErrorCounter++;
        CFE_EVS_SendEvent(ANALYZER_REPORT_ERR_EID,
                          CFE_EVS_EventType_ERROR,
                          "Analyzer: analysis failed, %d",
                          (int)status);
    }
}

void ANALYZER_ProcessCommand(const CFE_SB_Buffer_t *buf)
{
    CFE_MSG_FcnCode_t code = 0;

    if (CFE_MSG_GetFcnCode(&buf->Msg, &code) != CFE_SUCCESS)
    {
        ANALYZER_Data.ErrorCounter++;
        return;
    }

    switch (code)
    {
        case ANALYZER_NOOP_CC:
            ANALYZER_Noop(buf);
            break;
        case ANALYZER_ANALYZE_CC:
            ANALYZER_Analyze(buf);
            break;
        default:
            ANALYZER_Data.ErrorCounter++;
            CFE_EVS_SendEvent(ANALYZER_CC_ERR_EID,
                              CFE_EVS_EventType_ERROR,
                              "Analyzer: unknown command code %d",
                              (int)code);
            break;
    }
}
