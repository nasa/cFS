#include "cfe_tbl_filedef.h"
#include "analyzer_core.h"

/* (D9.13) A second file for loading while the system runs: suspicious sooner.
 * Three errors within five seconds is already a burst.
 *
 * Loading it takes three commands to the table service (message 0x1804):
 * load (code 2, the file name), validate (code 4, a 16-bit 0 for the inactive
 * copy, then the table name ANALYZER.Rules) and activate (code 5, the name).
 * If validation says no, the refused copy stays loaded, and the next load
 * answers "Load already in progress". Throw it away with abort (code 9, the
 * table name) and try again. */
ANALYZER_Rules_t ANALYZER_Rules = {
    .MinType      = 3,
    .BurstCount   = 3,
    .BurstSeconds = 5,
    .RepeatCount  = 3,
    .IgnoreApp    = "",
};

CFE_TBL_FILEDEF(ANALYZER_Rules, ANALYZER.Rules, Analyzer strict rules, analyzer_strict.tbl)
