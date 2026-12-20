#include "cfe_tbl_filedef.h"
#include "blackbox_tbl.h"

/* (11.12) The default settings. Record information and worse, call an error
 * a trigger, and keep eight records after one. */
BLACKBOX_Config_t BLACKBOX_Config = {
    .MinType     = 2,
    .TriggerType = 3,
    .PostTrigger = 8,
    .IgnoreApp   = "",
};

/* (11.13) This macro turns the variable above into a binary file at build time.
 * The four parts are: the variable, the table's name as the loader sees it,
 * a description for the file header, and the file name. */
CFE_TBL_FILEDEF(BLACKBOX_Config, BLACKBOX.Config, Black Box settings, blackbox_config.tbl)
