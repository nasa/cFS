#include "blackbox_app.h"
#include "blackbox_eventids.h"

/* (11.6) cFE calls this before it accepts a new table, from a file or from
 * the ground. Say no, and the old table stays in use. Everything that
 * could make us misbehave later should be refused here. */
int32 BLACKBOX_ValidateConfig(void *table)
{
    const BLACKBOX_Config_t *cfg = table;

    /* (11.7) JPL rule 15: a function checks its parameters before it uses
     * them. The table service is our caller here and should never pass NULL,
     * but it costs one line to find out. */
    if (cfg == NULL)
    {
        return CFE_STATUS_VALIDATION_FAILURE;
    }

    if (cfg->MinType < 1 || cfg->MinType > 4 || cfg->TriggerType < 1 || cfg->TriggerType > 4)
    {
        return CFE_STATUS_VALIDATION_FAILURE;
    }

    /* (11.8) Keep the number small enough that a capture fits in the ring. */
    if (cfg->PostTrigger > 64)
    {
        return CFE_STATUS_VALIDATION_FAILURE;
    }

    /* (11.9) The name must end with a zero inside its own array. Otherwise
     * strcmp-style code would read on into whatever comes next in memory. */
    if (memchr(cfg->IgnoreApp, '\0', sizeof(cfg->IgnoreApp)) == NULL)
    {
        return CFE_STATUS_VALIDATION_FAILURE;
    }

    return CFE_SUCCESS;
}

/* (11.10) Look at the table for one decision, then hand it back. While we
 * hold the address, cFE will not swap the table under our feet. */
bool BLACKBOX_ShouldRecord(const BLACKBOX_Record_t *rec)
{
    BLACKBOX_Config_t *cfg  = NULL;
    bool               keep = true;

    if (rec == NULL)
    {
        return false;
    }

    /* (11.11) Negative means failure. A positive "info" status just says the
     * table was updated since last time, and the address is still good. */
    if ((int32)CFE_TBL_GetAddress((void **)&cfg, BLACKBOX_Data.ConfigHandle) < 0)
    {
        return true; /* with no settings, recording too much beats recording nothing */
    }

    if (rec->Type < cfg->MinType)
    {
        keep = false;
    }
    else if (cfg->IgnoreApp[0] != '\0' && strncmp(rec->App, cfg->IgnoreApp, sizeof(rec->App)) == 0)
    {
        keep = false;
    }

    CFE_TBL_ReleaseAddress(BLACKBOX_Data.ConfigHandle);
    return keep;
}
