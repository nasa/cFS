#include "analyzer_app.h"
#include <stddef.h>
#include "analyzer_core.h"
#include "analyzer_eventids.h"

/* (D1.6) The one global of the app. Everything the app remembers lives in
 * this struct, defined in analyzer_app.h, exactly as in Black Box (chapter C4). */
ANALYZER_Data_t ANALYZER_Data;

static void ANALYZER_RememberOwnName(void)
{
    CFE_ES_AppId_t id;

    if (CFE_ES_GetAppID(&id) != CFE_SUCCESS
        || CFE_ES_GetAppName(ANALYZER_Data.OwnName, id, sizeof(ANALYZER_Data.OwnName)) != CFE_SUCCESS)
    {
        ANALYZER_Data.OwnName[0] = '\0';
    }
}

static int32 ANALYZER_Init(void)
{
    int32 status;

    /* (D1.7) Zero everything first. Later the struct will hold a 12 kilobyte
     * copy of Black Box's records, and Rust will read from it, so "everything
     * starts as zero" is a promise we will lean on. */
    memset(&ANALYZER_Data, 0, sizeof(ANALYZER_Data));
    ANALYZER_Data.RunStatus = CFE_ES_RunStatus_APP_RUN;

    /* (D8.2) The Analyzer's own events must never count as trouble, see
     * is_trouble in analysis.rs. The system knows us by the name in the
     * startup script, so we ask it. (D9.4) The rules table
     * fills the rest in, see ANALYZER_ReadRules. */
    ANALYZER_RememberOwnName();

    status = CFE_EVS_Register(NULL, 0, CFE_EVS_EventFilter_BINARY);
    if (status != CFE_SUCCESS)
    {
        CFE_ES_WriteToSysLog("ANALYZER: could not register with EVS, 0x%08lX\n", (unsigned long)status);
        return status;
    }

    /* (D1.8) A pipe is the mailbox the Software Bus delivers our messages
     * to, sixteen deep here (chapter C3). Nothing is subscribed to it yet,
     * so nothing will arrive until a later commit asks for messages. */
    status = CFE_SB_CreatePipe(&ANALYZER_Data.Pipe, 16, "ANALYZER_PIPE");
    if (status != CFE_SUCCESS)
    {
        CFE_EVS_SendEvent(ANALYZER_PIPE_ERR_EID,
                          CFE_EVS_EventType_ERROR,
                          "Analyzer: cannot create pipe, 0x%08lX",
                          (unsigned long)status);
        return status;
    }

    /* (D9.5) Register the rules table and load the default file. This is the
     * same two-step as in Black Box: registering says what the table looks
     * like, loading puts values in it. */
    status = CFE_TBL_Register(&ANALYZER_Data.RulesHandle,
                              "Rules",
                              sizeof(ANALYZER_Rules_t),
                              CFE_TBL_OPT_DEFAULT,
                              ANALYZER_ValidateRules);
    if (status == CFE_SUCCESS)
    {
        status = CFE_TBL_Load(ANALYZER_Data.RulesHandle, CFE_TBL_SRC_FILE, "/cf/analyzer_rules.tbl");
    }
    if (status != CFE_SUCCESS)
    {
        CFE_EVS_SendEvent(ANALYZER_TBL_ERR_EID,
                          CFE_EVS_EventType_ERROR,
                          "Analyzer: table setup failed, 0x%08lX",
                          (unsigned long)status);
        return status;
    }

    /* (D5.5) Orders from the ground arrive on this message ID. */
    status = CFE_SB_Subscribe(CFE_SB_ValueToMsgId(ANALYZER_CMD_MID), ANALYZER_Data.Pipe);
    if (status != CFE_SUCCESS)
    {
        CFE_EVS_SendEvent(ANALYZER_SUB_ERR_EID,
                          CFE_EVS_EventType_ERROR,
                          "Analyzer: cannot subscribe, 0x%08lX",
                          (unsigned long)status);
        return status;
    }

    /* (D3.2) Before anything reads a record through Rust, ask whether Rust
     * sees the same record as we do. If somebody changes the C struct and
     * forgets the Rust one, we stop at start-up with a clear message,
     * instead of reading garbage a week later. */
    if (!analyzer_layout_ok(sizeof(BLACKBOX_Record_t),
                            offsetof(BLACKBOX_Record_t, App),
                            offsetof(BLACKBOX_Record_t, Text)))
    {
        CFE_EVS_SendEvent(ANALYZER_LAYOUT_ERR_EID,
                          CFE_EVS_EventType_ERROR,
                          "Analyzer: C and Rust disagree about the Black Box record, not starting");
        return CFE_STATUS_EXTERNAL_RESOURCE_FAIL;
    }

    /* (D1.9) Black Box's library is loaded before any app starts, so its
     * ring is already there. Asking how many records it holds is the
     * smallest possible proof that we can reach it from this app. (D4.3) It
     * now goes through Rust, which fills our buffer and tells us how many. */
    /* (D2.3) analyzer_core_version is written in Rust, but from here it is
     * an ordinary function: the header declares it, the linker finds it in
     * the Rust library. Nothing in this line says which language answers. */
    /* (D1.10) The casts are there because printf-style formats are exact: %u
     * wants an unsigned int, and the cFS type uint32 is not guaranteed to be
     * one, so the compiler (with -Werror) refuses to guess that they match. */
    CFE_EVS_SendEvent(ANALYZER_INIT_INF_EID,
                      CFE_EVS_EventType_INFORMATION,
                      "Analyzer started, core version %u, Black Box holds %u records",
                      (unsigned)analyzer_core_version(),
                      (unsigned)analyzer_snapshot(ANALYZER_Data.Snapshot,
                                                  sizeof(ANALYZER_Data.Snapshot) / sizeof(ANALYZER_Data.Snapshot[0])));
    return CFE_SUCCESS;
}

void ANALYZER_AppMain(void)
{
    CFE_SB_Buffer_t *buf;
    int32            status;

    if (ANALYZER_Init() != CFE_SUCCESS)
    {
        ANALYZER_Data.RunStatus = CFE_ES_RunStatus_APP_ERROR;
    }

    /* (D1.6) The loop is the real one: it wakes once a second so ES can stop us. */
    while (CFE_ES_RunLoop(&ANALYZER_Data.RunStatus))
    {
        /* (D9.6) New rules only take effect here, never in the middle of an
         * analysis. Same rule as for Black Box's table. */
        CFE_TBL_Manage(ANALYZER_Data.RulesHandle);

        status = CFE_SB_ReceiveBuffer(&buf, ANALYZER_Data.Pipe, 1000);
        if (status == CFE_SUCCESS)
        {
            /* (D5.6) Only one message ID is subscribed so far, so everything
             * that arrives is a command. When a second one is added, this has to
             * look at the ID first, and a later commit does. */
            ANALYZER_ProcessCommand(buf);
        }
        else if (status != CFE_SB_TIME_OUT)
        {
            CFE_EVS_SendEvent(ANALYZER_PIPE_ERR_EID,
                              CFE_EVS_EventType_ERROR,
                              "Analyzer: pipe read failed, 0x%08lX, app will exit",
                              (unsigned long)status);
            ANALYZER_Data.RunStatus = CFE_ES_RunStatus_APP_ERROR;
        }
    }

    CFE_ES_ExitApp(ANALYZER_Data.RunStatus);
}
