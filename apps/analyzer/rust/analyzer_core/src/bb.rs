use analyzer_logic::record::Record;

// (D4.4) Black Box's library lives in C, in a different file, loaded by cFE
// before we start. "extern" says: this function exists, somewhere else, and
// this is its shape. Rust cannot check that claim. If the real function takes
// different arguments, nothing complains, the program just misbehaves. That
// is why the declaration is copied from blackbox_lib.h, character by
// character, and why it appears exactly once in the whole crate.
//
// The types need a word. "*mut Record" is a raw pointer: just an address, the
// same thing C calls "BLACKBOX_Record_t *". Unlike a Rust reference (&Record)
// the compiler does not promise that a raw pointer points at anything real,
// is aligned, or is not shared. That is the whole reason using one is unsafe.
// "*mut" means the pointee may be written through it. u32 is C's uint32.
extern "C" {
    fn BLACKBOX_LIB_Copy(dst: *mut Record, max: u32) -> u32;
}

// (D4.5) The one door to the library, and the pattern that the rest of the
// project follows: a SAFE function wrapped around one small unsafe block.
// Rust has two kinds of code. In safe code the compiler proves that memory
// is used correctly. In an unsafe block it still checks types and ownership,
// but five specific things are left to you: dereferencing a raw pointer,
// calling an unsafe function (every foreign function is one), reading or
// writing a mutable global, implementing an unsafe trait, and reading a
// union field. We use the first two. The art is to make the unsafe block so
// small that you can check it by reading, and to make the function around it
// impossible to misuse. This one takes a "slice", &mut [Record]. A slice is a
// pointer plus a length that the compiler keeps together, so a caller cannot
// hand us a pointer that is too small for what it claims, and "&mut" means
// nobody else is using the memory while we do. A function that cannot be
// called wrongly from safe code is called "sound", and soundness is the goal.
pub fn snapshot(buf: &mut [Record]) -> usize {
    // (D4.6) The library counts in u32. A slice could be longer than that on
    // paper, so we clamp instead of casting and silently wrapping around.
    // try_from returns a Result: Ok(number) when it fits, Err when it does
    // not, and unwrap_or(u32::MAX) turns the Err into "as many as possible".
    let max = u32::try_from(buf.len()).unwrap_or(u32::MAX);

    // SAFETY: the pointer comes from a live &mut slice, so it is valid for
    // `max` records, aligned, and nobody else holds it. BLACKBOX_LIB_Copy
    // writes at most `max` of them, and takes its own lock while doing it.
    let copied = unsafe { BLACKBOX_LIB_Copy(buf.as_mut_ptr(), max) };

    // (D4.7) Trust, but not blindly: if the library ever claimed to copy more
    // than we have room for, we still never index past our slice. "min" picks
    // the smaller of the two numbers, and "as usize" turns the u32 into the
    // size type that slices use for lengths.
    (copied as usize).min(buf.len())
}
