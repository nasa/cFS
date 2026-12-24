#ifndef ANALYZER_EVENTIDS_H
#define ANALYZER_EVENTIDS_H

/* (D1.5) Same rule as in Black Box: one number per event, unique inside the
 * app, all in one file. Numbers 1 to 19 belong to the C part of the app. The
 * Rust part will get 20 and up, so the two languages can never hand out the
 * same number by accident. */
#define ANALYZER_INIT_INF_EID   1
#define ANALYZER_PIPE_ERR_EID   2
#define ANALYZER_LAYOUT_ERR_EID 3
#define ANALYZER_SUB_ERR_EID    4
#define ANALYZER_NOOP_INF_EID   5
#define ANALYZER_LEN_ERR_EID    6
#define ANALYZER_CC_ERR_EID     7
#define ANALYZER_MID_ERR_EID    8
#define ANALYZER_REPORT_INF_EID 9
#define ANALYZER_REPORT_ERR_EID 10
#define ANALYZER_TBL_ERR_EID    11
#define ANALYZER_RULES_ERR_EID  12
#define ANALYZER_WATCH_ERR_EID  13

/* Rust sends 20 and 21. */

#endif /* ANALYZER_EVENTIDS_H */
