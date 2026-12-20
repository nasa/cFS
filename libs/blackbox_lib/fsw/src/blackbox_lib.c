#include "blackbox_lib.h"

/* (7.6) A ring buffer. "Head" is where the next record goes, "Used" is how
 * many are valid. When the ring is full the head runs into the oldest record
 * and simply overwrites it, so the newest events always survive. The array
 * has a fixed size, never grows and is never freed: Power of 10 rule 3,
 * JPL rule 5. */
static BLACKBOX_Record_t BLACKBOX_LIB_Ring[BLACKBOX_LIB_CAPACITY];
static uint32            BLACKBOX_LIB_Head;
static uint32            BLACKBOX_LIB_Used;
static uint32            BLACKBOX_LIB_NextSeq = 1;

/* (7.7) Two tasks will touch the ring: the app writes, and later another app
 * reads. Without a lock a reader could see a half-written record. */
static osal_id_t BLACKBOX_LIB_Mutex;

int32 BLACKBOX_LIB_Init(void)
{
    int32 status = OS_MutSemCreate(&BLACKBOX_LIB_Mutex, "BLACKBOX_MUTEX", 0);

    if (status != OS_SUCCESS)
    {
        /* (7.8) Events are not available this early, so use the system log. */
        CFE_ES_WriteToSysLog("BLACKBOX_LIB: cannot create mutex, %d\n", (int)status);
        return CFE_STATUS_EXTERNAL_RESOURCE_FAIL;
    }

    OS_printf("BLACKBOX_LIB: loaded\n");
    return CFE_SUCCESS;
}

/* (7.9) Taking a lock can fail too. If it does we must not touch the ring as
 * if we had it: that would be the very race the lock is there to prevent.
 * (Power of 10 rule 7, JPL rule 14.) */
static bool BLACKBOX_LIB_Lock(void)
{
    return OS_MutSemTake(BLACKBOX_LIB_Mutex) == OS_SUCCESS;
}

static void BLACKBOX_LIB_Unlock(void)
{
    /* (7.10) The result is cast to void on purpose. If giving back a lock
     * fails there is nothing sensible left to do, and JPL rule 14 wants us to
     * say so rather than leave the question open. */
    (void)OS_MutSemGive(BLACKBOX_LIB_Mutex);
}

/* (7.11) Where does the record that is "offset" steps after the oldest one
 * live? The oldest is "Used" steps behind the head. Adding the capacity
 * before the % keeps the number from going below zero, which for an
 * unsigned type would wrap around to something huge. One helper, used by
 * every reader, so the tricky arithmetic exists exactly once. */
static uint32 BLACKBOX_LIB_SlotOf(uint32 offset)
{
    return (BLACKBOX_LIB_Head + BLACKBOX_LIB_CAPACITY - BLACKBOX_LIB_Used + offset) % BLACKBOX_LIB_CAPACITY;
}

uint32 BLACKBOX_LIB_Add(const BLACKBOX_Record_t *rec)
{
    uint32 seq;

    if (rec == NULL || !BLACKBOX_LIB_Lock())
    {
        return 0;
    }

    /* (7.12) Zero means "no record" to the callers, so it is never handed
     * out. After 4 billion events the counter wraps, and we skip it. */
    seq = BLACKBOX_LIB_NextSeq++;
    if (BLACKBOX_LIB_NextSeq == 0)
    {
        BLACKBOX_LIB_NextSeq = 1;
    }

    BLACKBOX_LIB_Ring[BLACKBOX_LIB_Head]          = *rec;
    BLACKBOX_LIB_Ring[BLACKBOX_LIB_Head].Sequence = seq;

    /* (7.13) The % wraps the head back to 0 after the last slot. */
    BLACKBOX_LIB_Head = (BLACKBOX_LIB_Head + 1) % BLACKBOX_LIB_CAPACITY;
    if (BLACKBOX_LIB_Used < BLACKBOX_LIB_CAPACITY)
    {
        BLACKBOX_LIB_Used++;
    }

    BLACKBOX_LIB_Unlock();
    return seq;
}

uint32 BLACKBOX_LIB_Count(void)
{
    uint32 count = 0;

    if (BLACKBOX_LIB_Lock())
    {
        count = BLACKBOX_LIB_Used;
        BLACKBOX_LIB_Unlock();
    }
    return count;
}

bool BLACKBOX_LIB_Get(uint32 index, BLACKBOX_Record_t *out)
{
    bool found = false;

    if (out != NULL && BLACKBOX_LIB_Lock())
    {
        if (index < BLACKBOX_LIB_Used)
        {
            *out  = BLACKBOX_LIB_Ring[BLACKBOX_LIB_SlotOf(index)];
            found = true;
        }
        BLACKBOX_LIB_Unlock();
    }
    return found;
}

void BLACKBOX_LIB_Clear(void)
{
    if (BLACKBOX_LIB_Lock())
    {
        BLACKBOX_LIB_Head = 0;
        BLACKBOX_LIB_Used = 0;
        BLACKBOX_LIB_Unlock();
    }
}

/* (14.10) Why not just call Get in a loop? Because every call takes and gives
 * the lock separately. Between two calls another task can add a record, and
 * the oldest one falls off the end: index 5 now means a different record
 * than it did a moment ago. One lock held for the whole copy gives us a
 * snapshot that is consistent, even if it is a few milliseconds old. */
uint32 BLACKBOX_LIB_Copy(BLACKBOX_Record_t *dst, uint32 max)
{
    uint32 count = 0;
    uint32 i;

    if (dst == NULL || !BLACKBOX_LIB_Lock())
    {
        return 0;
    }

    count = (BLACKBOX_LIB_Used < max) ? BLACKBOX_LIB_Used : max;
    for (i = 0; i < count; i++)
    {
        dst[i] = BLACKBOX_LIB_Ring[BLACKBOX_LIB_SlotOf(i)];
    }

    BLACKBOX_LIB_Unlock();
    return count;
}
