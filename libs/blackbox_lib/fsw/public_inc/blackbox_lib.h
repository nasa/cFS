#ifndef BLACKBOX_LIB_H
#define BLACKBOX_LIB_H

#include "cfe.h"

/* (5.5) One remembered event. The sizes are fixed on purpose: a record that
 * is always the same size can sit in an array and be written to a file
 * without any cleverness. 96 bytes is a number we picked, not a rule. */
#define BLACKBOX_APP_NAME_LEN 20
#define BLACKBOX_TEXT_LEN     64

typedef struct
{
    uint32 Sequence;                   /* 1, 2, 3 ... counted by the library, never reused */
    uint32 Seconds;                    /* when the event was sent, mission time */
    uint16 EventID;                    /* unique inside the app that sent it */
    uint16 Type;                       /* 1 debug, 2 info, 3 error, 4 critical */
    char   App[BLACKBOX_APP_NAME_LEN]; /* who sent it */
    char   Text[BLACKBOX_TEXT_LEN];    /* what it said, cut short if needed */
} BLACKBOX_Record_t;

/* (7.3) Power of 10 rule 5 asks for assertions, and the cheapest kind is one
 * the compiler checks for us before the program ever runs. If somebody adds
 * a field and the record is no longer 96 bytes, the build stops here instead
 * of the saved files quietly changing shape. CompileTimeAssert comes from
 * cFE's common_types.h. */
CompileTimeAssert(sizeof(BLACKBOX_Record_t) == 96, BLACKBOX_Record_t_is_96_bytes);

/* (7.4) How many records the ring holds. Public, because code that copies
 * the whole ring needs room for all of it. */
#define BLACKBOX_LIB_CAPACITY 128

/* (1.3) cFE calls this once when it loads the library, before any app starts. */
int32 BLACKBOX_LIB_Init(void);

/* (7.5) The buffer lives in the library, not in the app, so that any app on
 * this computer can read it. Callers never see the array, only these calls.
 * JPL rule 8 prefers data with one owner, and this is the compromise: the
 * library owns the ring, everyone else goes through functions that take a
 * lock. Every function checks its pointers (JPL rule 15) and reports a
 * failure instead of crashing, so a caller's mistake stays the caller's. */
uint32 BLACKBOX_LIB_Add(const BLACKBOX_Record_t *rec); /* returns the sequence number, 0 if it failed */
uint32 BLACKBOX_LIB_Count(void);
bool   BLACKBOX_LIB_Get(uint32 index, BLACKBOX_Record_t *out); /* 0 is the oldest */
void   BLACKBOX_LIB_Clear(void);

#endif /* BLACKBOX_LIB_H */
