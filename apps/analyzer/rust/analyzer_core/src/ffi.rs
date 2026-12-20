use crate::analysis::{self, Findings, Rules};
use crate::bb;
use crate::events;
use crate::record::{Record, APP_LEN};
use crate::report::{self, ConsoleSink, FileSink};
use crate::rules;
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
    pub report: i32, // (D10.16) what happened to the report, see the REPORT_ constants below
}

const _: () = assert!(core::mem::size_of::<Summary>() == 96);

// (D5.19) Results are plain numbers, the way C functions report them: zero is
// fine, anything else says what went wrong. The same names exist in
// analyzer_core.h.
pub const OK: i32 = 0;
pub const ERR_ARGUMENT: i32 = -1;
pub const ERR_EMPTY: i32 = -2;

// (D10.17) The report field says what became of the incident. Zero is the
// quiet case, nothing to report. Negative numbers are OSAL errors, passed
// through unchanged so they can be looked up in OSAL's own headers.
pub const REPORT_NONE: i32 = 0;
pub const REPORT_WRITTEN: i32 = 1;
pub const REPORT_SKIPPED: i32 = 2;
pub const REPORT_FAILED: i32 = -1; // used when OSAL gave no number of its own

// (D7.5) Five records of lead-up and eight of aftermath. Black Box keeps
// eight after a trigger as well, which is why the numbers match.
const TIMELINE_BEFORE: usize = 5;
const TIMELINE_AFTER: usize = 8;

// (D5.21) The last byte of every name we hand to C stays zero, so C can print
// it as a string without any further checks. (D6.11) Three places needed it
// by now, so it became a function.
fn copy_name(to: &mut [u8; APP_LEN], from: &[u8; APP_LEN]) {
    to[..APP_LEN - 1].copy_from_slice(&from[..APP_LEN - 1]);
}

// (D8.9) What C gets back is a summary of the findings, nothing more. Doing
// it in its own function keeps analyzer_analyze short (Power of 10 rule 4).
fn summarize(records: &[Record], findings: &Findings) -> Summary {
    let mut summary = Summary {
        records: records.len() as u32,
        errors: findings.scores.total,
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
        report: REPORT_NONE,
    };

    if let Some(worst) = findings.scores.worst() {
        summary.worst_errors = worst.errors;
        copy_name(&mut summary.worst_app, &worst.app);
    }
    if let Some(burst) = &findings.burst {
        summary.burst_count = burst.count;
        copy_name(&mut summary.burst_app, &burst.app);
    }
    if let Some(repeat) = &findings.repeat {
        summary.repeat_count = repeat.count;
        summary.repeat_event = repeat.event_id;
        copy_name(&mut summary.repeat_app, &repeat.app);
    }
    if let Some(trigger) = findings.trigger {
        let win = timeline::window(records.len(), trigger, TIMELINE_BEFORE, TIMELINE_AFTER);
        summary.trigger_sequence = records[trigger].sequence;
        summary.window_records = (win.end - win.start) as u32;
    }
    summary
}

// (D8.10) Write the report and tell the ground about it. The file is named
// after the record where the trouble began, so the same incident always
// gets the same name and a second analysis replaces the first, instead of
// filling the disk with copies. The path is built here and not taken from
// anyone: nothing a command says can choose where we write.
// Read the match as a decision table: creating the file either gives Ok(file)
// and we write, or Err(status) and we fall back. "return" leaves the function
// early, and everything that reaches the end of the match is a failure.
fn file_incident(records: &[Record], findings: &Findings, trigger: usize) -> i32 {
    let win = timeline::window(records.len(), trigger, TIMELINE_BEFORE, TIMELINE_AFTER);
    let mut path = LineBuf::<64>::new();
    let _ = write!(path, "/ram/incident_{:06}.txt", records[trigger].sequence);

    let mut note = LineBuf::<122>::new();
    match FileSink::create(&mut path) {
        Ok(mut file) => {
            report::write(&mut file, records, findings, &win);
            if file.close() {
                let _ = write!(note, "Incident at #{}: ", records[trigger].sequence);
                describe(&mut note, findings);
                let _ = write!(note, " Report: ");
                note.push_untrusted(path.as_bytes());
                events::send(events::INCIDENT_EID, events::INFORMATION, &mut note);
                return REPORT_WRITTEN;
            }
            report::remove(&mut path);
            let _ = write!(note, "Incident report could not be written, file removed");
            events::send(events::REPORT_ERR_EID, events::ERROR, &mut note);
            return REPORT_FAILED;
        }
        Err(status) => {
            // (D8.11) No file, so the console gets the report instead, and
            // the event says why. Better a report in the wrong place than none.
            report::write(&mut ConsoleSink, records, findings, &win);
            let _ = write!(
                note,
                "Incident report: cannot create file, status {}",
                status
            );
            events::send(events::REPORT_ERR_EID, events::ERROR, &mut note);
            status
        }
    }
}

// (D8.12) The one sentence an operator reads first. Event text is limited to
// 122 bytes in total, so this is as short as it can be while still naming
// who and how many.
fn describe(note: &mut LineBuf<122>, findings: &Findings) {
    match (&findings.burst, &findings.repeat) {
        (Some(burst), _) => {
            let _ = write!(note, "burst of {} from ", burst.count);
            note.push_untrusted(analysis::name_of(&burst.app));
        }
        (None, Some(repeat)) => {
            let _ = write!(
                note,
                "event {} repeated {} times from ",
                repeat.event_id, repeat.count
            );
            note.push_untrusted(analysis::name_of(&repeat.app));
        }
        (None, None) => {
            let _ = write!(note, "isolated errors");
        }
    }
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
    skip_sequence: u32,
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

    let findings = analysis::analyze(records, &rules);
    let mut report = REPORT_NONE;
    if let Some(trigger) = findings.trigger {
        // (D10.18) An incident that began at `skip_sequence` has been dealt
        // with already. Without this, a report that cannot be written would
        // be retried forever: every failure is an error event, Black Box
        // captures it, the Analyzer is told, and the circle closes again.
        // In Rust "if ... else ..." is an expression, it has a value, so it can
        // sit on the right of an assignment instead of needing a temporary.
        report = if records[trigger].sequence == skip_sequence {
            REPORT_SKIPPED
        } else {
            file_incident(records, &findings, trigger)
        };
    }

    let mut summary = summarize(records, &findings);
    summary.report = report;

    // SAFETY: `out` is not null, and the caller promises it points to a
    // Summary it owns, properly aligned. We cannot check alignment, which is
    // another reason the promise is written in the header. write() does not
    // read or drop the old contents, which matters because they may be
    // uninitialised: a plain "*out = summary" would first try to destroy
    // whatever was there, and that is undefined behaviour for garbage.
    unsafe { out.write(summary) };
    OK
}

// (D9.14) The table service calls us, through a small C function, before it
// accepts new rules. 0 means fine and anything else is a RulesError code. A
// NULL pointer is the one mistake we cannot describe with a RulesError, so
// it gets the argument error that every function here already uses.
#[no_mangle]
pub extern "C" fn analyzer_rules_check(rules: *const Rules) -> i32 {
    if rules.is_null() {
        return ERR_ARGUMENT;
    }

    // SAFETY: not null, and the table service passes the address of a table
    // of exactly sizeof(Rules) bytes, which it registered with that size.
    let rules = unsafe { &*rules };
    match rules::check(rules) {
        Ok(()) => OK,
        Err(why) => why as i32,
    }
}
