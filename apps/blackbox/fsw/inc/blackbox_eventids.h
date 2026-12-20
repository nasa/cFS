#ifndef BLACKBOX_EVENTIDS_H
#define BLACKBOX_EVENTIDS_H

/* (3.1) Every event an app sends has a number that is unique inside that app.
 * Keep them all in one file, so two events never share a number by accident. */
#define BLACKBOX_INIT_INF_EID    1
#define BLACKBOX_PIPE_ERR_EID    2
#define BLACKBOX_SUB_ERR_EID     3
#define BLACKBOX_NOOP_INF_EID    4
#define BLACKBOX_RESET_INF_EID   5
#define BLACKBOX_LEN_ERR_EID     6
#define BLACKBOX_CC_ERR_EID      7
#define BLACKBOX_MID_ERR_EID     8
#define BLACKBOX_CLEAR_INF_EID   9
#define BLACKBOX_FREEZE_INF_EID  10
#define BLACKBOX_RESUME_INF_EID  11
#define BLACKBOX_TBL_ERR_EID     12
#define BLACKBOX_SAVE_INF_EID    13
#define BLACKBOX_SAVE_ERR_EID    14
#define BLACKBOX_TRIGGER_INF_EID 15

#endif /* BLACKBOX_EVENTIDS_H */
