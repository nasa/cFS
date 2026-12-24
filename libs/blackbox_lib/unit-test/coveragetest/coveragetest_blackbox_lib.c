#include "utassert.h"
#include "uttest.h"
#include "utstubs.h"
#include "cfe.h"

#include "blackbox_lib.h"

#define ADD_TEST(test) UtTest_Add((Test_##test), Setup, NULL, #test)

/* (18.3) A small helper, so each test reads as what it checks and not as
 * how a record is filled in. */
static BLACKBOX_Record_t MakeRecord(uint16 event_id)
{
    BLACKBOX_Record_t rec;

    memset(&rec, 0, sizeof(rec));
    rec.EventID = event_id;
    return rec;
}

static void Setup(void)
{
    UT_ResetState(0);

    /* (18.4) The ring is static data inside the library, so it survives from
     * one test to the next. Start each test empty. */
    BLACKBOX_LIB_Init();
    BLACKBOX_LIB_Clear();
}

static void Test_Init(void)
{
    UtAssert_INT32_EQ(BLACKBOX_LIB_Init(), CFE_SUCCESS);

    /* (18.5) Make the mutex creation fail, the way it would when the system
     * is out of them, and check that Init says so. */
    UT_SetDefaultReturnValue(UT_KEY(OS_MutSemCreate), OS_ERROR);
    UtAssert_INT32_EQ(BLACKBOX_LIB_Init(), CFE_STATUS_EXTERNAL_RESOURCE_FAIL);
}

static void Test_AddAndGet(void)
{
    BLACKBOX_Record_t rec = MakeRecord(7);
    BLACKBOX_Record_t out;
    uint32            first = BLACKBOX_LIB_Add(&rec);

    rec = MakeRecord(8);
    UtAssert_UINT32_EQ(BLACKBOX_LIB_Add(&rec), first + 1);

    UtAssert_UINT32_EQ(BLACKBOX_LIB_Count(), 2);
    UtAssert_True(BLACKBOX_LIB_Get(0, &out), "oldest exists");
    UtAssert_UINT32_EQ(out.EventID, 7);
    UtAssert_True(BLACKBOX_LIB_Get(1, &out), "newest exists");
    UtAssert_UINT32_EQ(out.EventID, 8);

    /* (18.6) Asking for a record that is not there must fail, not read junk. */
    UtAssert_True(!(BLACKBOX_LIB_Get(2, &out)), "nothing past the newest");
}

static void Test_Wraparound(void)
{
    BLACKBOX_Record_t rec;
    BLACKBOX_Record_t out;

    /* (18.7) 130 records into a ring of 128: the two oldest are overwritten,
     * so what we read back must start at event 2. This is the test that would
     * have caught a wrong "% capacity" in the first version. */
    for (uint16 i = 0; i < 130; i++)
    {
        rec = MakeRecord(i);
        (void)BLACKBOX_LIB_Add(&rec);
    }

    UtAssert_UINT32_EQ(BLACKBOX_LIB_Count(), 128);
    BLACKBOX_LIB_Get(0, &out);
    UtAssert_UINT32_EQ(out.EventID, 2);
    BLACKBOX_LIB_Get(127, &out);
    UtAssert_UINT32_EQ(out.EventID, 129);
}

static void Test_Copy(void)
{
    BLACKBOX_Record_t rec;
    BLACKBOX_Record_t out[4];

    for (uint16 i = 0; i < 6; i++)
    {
        rec = MakeRecord(i);
        (void)BLACKBOX_LIB_Add(&rec);
    }

    /* (18.8) A destination smaller than the recording gets the oldest
     * records that fit, and the count says how many that was. */
    UtAssert_UINT32_EQ(BLACKBOX_LIB_Copy(out, 4), 4);
    UtAssert_UINT32_EQ(out[0].EventID, 0);
    UtAssert_UINT32_EQ(out[3].EventID, 3);
}

static void Test_BadArguments(void)
{
    BLACKBOX_Record_t rec = MakeRecord(1);
    BLACKBOX_Record_t out[2];

    /* (18.9) JPL rule 15 says a function checks its parameters. A test is how
     * we prove it does: NULL must be refused, and must not crash. */
    UtAssert_UINT32_EQ(BLACKBOX_LIB_Add(NULL), 0);
    UtAssert_True(!(BLACKBOX_LIB_Get(0, NULL)), "NULL destination refused");
    UtAssert_UINT32_EQ(BLACKBOX_LIB_Copy(NULL, 4), 0);

    /* (18.10) A destination of size 0 is not an error, it just gets nothing. */
    (void)BLACKBOX_LIB_Add(&rec);
    UtAssert_UINT32_EQ(BLACKBOX_LIB_Copy(out, 0), 0);
}

static void Test_LockFailure(void)
{
    BLACKBOX_Record_t rec = MakeRecord(1);
    BLACKBOX_Record_t out;

    (void)BLACKBOX_LIB_Add(&rec);

    /* (18.11) JPL rule 14: if taking the lock fails, we must not touch the
     * ring anyway. Every call has to give up and report "nothing". */
    UT_SetDefaultReturnValue(UT_KEY(OS_MutSemTake), OS_ERROR);
    UtAssert_UINT32_EQ(BLACKBOX_LIB_Add(&rec), 0);
    UtAssert_UINT32_EQ(BLACKBOX_LIB_Count(), 0);
    UtAssert_True(!(BLACKBOX_LIB_Get(0, &out)), "no read without the lock");
    UtAssert_UINT32_EQ(BLACKBOX_LIB_Copy(&out, 1), 0);

    /* (18.12) The ring itself is untouched: with the lock back, the one
     * record we added earlier is still the only one. */
    UT_ResetState(UT_KEY(OS_MutSemTake));
    UtAssert_UINT32_EQ(BLACKBOX_LIB_Count(), 1);
}

static void Test_Clear(void)
{
    BLACKBOX_Record_t rec = MakeRecord(1);

    (void)BLACKBOX_LIB_Add(&rec);
    BLACKBOX_LIB_Clear();
    UtAssert_UINT32_EQ(BLACKBOX_LIB_Count(), 0);
}

void UtTest_Setup(void)
{
    ADD_TEST(Init);
    ADD_TEST(AddAndGet);
    ADD_TEST(Wraparound);
    ADD_TEST(Copy);
    ADD_TEST(BadArguments);
    ADD_TEST(LockFailure);
    ADD_TEST(Clear);
}
