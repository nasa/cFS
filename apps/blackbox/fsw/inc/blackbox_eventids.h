#ifndef BLACKBOX_EVENTIDS_H
#define BLACKBOX_EVENTIDS_H

/* (3.1) Every event an app sends has a number that is unique inside that app.
 * Keep them all in one file, so two events never share a number by accident. */
#define BLACKBOX_INIT_INF_EID 1
#define BLACKBOX_PIPE_ERR_EID 2
#define BLACKBOX_SUB_ERR_EID  3

#endif /* BLACKBOX_EVENTIDS_H */
