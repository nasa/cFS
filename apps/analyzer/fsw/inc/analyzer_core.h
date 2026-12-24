#ifndef ANALYZER_CORE_H
#define ANALYZER_CORE_H

#include "common_types.h"
#include "blackbox_lib.h"

/* (D2.2) What the Rust side offers, written out by hand. C cannot read Rust
 * source, so this file is the contract between the two languages: every
 * function here has a twin in rust/analyzer_core/src, and the two must agree
 * on names, argument types and order. The compiler checks neither side
 * against the other, so we keep this file short and look at it often. */
uint32 analyzer_core_version(void);

/* (D3.1) Do both languages see the record the same way? The arguments are
 * what the C compiler thinks, the answer is what the Rust compiler thinks.
 * "bool" is the same single byte on both sides, which is why it is safe to
 * return here. Be careful with other types, there is a chapter about it. */
bool analyzer_layout_ok(uint32 size, uint32 app_offset, uint32 text_offset);

/* (D4.2) Copy the Black Box ring, oldest first, into a buffer we own. "buf"
 * must point to "capacity" records. Returns how many were copied. This is
 * the promise the Rust side relies on, because it cannot check it:
 *   - buf is aligned like a record and really has room for "capacity" of them
 *   - the memory has been initialised (the app zeroes it at start-up)
 *   - nothing else reads or writes it until the call returns
 * Rust treats a NULL pointer or a zero capacity as "nothing to do", but it
 * cannot tell if the capacity is a lie, so callers pass sizeof(array) /
 * sizeof(element) and never a number they typed. */
uint32 analyzer_snapshot(BLACKBOX_Record_t *buf, uint32 capacity);

/* (D5.1) The answer of an analysis. Same fields, same order and same size as
 * the Summary struct in ffi.rs. The assert is the C half of the check. */
typedef struct
{
    uint32 Records;
    uint32 Errors;
    uint32 WorstErrors;
    char   WorstApp[BLACKBOX_APP_NAME_LEN]; /* always ends in a zero byte */
    uint32 BurstCount;                      /* (D6.1) 0 when there was no burst */
    char   BurstApp[BLACKBOX_APP_NAME_LEN];
    uint32 RepeatCount; /* 0 when nothing repeated */
    uint16 RepeatEvent;
    uint16 Spare;
    char   RepeatApp[BLACKBOX_APP_NAME_LEN];
    uint32 TriggerSequence; /* (D7.1) record where the trouble began, 0 for none */
    uint32 WindowRecords;   /* how many records the timeline covers */
    int32  Report;          /* (D10.4) one of the ANALYZER_REPORT_ numbers, or an OSAL error */
} ANALYZER_Summary_t;

CompileTimeAssert(sizeof(ANALYZER_Summary_t) == 96, ANALYZER_Summary_t_is_96_bytes);

#define ANALYZER_REPORT_NONE    0 /* nothing worth reporting */
#define ANALYZER_REPORT_WRITTEN 1
#define ANALYZER_REPORT_SKIPPED 2 /* that incident was reported before */

/* (D6.2) What counts as trouble, and how much of it makes a pattern. Rust
 * reads this struct, C owns it. */
typedef struct
{
    uint16 MinType;
    uint16 BurstCount;
    uint16 BurstSeconds;
    uint16 RepeatCount;
    char   IgnoreApp[BLACKBOX_APP_NAME_LEN]; /* (D8.1) events from this app are never trouble */
} ANALYZER_Rules_t;

CompileTimeAssert(sizeof(ANALYZER_Rules_t) == 28, ANALYZER_Rules_t_is_28_bytes);

#define ANALYZER_OK           0
#define ANALYZER_ERR_ARGUMENT (-1)
#define ANALYZER_ERR_EMPTY    (-2) /* Black Box has nothing recorded yet */

/* (D5.2) Look through the whole recording and fill in the summary. */
int32 analyzer_analyze(BLACKBOX_Record_t      *buf,
                       uint32                  capacity,
                       const ANALYZER_Rules_t *rules,
                       uint32                  skip_sequence,
                       ANALYZER_Summary_t     *out);

/* (D9.3) Ask Rust whether a set of rules makes sense. 0 is yes, otherwise a
 * negative reason, the numbers are in rules.rs. */
int32 analyzer_rules_check(const ANALYZER_Rules_t *rules);

#endif /* ANALYZER_CORE_H */
