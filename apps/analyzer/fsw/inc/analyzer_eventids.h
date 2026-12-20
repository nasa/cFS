#ifndef ANALYZER_EVENTIDS_H
#define ANALYZER_EVENTIDS_H

/* (D1.5) Same rule as in Black Box: one number per event, unique inside the
 * app, all in one file. Numbers 1 to 19 belong to the C part of the app. The
 * Rust part will get 20 and up, so the two languages can never hand out the
 * same number by accident. */
#define ANALYZER_INIT_INF_EID   1
#define ANALYZER_PIPE_ERR_EID   2
#define ANALYZER_LAYOUT_ERR_EID 3

#endif /* ANALYZER_EVENTIDS_H */
