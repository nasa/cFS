use crate::bb;
use crate::record::Record;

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
