#ifndef BLACKBOX_APP_H
#define BLACKBOX_APP_H

#include "cfe.h"
#include "blackbox_lib.h"

/* (2.3) cFE looks for exactly this function name, because the startup script
 * will name it. Nobody else calls it. */
void BLACKBOX_AppMain(void);

#endif /* BLACKBOX_APP_H */
