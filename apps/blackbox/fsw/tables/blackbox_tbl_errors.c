#include "cfe_tbl_filedef.h"
#include "blackbox_tbl.h"

/* (12.2) A second settings file, for loading while the system is running:
 * only errors and worse. Same variable name as the default on purpose, the
 * FILEDEF line is what makes it a separate file. */
BLACKBOX_Config_t BLACKBOX_Config = {
    .MinType     = 3,
    .TriggerType = 3,
    .PostTrigger = 8,
    .IgnoreApp   = "",
};

CFE_TBL_FILEDEF(BLACKBOX_Config, BLACKBOX.Config, Black Box errors only, blackbox_errors.tbl)
