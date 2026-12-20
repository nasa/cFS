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

#endif /* ANALYZER_CORE_H */
