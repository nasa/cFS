use crate::events::SENT;
use crate::ffi::*;
use analyzer_logic::analysis::Rules;
use analyzer_logic::record::{Record, APP_LEN, TEXT_LEN};
use core::ffi::c_char; // C's "char": i8 on some machines, u8 on others, so never write i8
use std::sync::atomic::{AtomicI32, Ordering};
use std::sync::Mutex;

// (D12.6) Testing the border means standing in for the other side of it. Black
// Box's library and OSAL are C, and a test on a laptop has neither, so here
// are small fakes with the same names. The linker takes ours because they
// are what exists. "no_mangle" is the same trick as in the other direction.
static RING: Mutex<Vec<Record>> = Mutex::new(Vec::new());
static FILE_BYTES: Mutex<Vec<u8>> = Mutex::new(Vec::new());
static OPEN_STATUS: AtomicI32 = AtomicI32::new(0);
static REMOVED: AtomicI32 = AtomicI32::new(0);

#[no_mangle]
pub extern "C" fn BLACKBOX_LIB_Copy(dst: *mut Record, max: u32) -> u32 {
    let ring = RING.lock().unwrap();
    let n = ring.len().min(max as usize);
    for (i, r) in ring.iter().take(n).enumerate() {
        unsafe { dst.add(i).write(*r) };
    }
    n as u32
}

#[no_mangle]
pub extern "C" fn OS_OpenCreate(
    fd: *mut u32,
    _path: *const c_char,
    _flags: i32,
    _access: i32,
) -> i32 {
    unsafe { fd.write(5) };
    OPEN_STATUS.load(Ordering::SeqCst)
}

#[no_mangle]
pub extern "C" fn OS_write(_fd: u32, buffer: *const u8, nbytes: usize) -> i32 {
    FILE_BYTES
        .lock()
        .unwrap()
        .extend_from_slice(unsafe { core::slice::from_raw_parts(buffer, nbytes) });
    nbytes as i32
}

#[no_mangle]
pub extern "C" fn OS_close(_fd: u32) -> i32 {
    0
}

#[no_mangle]
pub extern "C" fn OS_remove(_path: *const c_char) -> i32 {
    REMOVED.fetch_add(1, Ordering::SeqCst);
    0
}

// (D12.7) The fakes are shared, so tests that use them take turns.
static ONE_AT_A_TIME: Mutex<()> = Mutex::new(());

fn rec(sequence: u32, seconds: u32, app: &str, event_type: u16) -> Record {
    let mut r = Record {
        sequence,
        seconds,
        event_id: 6,
        event_type,
        app: [0; APP_LEN],
        text: [0; TEXT_LEN],
    };
    r.app[..app.len()].copy_from_slice(app.as_bytes());
    r
}

fn rules() -> Rules {
    Rules {
        min_type: 3,
        burst_count: 3,
        burst_seconds: 5,
        repeat_count: 3,
        ignore_app: [0; APP_LEN],
    }
}

fn setup(records: Vec<Record>) -> std::sync::MutexGuard<'static, ()> {
    let guard = ONE_AT_A_TIME.lock().unwrap_or_else(|e| e.into_inner());
    *RING.lock().unwrap() = records;
    FILE_BYTES.lock().unwrap().clear();
    SENT.lock().unwrap().clear();
    OPEN_STATUS.store(0, Ordering::SeqCst);
    REMOVED.store(0, Ordering::SeqCst);
    guard
}

fn blank() -> Summary {
    // SAFETY: Summary is plain numbers and byte arrays, all zero is valid.
    unsafe { core::mem::zeroed() }
}

#[test]
fn layout_check_catches_each_kind_of_drift() {
    assert!(analyzer_logic::record::analyzer_layout_ok(96, 12, 32));
    assert!(!analyzer_logic::record::analyzer_layout_ok(100, 12, 32));
    assert!(!analyzer_logic::record::analyzer_layout_ok(96, 16, 32));
    assert!(!analyzer_logic::record::analyzer_layout_ok(96, 12, 36));
}

#[test]
fn bad_pointers_and_sizes_are_refused_not_followed() {
    let _g = setup(vec![]);
    let mut out = blank();
    assert_eq!(analyzer_snapshot(core::ptr::null_mut(), 128), 0);
    let mut one = [rec(1, 0, "A", 3)];
    assert_eq!(analyzer_snapshot(one.as_mut_ptr(), 0), 0);
    assert_eq!(
        analyzer_analyze(one.as_mut_ptr(), 1, core::ptr::null(), 0, &mut out),
        ERR_ARGUMENT
    );
    assert_eq!(
        analyzer_analyze(one.as_mut_ptr(), 1, &rules(), 0, core::ptr::null_mut()),
        ERR_ARGUMENT
    );
    assert_eq!(
        analyzer_analyze(one.as_mut_ptr(), 1, &rules(), 0, &mut out),
        ERR_EMPTY
    );
}

#[test]
fn a_small_buffer_gets_a_small_copy() {
    let _g = setup((1..=10).map(|i| rec(i, 0, "A", 2)).collect());
    let mut buf = [rec(0, 0, "", 0); 4];
    assert_eq!(analyzer_snapshot(buf.as_mut_ptr(), 4), 4);
}

#[test]
fn a_burst_becomes_a_summary_a_report_file_and_an_event() {
    let _g = setup(vec![
        rec(1, 0, "BAD", 3),
        rec(2, 1, "BAD", 3),
        rec(3, 2, "BAD", 3),
    ]);
    let mut buf = [rec(0, 0, "", 0); 128];
    let mut out = blank();

    assert_eq!(
        analyzer_analyze(buf.as_mut_ptr(), 128, &rules(), 0, &mut out),
        OK
    );
    assert_eq!(
        (
            out.records,
            out.errors,
            out.burst_count,
            out.trigger_sequence
        ),
        (3, 3, 3, 1)
    );
    assert_eq!(out.report, REPORT_WRITTEN);
    assert_eq!(&out.worst_app[..4], b"BAD\0");

    let text = String::from_utf8(FILE_BYTES.lock().unwrap().clone()).unwrap();
    assert!(text.contains("Burst: 3 errors from BAD"));

    let sent = SENT.lock().unwrap();
    assert_eq!(sent.len(), 1);
    assert_eq!((sent[0].0, sent[0].1), (20, 2)); // incident, information
    assert!(sent[0].2.contains("burst of 3 from BAD"));
}

#[test]
fn an_incident_already_reported_is_skipped() {
    let _g = setup(vec![
        rec(1, 0, "BAD", 3),
        rec(2, 1, "BAD", 3),
        rec(3, 2, "BAD", 3),
    ]);
    let mut buf = [rec(0, 0, "", 0); 128];
    let mut out = blank();
    assert_eq!(
        analyzer_analyze(buf.as_mut_ptr(), 128, &rules(), 1, &mut out),
        OK
    );
    assert_eq!(out.report, REPORT_SKIPPED);
    assert!(FILE_BYTES.lock().unwrap().is_empty() && SENT.lock().unwrap().is_empty());
}

#[test]
fn a_file_that_cannot_be_made_is_reported_as_an_error_with_osals_number() {
    let _g = setup(vec![rec(1, 0, "BAD", 3)]);
    OPEN_STATUS.store(-7, Ordering::SeqCst);
    let mut buf = [rec(0, 0, "", 0); 128];
    let mut out = blank();
    assert_eq!(
        analyzer_analyze(buf.as_mut_ptr(), 128, &rules(), 0, &mut out),
        OK
    );
    assert_eq!(out.report, -7);
    let sent = SENT.lock().unwrap();
    assert_eq!((sent[0].0, sent[0].1), (21, 3)); // report error, error
    assert!(sent[0].2.contains("status -7"));
}

#[test]
fn rules_check_returns_the_enum_number() {
    assert_eq!(analyzer_rules_check(&rules()), 0);
    let mut bad = rules();
    bad.burst_seconds = 0;
    assert_eq!(analyzer_rules_check(&bad), -3);
    assert_eq!(analyzer_rules_check(core::ptr::null()), ERR_ARGUMENT);
}

#[test]
fn clean_recording_makes_no_noise() {
    let _g = setup(vec![rec(1, 0, "A", 2), rec(2, 1, "B", 1)]);
    let mut buf = [rec(0, 0, "", 0); 128];
    let mut out = blank();
    assert_eq!(
        analyzer_analyze(buf.as_mut_ptr(), 128, &rules(), 0, &mut out),
        OK
    );
    assert_eq!(
        (out.errors, out.trigger_sequence, out.report),
        (0, 0, REPORT_NONE)
    );
    assert!(SENT.lock().unwrap().is_empty());
}
