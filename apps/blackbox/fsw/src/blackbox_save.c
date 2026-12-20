#include "blackbox_app.h"
#include "blackbox_eventids.h"

/* (13.5) A save command carries a name chosen by whoever sent it. If we
 * opened any name at all, one typo or one hostile packet could truncate the
 * flight software's own startup script. So the rule is: a save may only
 * create files under BLACKBOX_SAVE_DIR, and the name may not climb out of it
 * with "..". Checking input before using it is JPL rule 15. */
static bool BLACKBOX_NameIsAllowed(const char *name)
{
    return strncmp(name, BLACKBOX_SAVE_DIR, strlen(BLACKBOX_SAVE_DIR)) == 0 && strstr(name, "..") == NULL;
}

/* (14.1) The copy is far too big for the stack, which in cFS is only a few
 * tens of kilobytes per task, and a stack overflow is a crash with no
 * message. A static array lives in the app's own memory instead. It is safe
 * because only the one task in this app ever saves. Sizing it with the
 * library's own capacity means it can never be too small: a smaller copy
 * would silently lose the newest records. */
static BLACKBOX_Record_t BLACKBOX_Snapshot[BLACKBOX_LIB_CAPACITY];

/* (14.2) Write all of "len" bytes or say we could not. OS_write may write
 * less than asked without it being an error, a full disk looks like that. */
static int32 BLACKBOX_WriteAll(osal_id_t fd, const void *data, size_t len)
{
    int32 written = OS_write(fd, data, len);

    return (written == (int32)len) ? OS_SUCCESS : OS_ERROR;
}

/* (14.3) Version two: a header first, then the records. The header holds the
 * checksum of the records, so we compute it before we write anything. */
static void BLACKBOX_FillHeader(BLACKBOX_FileHeader_t *header, uint32 count, uint32 trigger)
{
    /* (14.4) Zero the whole header first. Fields we forget to set, and any
     * padding the compiler adds, would otherwise carry whatever the stack
     * held before and leak into the file. */
    memset(header, 0, sizeof(*header));
    memcpy(header->Magic, BLACKBOX_FILE_MAGIC, sizeof(header->Magic));
    header->Version         = BLACKBOX_FILE_VERSION;
    header->RecordSize      = sizeof(BLACKBOX_Record_t);
    header->RecordCount     = count;
    header->TriggerSequence = trigger;
    header->Crc = CFE_ES_CalculateCRC(BLACKBOX_Snapshot, count * sizeof(BLACKBOX_Record_t), 0, CFE_MISSION_ES_CRC_16);
}

static int32 BLACKBOX_WriteContents(osal_id_t fd, const BLACKBOX_FileHeader_t *header, uint32 count)
{
    int32 status = BLACKBOX_WriteAll(fd, header, sizeof(*header));

    /* (14.5) A recording can be empty, for instance right after a clear.
     * Asking OS_write to write zero bytes counts as an error, so we skip it. */
    if (status == OS_SUCCESS && count > 0)
    {
        status = BLACKBOX_WriteAll(fd, BLACKBOX_Snapshot, count * sizeof(BLACKBOX_Record_t));
    }
    return status;
}

/* (17.7) One place reports the outcome, so the manual command and the
 * automatic save can not disagree about what a failure looks like. The
 * ground sees it twice: as an event now, and as a status number in
 * housekeeping until the next save replaces it. */
static void BLACKBOX_ReportSave(int32 status, const char *name, uint32 count)
{
    BLACKBOX_Data.LastSaveStatus = status;
    if (status == OS_SUCCESS)
    {
        CFE_EVS_SendEvent(BLACKBOX_SAVE_INF_EID,
                          CFE_EVS_EventType_INFORMATION,
                          "Black Box: saved %u records to '%s'",
                          (unsigned)count,
                          name);
    }
    else
    {
        CFE_EVS_SendEvent(BLACKBOX_SAVE_ERR_EID,
                          CFE_EVS_EventType_ERROR,
                          "Black Box: cannot save to '%s', %d",
                          (name != NULL) ? name : "(null)",
                          (int)status);
    }
}

int32 BLACKBOX_SaveToFile(const char *name, uint32 trigger)
{
    BLACKBOX_FileHeader_t header;
    osal_id_t             fd;
    int32                 status;
    bool                  created = false;
    uint32                count;

    count = BLACKBOX_LIB_Copy(BLACKBOX_Snapshot, BLACKBOX_LIB_CAPACITY);
    BLACKBOX_FillHeader(&header, count, trigger);

    if (name == NULL || !BLACKBOX_NameIsAllowed(name))
    {
        status = OS_ERR_INVALID_ARGUMENT;
    }
    else
    {
        status = OS_OpenCreate(&fd, name, OS_FILE_FLAG_CREATE | OS_FILE_FLAG_TRUNCATE, OS_WRITE_ONLY);
    }

    if (status == OS_SUCCESS)
    {
        created = true;
        status  = BLACKBOX_WriteContents(fd, &header, count);
        (void)OS_close(fd);
    }

    /* (17.8) A half-written file is worse than none, because a reader might
     * trust it. But only remove what this call created: when the open itself
     * failed there is no file of ours, and deleting by name would hit
     * somebody else's. */
    if (status != OS_SUCCESS && created)
    {
        (void)OS_remove(name);
    }

    BLACKBOX_ReportSave(status, name, count);
    return status;
}
