#include "cfe_tbl_filedef.h"
#include "analyzer_core.h"

/* (D9.12) The default rules: an error is trouble, five of them from one app
 * within ten seconds is a burst, and the same event four times is a repeat.
 * An empty IgnoreApp means "ignore ourselves", see ANALYZER_ReadRules in
 * analyzer_rules.c. The build compiles this file, takes the bytes of the
 * variable and writes them into a table file (chapter C6 explains the macro
 * at the bottom). Changing a number here and rebuilding changes the
 * defaults. Changing a table while the system runs is done by loading a file. */
ANALYZER_Rules_t ANALYZER_Rules = {
    .MinType      = 3,
    .BurstCount   = 5,
    .BurstSeconds = 10,
    .RepeatCount  = 4,
    .IgnoreApp    = "",
};

CFE_TBL_FILEDEF(ANALYZER_Rules, ANALYZER.Rules, Analyzer rules, analyzer_rules.tbl)
