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
int32 BLACKBOX_SaveToFile(const char *name, uint32 trigger)
{
    BLACKBOX_FileHeader_t header;
    osal_id_t             fd;
    int32                 status;
    uint32                count;

    if (name == NULL || !BLACKBOX_NameIsAllowed(name))
    {
        return OS_ERR_INVALID_ARGUMENT;
    }

    count = BLACKBOX_LIB_Copy(BLACKBOX_Snapshot, BLACKBOX_LIB_CAPACITY);

    /* (14.4) Zero the whole header first. Fields we forget to set, and any
     * padding the compiler adds, would otherwise carry whatever the stack
     * held before and leak into the file. */
    memset(&header, 0, sizeof(header));
    memcpy(header.Magic, BLACKBOX_FILE_MAGIC, sizeof(header.Magic));
    header.Version         = BLACKBOX_FILE_VERSION;
    header.RecordSize      = sizeof(BLACKBOX_Record_t);
    header.RecordCount     = count;
    header.TriggerSequence = trigger;
    header.Crc = CFE_ES_CalculateCRC(BLACKBOX_Snapshot, count * sizeof(BLACKBOX_Record_t), 0, CFE_MISSION_ES_CRC_16);

    status = OS_OpenCreate(&fd, name, OS_FILE_FLAG_CREATE | OS_FILE_FLAG_TRUNCATE, OS_WRITE_ONLY);
    if (status != OS_SUCCESS)
    {
        return status;
    }

    status = BLACKBOX_WriteAll(fd, &header, sizeof(header));

    /* (14.5) A recording can be empty, for instance right after a clear.
     * Asking OS_write to write zero bytes counts as an error, so we skip it. */
    if (status == OS_SUCCESS && count > 0)
    {
        status = BLACKBOX_WriteAll(fd, BLACKBOX_Snapshot, count * sizeof(BLACKBOX_Record_t));
    }

    (void)OS_close(fd);

    /* (14.6) Do not leave half a recording behind looking like a whole one.
     * The name passed the check above, so this file lives in our own
     * directory and removing it cannot hurt anything else. */
    if (status != OS_SUCCESS)
    {
        (void)OS_remove(name);
    }
    return status;
}
