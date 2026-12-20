use core::mem::{offset_of, size_of};

// (D3.4) The same record Black Box keeps, written again in Rust. Both sides
// look at the same bytes, so the two descriptions have to agree on the size
// of every field and on the order they come in. Here is the picture, with the
// byte where each field starts:
//
//    0       4       8     10     12                  32                         96
//    | seq   | secs  | id  | type | app (20 bytes)    | text (64 bytes)          |
//
// A "const" is a value the compiler works out while compiling, and u32, u16
// and u8 are unsigned integers of 32, 16 and 8 bits. [u8; 20] is an array of
// exactly twenty bytes, how Rust spells a C char array.
pub const APP_LEN: usize = 20;
pub const TEXT_LEN: usize = 64;

// (D3.5) Rust is free to reorder the fields of a struct, because most of the
// time nobody can tell. Here somebody can: C reads it by position. "repr(C)"
// tells the compiler to lay the fields out in the order written and to add
// padding exactly the way a C compiler would. (Padding is the empty bytes a
// compiler inserts so that a 4-byte number starts at a multiple of 4. Here
// every field already lands on a multiple of its own size, so there is none,
// and that is a result of how we ordered the fields, not luck.)
// "derive(Clone, Copy)" asks the compiler to write the code that lets a
// Record be copied byte for byte, like assigning a C struct. Without Copy, an
// assignment in Rust would move the value and make the original unusable.
#[repr(C)]
#[derive(Clone, Copy)]
pub struct Record {
    pub sequence: u32,
    pub seconds: u32,
    pub event_id: u16,
    pub event_type: u16,
    pub app: [u8; APP_LEN],
    pub text: [u8; TEXT_LEN],
}

// (D3.6) The same promise the C header makes with CompileTimeAssert. A "const"
// assert is checked while compiling, so a wrong layout is a build error and
// never reaches a spacecraft. This is the cheapest test there is. The "_" is
// a name nobody needs, the assert is the point. Try it: change TEXT_LEN to 60
// and build, and the compiler stops with "assertion failed: size_of::<Record>()
// == 96". offset_of! (Rust 1.77 and later) asks where a field starts.
const _: () = assert!(size_of::<Record>() == 96);
const _: () = assert!(offset_of!(Record, app) == 12);
const _: () = assert!(offset_of!(Record, text) == 32);

// (D3.7) The compile-time checks only prove Rust agrees with the numbers we
// typed into it. Whether C agrees too is another matter, and C has to answer
// it with its own numbers. The caller passes in what the C compiler computed,
// from sizeof and offsetof, and we compare. "as usize" converts between
// integer types, and it is safe here because both are small. A bool is one
// byte, 0 or 1, in both languages, which is why it may cross the border as it
// is. Other types need more care: see the chapters that follow.
#[no_mangle]
pub extern "C" fn analyzer_layout_ok(size: u32, app_offset: u32, text_offset: u32) -> bool {
    size as usize == size_of::<Record>()
        && app_offset as usize == offset_of!(Record, app)
        && text_offset as usize == offset_of!(Record, text)
}
