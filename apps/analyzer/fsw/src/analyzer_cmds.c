#include "analyzer_app.h"
#include "analyzer_eventids.h"

/* (D5.6) The same habit as in Black Box: check how long the command is before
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

/* (D5.7) Rust fills in the summary, C decides what to say about it. The
 * summary is on our stack because it is only 96 bytes. (D10.10) Two things start
 * an analysis now, a command and a hint from Black Box, so the work moved out
 * of the command handler. "skip_sequence" is passed on to Rust, see there. */
void ANALYZER_RunAnalysis(uint32 skip_sequence)
{
    ANALYZER_Summary_t summary;
    int32              status;

    /* (D9.7) Fresh copy of the rules for every analysis. */
    if (!ANALYZER_ReadRules(&ANALYZER_Data.Rules))
    {
        ANALYZER_Data.ErrorCounter++;
        CFE_EVS_SendEvent(ANALYZER_TBL_ERR_EID, CFE_EVS_EventType_ERROR, "Analyzer: cannot read the rules table");
        return;
    }

    status =
        analyzer_analyze(ANALYZER_Data.Snapshot, BLACKBOX_LIB_CAPACITY, &ANALYZER_Data.Rules, skip_sequence, &summary);
    if (status != ANALYZER_OK)
    {
        ANALYZER_Data.ErrorCounter++;
        CFE_EVS_SendEvent(ANALYZER_REPORT_ERR_EID,
                          CFE_EVS_EventType_ERROR,
                          "Analyzer: analysis failed, %d",
                          (int)status);
        return;
    }

    ANALYZER_Data.Analyses++;
    if (summary.TriggerSequence != 0)
    {
        ANALYZER_Data.Incidents++;
        ANALYZER_Data.LastIncident = summary.TriggerSequence;
        ANALYZER_Data.LastReport   = summary.Report;
    }

    /* (D5.9) With no errors there is no "worst" app and no trigger, and a line
     * saying "most from  (0), trouble began at #0" would only confuse.
     * (D10.11) Errors and the trigger go together: where there is one
     * there is the other, so the one test is enough. */
    if (summary.Errors == 0)
    {
        CFE_EVS_SendEvent(ANALYZER_REPORT_INF_EID,
                          CFE_EVS_EventType_INFORMATION,
                          "Analyzer: %u records, no errors",
                          (unsigned)summary.Records);
        return;
    }

    CFE_EVS_SendEvent(ANALYZER_REPORT_INF_EID,
                      CFE_EVS_EventType_INFORMATION,
                      "Analyzer: %u records, %u errors, most from %s (%u), trouble began at #%u",
                      (unsigned)summary.Records,
                      (unsigned)summary.Errors,
                      summary.WorstApp,
                      (unsigned)summary.WorstErrors,
                      (unsigned)summary.TriggerSequence);
}

static void ANALYZER_Analyze(const CFE_SB_Buffer_t *buf)
{
    if (ANALYZER_LengthIsOk(buf, sizeof(ANALYZER_NoArgsCmd_t)))
    {
        ANALYZER_Data.CommandCounter++;
        ANALYZER_RunAnalysis(0);
    }
}

/* (D10.12) Fill in the housekeeping packet and send it. The numbers are
 * copied one by one, not memcpy'd from the app's data, so that what the
 * ground sees is what we chose to show. */
void ANALYZER_SendHk(void)
{
    ANALYZER_HkPayload_t *hk = &ANALYZER_Data.HkTlm.Payload;

    hk->CommandCounter = ANALYZER_Data.CommandCounter;
    hk->ErrorCounter   = ANALYZER_Data.ErrorCounter;
    hk->Analyses       = ANALYZER_Data.Analyses;
    hk->Incidents      = ANALYZER_Data.Incidents;
    hk->LastIncident   = ANALYZER_Data.LastIncident;
    hk->LastReport     = ANALYZER_Data.LastReport;

    CFE_SB_TimeStampMsg(CFE_MSG_PTR(ANALYZER_Data.HkTlm.TelemetryHeader));
    CFE_SB_TransmitMsg(CFE_MSG_PTR(ANALYZER_Data.HkTlm.TelemetryHeader), true);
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
