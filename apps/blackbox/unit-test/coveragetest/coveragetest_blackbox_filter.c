#include "utassert.h"
#include "uttest.h"
#include "utstubs.h"

#include "blackbox_app.h"
#include "blackbox_eventids.h"

#define ADD_TEST(test) UtTest_Add((Test_##test), Setup, NULL, #test)

/* (19.3) blackbox_filter.c uses two things that live in other source files:
 * the app's global data, and the function that writes the file. We do not
 * want those files in this test, so we make small stand-ins here. The linker
 * is happy with them because they have the same names and shapes. */
BLACKBOX_Data_t BLACKBOX_Data;
static int      SaveCalls;
static uint32   SavedTrigger;

int32 BLACKBOX_SaveToFile(const char *name, uint32 trigger)
{
    (void)name;
    SaveCalls++;
    SavedTrigger = trigger;
    return OS_SUCCESS;
}

static BLACKBOX_Config_t Config;

/* (19.4) Whenever the code asks for the table's address, hand it ours. A
 * hook is a function the stub calls instead of just returning a number. We
 * need one because a stub's data buffer is used up by the first call, and
 * the code asks for the address again for every event. */
static int32 GetAddressHook(void *UserObj, int32 StubRetcode, uint32 CallCount, const UT_StubContext_t *Context)
{
    void **ptr = UT_Hook_GetArgValueByName(Context, "TblPtr", void **);

    *ptr = &Config;
    return StubRetcode;
}

static void Setup(void)
{
    UT_ResetState(0);
    memset(&BLACKBOX_Data, 0, sizeof(BLACKBOX_Data));
    SaveCalls = 0;

    /* (19.5) Good defaults, the same as the real table. */
    memset(&Config, 0, sizeof(Config));
    Config.MinType     = 2;
    Config.TriggerType = 3;
    Config.PostTrigger = 2;

    UT_SetHookFunction(UT_KEY(CFE_TBL_GetAddress), GetAddressHook, NULL);
}

static BLACKBOX_Record_t Rec(uint16 type, const char *app)
{
    BLACKBOX_Record_t rec;

    memset(&rec, 0, sizeof(rec));
    rec.Type = type;
    strncpy(rec.App, app, sizeof(rec.App) - 1);
    return rec;
}

static void Test_Validate(void)
{
    UtAssert_INT32_EQ(BLACKBOX_ValidateConfig(&Config), CFE_SUCCESS);

    Config.MinType = 0; /* severities start at 1 */
    UtAssert_INT32_EQ(BLACKBOX_ValidateConfig(&Config), CFE_STATUS_VALIDATION_FAILURE);
    Config.MinType = 5; /* and end at 4 */
    UtAssert_INT32_EQ(BLACKBOX_ValidateConfig(&Config), CFE_STATUS_VALIDATION_FAILURE);
    Config.MinType = 2;

    Config.PostTrigger = 65;
    UtAssert_INT32_EQ(BLACKBOX_ValidateConfig(&Config), CFE_STATUS_VALIDATION_FAILURE);
    Config.PostTrigger = 2;

    /* (19.6) The dangerous one: a name with no zero in it. */
    memset(Config.IgnoreApp, 'A', sizeof(Config.IgnoreApp));
    UtAssert_INT32_EQ(BLACKBOX_ValidateConfig(&Config), CFE_STATUS_VALIDATION_FAILURE);
}

static void Test_ShouldRecord(void)
{
    BLACKBOX_Record_t info  = Rec(2, "MD");
    BLACKBOX_Record_t debug = Rec(1, "MD");

    UtAssert_True(BLACKBOX_ShouldRecord(&info), "info is kept");
    UtAssert_True(!(BLACKBOX_ShouldRecord(&debug)), "debug is below the minimum");

    strcpy(Config.IgnoreApp, "MD");
    UtAssert_True(!(BLACKBOX_ShouldRecord(&info)), "an ignored app is dropped");

    /* (19.7) No table at all: keep everything. */
    UT_SetDefaultReturnValue(UT_KEY(CFE_TBL_GetAddress), CFE_TBL_ERR_UNREGISTERED);
    UtAssert_True(BLACKBOX_ShouldRecord(&debug), "without settings, keep it");
}

static void Test_Trigger(void)
{
    BLACKBOX_Record_t quiet = Rec(2, "MD");
    BLACKBOX_Record_t error = Rec(3, "CF");

    BLACKBOX_WatchForTrigger(&quiet, 10);
    UtAssert_UINT32_EQ(BLACKBOX_Data.TriggerSequence, 0);

    BLACKBOX_WatchForTrigger(&error, 11);
    UtAssert_UINT32_EQ(BLACKBOX_Data.TriggerSequence, 11);
    UtAssert_INT32_EQ(SaveCalls, 0);

    /* (19.8) PostTrigger is 2: the save happens on the second record after
     * the trigger, and not before. */
    BLACKBOX_WatchForTrigger(&quiet, 12);
    UtAssert_INT32_EQ(SaveCalls, 0);
    BLACKBOX_WatchForTrigger(&quiet, 13);
    UtAssert_INT32_EQ(SaveCalls, 1);
    UtAssert_UINT32_EQ(SavedTrigger, 11);
    UtAssert_UINT32_EQ(BLACKBOX_Data.TriggerSequence, 0);
    UtAssert_UINT32_EQ(BLACKBOX_Data.AutoSaves, 1);
}

static void Test_BadArguments(void)
{
    BLACKBOX_Record_t error = Rec(3, "CF");
    BLACKBOX_Config_t copy;

    /* (19.9) JPL rule 15 again: every function that takes a pointer must
     * survive being given NULL. Nothing here may crash, and nothing may start
     * a capture. */
    UtAssert_INT32_EQ(BLACKBOX_ValidateConfig(NULL), CFE_STATUS_VALIDATION_FAILURE);
    UtAssert_True(!(BLACKBOX_ShouldRecord(NULL)), "NULL record is not kept");
    UtAssert_True(!(BLACKBOX_ReadConfig(NULL)), "NULL destination refused");
    BLACKBOX_WatchForTrigger(NULL, 1);
    UtAssert_UINT32_EQ(BLACKBOX_Data.TriggerSequence, 0);

    /* (19.10) Sequence 0 is how the library says "I did not store it". An
     * error that was not even recorded must not start a capture. */
    BLACKBOX_WatchForTrigger(&error, 0);
    UtAssert_UINT32_EQ(BLACKBOX_Data.TriggerSequence, 0);

    /* (19.11) And a good call still works afterwards. */
    UtAssert_True(BLACKBOX_ReadConfig(&copy), "good call");
    UtAssert_UINT32_EQ(copy.PostTrigger, 2);
}

static void Test_OwnSaveErrorDoesNotTrigger(void)
{
    BLACKBOX_Record_t own   = Rec(3, "BLACKBOX");
    BLACKBOX_Record_t other = Rec(3, "CF");

    strcpy(BLACKBOX_Data.AppName, "BLACKBOX");

    /* (19.12) Our own "cannot save" error, event 14, is heard and ignored... */
    own.EventID = BLACKBOX_SAVE_ERR_EID;
    BLACKBOX_WatchForTrigger(&own, 5);
    UtAssert_UINT32_EQ(BLACKBOX_Data.TriggerSequence, 0);

    /* ...but the same severity from anyone else still starts a capture. */
    BLACKBOX_WatchForTrigger(&other, 6);
    UtAssert_UINT32_EQ(BLACKBOX_Data.TriggerSequence, 6);
}

void UtTest_Setup(void)
{
    ADD_TEST(Validate);
    ADD_TEST(ShouldRecord);
    ADD_TEST(Trigger);
    ADD_TEST(BadArguments);
    ADD_TEST(OwnSaveErrorDoesNotTrigger);
}
