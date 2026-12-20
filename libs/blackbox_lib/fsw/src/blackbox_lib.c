#include "blackbox_lib.h"

int32 BLACKBOX_LIB_Init(void)
{
    /* (1.4) OS_printf goes to the console only. Good enough until the app
     * exists and can send proper events. */
    OS_printf("BLACKBOX_LIB: loaded\n");

    return CFE_SUCCESS;
}
