#include "analyzer_app.h"
#include "analyzer_eventids.h"

/* (D9.8) The table service calls this before it accepts new rules, from a
 * file or from the ground. The questions are Rust's: the checks are
 * ordinary logic with a list of reasons, which Rust writes more clearly than
 * C does. All we do is carry the answer back in cFE's words. */
int32 ANALYZER_ValidateRules(void *table)
{
    int32 reason = analyzer_rules_check(table);

    if (reason != ANALYZER_OK)
    {
        /* (D9.9) A bare "validation failed" tells the operator nothing. The
         * reason code is the number from rules.rs. */
        CFE_EVS_SendEvent(ANALYZER_RULES_ERR_EID,
                          CFE_EVS_EventType_ERROR,
                          "Analyzer: rules refused, reason %d",
                          (int)reason);
        return CFE_STATUS_VALIDATION_FAILURE;
    }
    return CFE_SUCCESS;
}

/* (D9.10) A private copy, as in Black Box: the table's address is held only
 * while we copy. If the table names no app to ignore, that app is us. */
bool ANALYZER_ReadRules(ANALYZER_Rules_t *copy)
{
    ANALYZER_Rules_t *rules = NULL;

    if (copy == NULL || (int32)CFE_TBL_GetAddress((void **)&rules, ANALYZER_Data.RulesHandle) < 0)
    {
        return false;
    }

    *copy = *rules;
    (void)CFE_TBL_ReleaseAddress(ANALYZER_Data.RulesHandle);

    if (copy->IgnoreApp[0] == '\0')
    {
        strncpy(copy->IgnoreApp, ANALYZER_Data.OwnName, sizeof(copy->IgnoreApp) - 1);
    }

    /* (D9.11) strncpy copies at most the number of bytes asked for and does
     * not always write a final zero. The name above was copied with one byte
     * to spare on purpose, but the last byte of the array still holds
     * whatever the table file had there. A table is data from outside, so we
     * make sure it ends in a zero here, once, instead of trusting it. */
    copy->IgnoreApp[sizeof(copy->IgnoreApp) - 1] = '\0';
    return true;
}
