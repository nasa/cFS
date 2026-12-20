use crate::analysis;
use crate::bb;
use crate::record::{Record, APP_LEN};

// (D4.8) The border, seen from the Rust side. C hands us raw pointers,
// because that is all C has. We turn them into a slice exactly once, here,
// and everything past this point is safe Rust. A pointer can be null and a
// length can be a lie, and unlike an array index nothing checks them for us.
//
// "from_raw_parts_mut" below builds a slice from an address and a length,
// and it is unsafe because it believes both. What it needs to be true: the
// address is not null and aligned for a Record, the memory holds `capacity`
// records that are INITIALISED (reading bytes nobody wrote is undefined
// behaviour, which is why C zeroes the whole app struct at start-up), no one
// else touches the memory while the slice exists, and the total size is
// not absurd. Null we can check. The rest is the caller's promise, written in
// analyzer_core.h. Also notice what this function is not: it is a plain "fn",
// so safe Rust code could call it with garbage. We only ever call it from C,
// and we leave it like this on purpose, to show where the promise lives.
#[no_mangle]
pub extern "C" fn analyzer_snapshot(buf: *mut Record, capacity: u32) -> u32 {
    if buf.is_null() || capacity == 0 {
        return 0;
    }

    // SAFETY: the caller promises (analyzer_core.h says so) that `buf` points
    // to `capacity` initialised records it owns and does not touch during
    // the call. We checked for null above. The slice lives only until this
    // function returns, so it cannot outlive the buffer.
    let records = unsafe { core::slice::from_raw_parts_mut(buf, capacity as usize) };
    bb::snapshot(records) as u32
}

// (D5.18) What we tell C after an analysis. C sees exactly these bytes, so the
// struct is repr(C) and every field has a size you can add up by hand:
// 4 + 4 + 4 + 20 = 32, and 32 is a multiple of four, so no padding sneaks in.
// The C twin of this struct is ANALYZER_Summary_t in analyzer_core.h, and
// both sides assert the size. Keep fields in the same order in both.
#[repr(C)]
pub struct Summary {
    pub records: u32,
    pub errors: u32,
    pub worst_errors: u32,
    pub worst_app: [u8; APP_LEN],
}

const _: () = assert!(core::mem::size_of::<Summary>() == 32);

// (D5.19) Results are plain numbers, the way C functions report them: zero is
// fine, anything else says what went wrong. The same names exist in
// analyzer_core.h.
pub const OK: i32 = 0;
pub const ERR_ARGUMENT: i32 = -1;
pub const ERR_EMPTY: i32 = -2;

// (D5.20) The main entry point. C passes in a buffer to use as scratch space, a
// place for the answer, and gets back a number. Why does Rust fill in a struct
// through a pointer instead of returning it? A C function returns one value,
// and the way a whole struct is returned differs between compilers, so
// handing in the address of the result is the portable way across the border.
#[no_mangle]
pub extern "C" fn analyzer_analyze(buf: *mut Record, capacity: u32, out: *mut Summary) -> i32 {
    if out.is_null() {
        return ERR_ARGUMENT;
    }

    let count = analyzer_snapshot(buf, capacity) as usize;
    if count == 0 {
        return ERR_EMPTY;
    }

    // SAFETY: analyzer_snapshot only returns a non-zero count for a non-null
    // buffer of at least that many records, and it just filled them. This
    // time the slice is shared (read only), so "from_raw_parts" and not
    // "from_raw_parts_mut".
    let records = unsafe { core::slice::from_raw_parts(buf, count) };
    let scores = analysis::score(records);

    let mut summary = Summary {
        records: count as u32,
        errors: scores.total,
        worst_errors: 0,
        worst_app: [0; APP_LEN],
    };
    if let Some(worst) = scores.worst() {
        summary.worst_errors = worst.errors;
        // (D5.21) The last byte stays zero, so C can print this as a string
        // without any further checks.
        summary.worst_app[..APP_LEN - 1].copy_from_slice(&worst.app[..APP_LEN - 1]);
    }

    // SAFETY: `out` is not null, and the caller promises it points to a
    // Summary it owns, properly aligned. We cannot check alignment, which is
    // another reason the promise is written in the header. write() does not
    // read or drop the old contents, which matters because they may be
    // uninitialised: a plain "*out = summary" would first try to destroy
    // whatever was there, and that is undefined behaviour for garbage.
    unsafe { out.write(summary) };
    OK
}
