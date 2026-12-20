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

/* (15.3) Take a private copy of the settings. Two places need them now, and
 * a copy means the table's address is held for a few instructions instead
 * of for a whole decision. */
bool BLACKBOX_ReadConfig(BLACKBOX_Config_t *copy)
{
    BLACKBOX_Config_t *cfg = NULL;

    if (copy == NULL)
    {
        return false;
    }

    /* (11.11) Negative means failure. A positive "info" status just says the
     * table was updated since last time, and the address is still good. */
    if ((int32)CFE_TBL_GetAddress((void **)&cfg, BLACKBOX_Data.ConfigHandle) < 0)
    {
        return false;
    }

    *copy = *cfg;
    (void)CFE_TBL_ReleaseAddress(BLACKBOX_Data.ConfigHandle);
    return true;
}

/* (11.10) Is this event worth keeping? */
bool BLACKBOX_ShouldRecord(const BLACKBOX_Record_t *rec)
{
    BLACKBOX_Config_t cfg;

    if (rec == NULL)
    {
        return false;
    }

    if (!BLACKBOX_ReadConfig(&cfg))
    {
        return true; /* with no settings, recording too much beats recording nothing */
    }

    if (rec->Type < cfg.MinType)
    {
        return false;
    }
    if (cfg.IgnoreApp[0] != '\0' && strncmp(rec->App, cfg.IgnoreApp, sizeof(rec->App)) == 0)
    {
        return false;
    }
    return true;
}

/* (15.4) The heart of the black box. A serious event does not save the file
 * right away: the events just after a fault are as useful as the ones before
 * it, so we keep recording for PostTrigger more records, then save. */
void BLACKBOX_WatchForTrigger(const BLACKBOX_Record_t *rec, uint32 sequence)
{
    BLACKBOX_Config_t cfg;
    char              name[OS_MAX_PATH_LEN];

    /* (15.5) Sequence 0 means the library refused the record. Nothing was
     * recorded, so there is nothing to count or to trigger on. */
    if (rec == NULL || sequence == 0 || !BLACKBOX_ReadConfig(&cfg))
    {
        return;
    }

    if (BLACKBOX_Data.TriggerSequence == 0)
    {
        /* (17.6) Our own "cannot save" error never starts a capture. If it
         * could, a full disk would go like this: save fails, the error event
         * is recorded, it triggers a save, which fails, which sends another
         * error event ... forever, one file attempt per turn of the loop. The
         * event is still recorded, it just is not a reason to save again. */
        if (rec->EventID == BLACKBOX_SAVE_ERR_EID && strncmp(rec->App, BLACKBOX_Data.AppName, sizeof(rec->App)) == 0)
        {
            return;
        }

        /* (15.6) Idle: is this record the one that starts a capture? */
        if (rec->Type < cfg.TriggerType)
        {
            return;
        }
        BLACKBOX_Data.TriggerSequence = sequence;
        BLACKBOX_Data.PostRemaining   = cfg.PostTrigger;
        CFE_EVS_SendEvent(BLACKBOX_TRIGGER_INF_EID,
                          CFE_EVS_EventType_INFORMATION,
                          "Black Box: trigger from %s event %u, saving after %u more records",
                          rec->App,
                          (unsigned)rec->EventID,
                          (unsigned)cfg.PostTrigger);
    }
    else if (BLACKBOX_Data.PostRemaining > 0)
    {
        /* (15.7) Capturing: count down. A second error in this window does not
         * start a new capture, it is simply part of this one. */
        BLACKBOX_Data.PostRemaining--;
    }

    if (BLACKBOX_Data.PostRemaining == 0)
    {
        /* (15.8) The name is built from the sequence number of the record that
         * caused the capture, so two captures never share a file. snprintf
         * cuts the text off instead of running past the array. */
        snprintf(name, sizeof(name), BLACKBOX_SAVE_DIR "bb_%06u.bin", (unsigned)BLACKBOX_Data.TriggerSequence);
        if (BLACKBOX_SaveToFile(name, BLACKBOX_Data.TriggerSequence) == OS_SUCCESS)
        {
            BLACKBOX_Data.AutoSaves++;
        }
        BLACKBOX_Data.TriggerSequence = 0;
    }
}
