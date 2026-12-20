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
} ANALYZER_Summary_t;

CompileTimeAssert(sizeof(ANALYZER_Summary_t) == 32, ANALYZER_Summary_t_is_32_bytes);

#define ANALYZER_OK           0
#define ANALYZER_ERR_ARGUMENT (-1)
#define ANALYZER_ERR_EMPTY    (-2) /* Black Box has nothing recorded yet */

/* (D5.2) Look through the whole recording and fill in the summary. */
int32 analyzer_analyze(BLACKBOX_Record_t *buf, uint32 capacity, ANALYZER_Summary_t *out);

#endif /* ANALYZER_CORE_H */
