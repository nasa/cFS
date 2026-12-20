#include "blackbox_app.h"

void BLACKBOX_AppMain(void)
{
    /* (2.4) ES wants to know if we are still alive. Every app keeps its status
     * in a variable and hands a pointer to CFE_ES_RunLoop. If anything sets it
     * to something other than "run", the loop ends. */
    uint32 run_status = CFE_ES_RunStatus_APP_RUN;

    OS_printf("BLACKBOX: started\n");

    /* (2.5) Sleep a second per turn so we do not spin the CPU. We will replace
     * this with waiting for messages in the next chapter. (JPL rule 7 says a
     * delay must never be used to wait for another task, "it should be done
     * by now" is how races are born. Using one only to avoid a busy loop,
     * as here, is fine.)
     *
     * (2.6) Power of 10 rule 2 and JPL rule 3 say every loop needs a fixed
     * upper bound, and this one has none. It is the one loop the rules allow
     * to run forever, because a task's main loop lives as long as the app.
     * What keeps it safe is that ES can end it from outside: CFE_ES_RunLoop
     * returns false as soon as the run status changes. */
    while (CFE_ES_RunLoop(&run_status))
    {
        OS_TaskDelay(1000);
    }

    /* (2.7) Tell ES why we left, so that it knows we went on purpose and can
     * clean up after the app. */
    CFE_ES_ExitApp(run_status);
}
