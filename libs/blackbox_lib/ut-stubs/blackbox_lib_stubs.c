#include "blackbox_lib.h"
#include "utstubs.h"

/* (18.13) A stub has the same name and shape as the real function, but
 * does nothing except record that it was called. The tests of the app link
 * against these, so they can run without the real ring buffer at all. */
int32 BLACKBOX_LIB_Init(void)
{
    return UT_DEFAULT_IMPL(BLACKBOX_LIB_Init);
}

uint32 BLACKBOX_LIB_Add(const BLACKBOX_Record_t *rec)
{
    UT_Stub_RegisterContext(UT_KEY(BLACKBOX_LIB_Add), rec);
    return UT_DEFAULT_IMPL(BLACKBOX_LIB_Add);
}

uint32 BLACKBOX_LIB_Count(void)
{
    return UT_DEFAULT_IMPL(BLACKBOX_LIB_Count);
}

bool BLACKBOX_LIB_Get(uint32 index, BLACKBOX_Record_t *out)
{
    UT_Stub_RegisterContext(UT_KEY(BLACKBOX_LIB_Get), out);
    UT_Stub_RegisterContextGenericArg(UT_KEY(BLACKBOX_LIB_Get), index);
    return UT_DEFAULT_IMPL(BLACKBOX_LIB_Get);
}

uint32 BLACKBOX_LIB_Copy(BLACKBOX_Record_t *dst, uint32 max)
{
    UT_Stub_RegisterContext(UT_KEY(BLACKBOX_LIB_Copy), dst);
    UT_Stub_RegisterContextGenericArg(UT_KEY(BLACKBOX_LIB_Copy), max);
    return UT_DEFAULT_IMPL(BLACKBOX_LIB_Copy);
}

void BLACKBOX_LIB_Clear(void)
{
    UT_DEFAULT_IMPL(BLACKBOX_LIB_Clear);
}
