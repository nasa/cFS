use analyzer_logic::text::LineBuf;
#[cfg(not(test))]
use core::ffi::c_char;

// (D7.3) The other direction. Rust has been called by C all along, and now
// Rust calls C: OS_printf is OSAL's way of writing to the console. It takes
// a format string and any number of arguments, which C calls "variadic".
// Rust may call such functions but cannot define them. We pass the format
// "%s" and the text as the only argument, so the text itself can never be
// mistaken for a format and (say) print something from the stack. This
// mistake is called a format string vulnerability, and it is a classic.
// The "..." in the declaration is how Rust writes "and more arguments".
// (D12.2) Under test there is no C library to link against, so this block
// is left out. OS_printf and CFE_EVS_SendEvent are variadic, and stable Rust
// cannot define a variadic function, so they cannot be faked the way the
// others are in tests.rs. Instead the functions that call them have a
// second version for tests, which records the text in memory.
#[cfg(not(test))]
extern "C" {
    fn OS_printf(format: *const c_char, ...);
}

#[cfg(not(test))]
pub fn line<const N: usize>(buf: &mut LineBuf<N>) {
    // SAFETY: both pointers are to zero-terminated byte strings that live
    // until the call returns, and the format needs exactly one string.
    // b"...\0" is a byte string literal with its zero written out by hand,
    // and "as *const c_char" converts the pointer to what C expects: c_char is
    // i8 on some computers and u8 on others, which is why we do not write either.
    unsafe {
        OS_printf(
            b"%s\n\0".as_ptr() as *const c_char,
            buf.as_c_ptr() as *const c_char,
        )
    };
}

// (D12.3) Same reason as in events.rs: no fake for a variadic function, so
// the tests get a version that does nothing.
#[cfg(test)]
pub fn line<const N: usize>(_buf: &mut LineBuf<N>) {}
