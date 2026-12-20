#ifndef ANALYZER_CORE_H
#define ANALYZER_CORE_H

#include "common_types.h"

/* (D2.2) What the Rust side offers, written out by hand. C cannot read Rust
 * source, so this file is the contract between the two languages: every
 * function here has a twin in rust/analyzer_core/src, and the two must agree
 * on names, argument types and order. The compiler checks neither side
 * against the other, so we keep this file short and look at it often. */
uint32 analyzer_core_version(void);

#endif /* ANALYZER_CORE_H */
