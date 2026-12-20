use crate::analysis::{self, name_of, Rules};
use crate::bb;
use crate::console;
use crate::record::{Record, APP_LEN};
use crate::text::LineBuf;
use crate::timeline;
use core::fmt::Write;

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
// (D6.10) The findings joined it: 4 + 20 for the burst, 4 + 2 + 2 + 20 for the
// repeat, and the spare pair of bytes is there so that the sum is a multiple
// of four and nobody has to guess whether the compiler added padding.
#[repr(C)]
pub struct Summary {
    pub records: u32,
    pub errors: u32,
    pub worst_errors: u32,
    pub worst_app: [u8; APP_LEN],
    pub burst_count: u32,
    pub burst_app: [u8; APP_LEN],
    pub repeat_count: u32,
    pub repeat_event: u16,
    pub spare: u16,
    pub repeat_app: [u8; APP_LEN],
    pub trigger_sequence: u32, // (D7.4) Black Box's sequence number of the record where it began, 0 for none
    pub window_records: u32,   // how many records the timeline covers
}

const _: () = assert!(core::mem::size_of::<Summary>() == 92);

// (D5.19) Results are plain numbers, the way C functions report them: zero is
// fine, anything else says what went wrong. The same names exist in
// analyzer_core.h.
pub const OK: i32 = 0;
pub const ERR_ARGUMENT: i32 = -1;
pub const ERR_EMPTY: i32 = -2;

// (D7.5) Five records of lead-up and eight of aftermath. Black Box keeps
// eight after a trigger as well, which is why the numbers match.
const TIMELINE_BEFORE: usize = 5;
const TIMELINE_AFTER: usize = 8;

// (D7.6) For now the timeline goes to the console. A file comes soon, and
// this function will be the thing that learns to write to one. Note that
// win.start..win.end can never run past the slice: window() clamped it.
fn print_timeline(records: &[Record], win: &timeline::Window) {
    let trigger = &records[win.trigger];

    for (i, rec) in records[win.start..win.end].iter().enumerate() {
        let mut line = LineBuf::<128>::new();
        let mark = if win.start + i == win.trigger {
            '>'
        } else {
            ' '
        };

        // write! fills a LineBuf like printf fills a string. {:+4} means "a
        // number, always with its sign, at least 4 wide", {:<10} "left aligned,
        // 10 wide". write! gives back a Result, and "let _ =" says we looked and
        // decided to ignore it: it cannot fail, the buffer cuts instead.
        let _ = write!(
            line,
            "{} {:+4}s {:<10} {:>4} {:<8} ",
            mark,
            timeline::offset(rec, trigger),
            core::str::from_utf8(name_of(&rec.app)).unwrap_or("?"),
            rec.event_id,
            timeline::type_name(rec.event_type)
        );
        line.push_untrusted(name_of(&rec.text));
        console::line(&mut line);
    }
}

// (D5.21) The last byte of every name we hand to C stays zero, so C can print
// it as a string without any further checks. (D6.11) Three places needed it
// by now, so it became a function.
fn copy_name(to: &mut [u8; APP_LEN], from: &[u8; APP_LEN]) {
    to[..APP_LEN - 1].copy_from_slice(&from[..APP_LEN - 1]);
}

// (D5.20) The main entry point. C passes in a buffer to use as scratch space, a
// place for the answer, and gets back a number. Why does Rust fill in a struct
// through a pointer instead of returning it? A C function returns one value,
// and the way a whole struct is returned differs between compilers, so
// handing in the address of the result is the portable way across the border.
#[no_mangle]
pub extern "C" fn analyzer_analyze(
    buf: *mut Record,
    capacity: u32,
    rules: *const Rules,
    out: *mut Summary,
) -> i32 {
    if out.is_null() || rules.is_null() {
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
    // SAFETY: not null (checked above), and the caller promises it points to
    // a Rules it owns. We copy it, so no reference outlives this call.
    let rules = unsafe { *rules };
    // (D6.12) "*rules" reads the struct the pointer points to, which is the one
    // unsafe operation here. Because Rules is Copy, the read makes a private
    // copy, and from the next line on we work with a normal Rust value.
    let scores = analysis::score(records, &rules);

    let mut summary = Summary {
        records: count as u32,
        errors: scores.total,
        worst_errors: 0,
        worst_app: [0; APP_LEN],
        burst_count: 0,
        burst_app: [0; APP_LEN],
        repeat_count: 0,
        repeat_event: 0,
        spare: 0,
        repeat_app: [0; APP_LEN],
        trigger_sequence: 0,
        window_records: 0,
    };
    if let Some(worst) = scores.worst() {
        summary.worst_errors = worst.errors;
        copy_name(&mut summary.worst_app, &worst.app);
    }

    let burst = analysis::find_burst(records, &rules);
    if let Some(burst) = &burst {
        summary.burst_count = burst.count;
        copy_name(&mut summary.burst_app, &burst.app);
    }
    if let Some(repeat) = analysis::find_repeat(records, &rules) {
        summary.repeat_count = repeat.count;
        summary.repeat_event = repeat.event_id;
        copy_name(&mut summary.repeat_app, &repeat.app);
    }

    if let Some(trigger) = timeline::find_trigger(records, &rules, &burst) {
        let win = timeline::window(records.len(), trigger, TIMELINE_BEFORE, TIMELINE_AFTER);
        summary.trigger_sequence = records[trigger].sequence;
        summary.window_records = (win.end - win.start) as u32;
        print_timeline(records, &win);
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
