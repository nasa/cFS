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

/* (13.6) First version: open a file, and write every record into it, oldest
 * first, exactly as it sits in memory. It is the quickest thing that could
 * work. We will see in a moment why it is not good enough. */
int32 BLACKBOX_SaveToFile(const char *name)
{
    osal_id_t         fd;
    BLACKBOX_Record_t rec;
    uint32            count = BLACKBOX_LIB_Count();
    uint32            i;
    int32             status;

    if (name == NULL || !BLACKBOX_NameIsAllowed(name))
    {
        return OS_ERR_INVALID_ARGUMENT;
    }

    /* (13.7) CREATE makes the file if it is missing, TRUNCATE empties it if it
     * is there. Together they mean "start a fresh file with this name". */
    status = OS_OpenCreate(&fd, name, OS_FILE_FLAG_CREATE | OS_FILE_FLAG_TRUNCATE, OS_WRITE_ONLY);
    if (status != OS_SUCCESS)
    {
        return status;
    }

    /* (13.8) The bound is the number of records, which is at most the size
     * of the ring, so this loop cannot run away (Power of 10 rule 2,
     * JPL rule 3). Every write is checked; disks fill up. */
    for (i = 0; i < count && status == OS_SUCCESS; i++)
    {
        if (BLACKBOX_LIB_Get(i, &rec))
        {
            status = OS_write(fd, &rec, sizeof(rec));
            if (status == (int32)sizeof(rec))
            {
                status = OS_SUCCESS;
            }
        }
    }

    (void)OS_close(fd);

    /* (13.9) Do not leave half a recording behind looking like a whole one.
     * The name passed the check above, so this file lives in our own
     * directory and removing it cannot hurt anything else. */
    if (status != OS_SUCCESS)
    {
        (void)OS_remove(name);
    }
    return status;
}
