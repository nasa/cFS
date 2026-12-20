use crate::analysis::{self, Rules};
use crate::record::{Record, APP_LEN, TEXT_LEN};
use crate::report::{self, Sink};
use crate::rules::{self, RulesError};
use crate::text::LineBuf;
use crate::timeline;

// (D12.8) A record without the ceremony. Tests that read like the situation
// they describe ("BLACKBOX said event 6 at second 10") are tests somebody
// will keep up to date.
fn rec(sequence: u32, seconds: u32, app: &str, event_id: u16, event_type: u16) -> Record {
    let mut r = Record {
        sequence,
        seconds,
        event_id,
        event_type,
        app: [0; APP_LEN],
        text: [0; TEXT_LEN],
    };
    r.app[..app.len()].copy_from_slice(app.as_bytes());
    r.text[..2].copy_from_slice(b"hi");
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

#[test]
fn worst_app_is_the_one_with_most_errors() {
    let records = [
        rec(1, 0, "A", 1, 3),
        rec(2, 1, "B", 1, 3),
        rec(3, 2, "B", 2, 4),
        rec(4, 3, "A", 9, 2),
    ];
    let scores = analysis::score(&records, &rules());
    assert_eq!(scores.total, 3);
    assert_eq!(scores.worst().unwrap().errors, 2);
    assert_eq!(&scores.worst().unwrap().app[..1], b"B");
}

#[test]
fn own_events_never_count() {
    let mut r = rules();
    r.ignore_app[..8].copy_from_slice(b"ANALYZER");
    let records = [
        rec(1, 0, "ANALYZER", 21, 3),
        rec(2, 0, "ANALYZER", 21, 3),
        rec(3, 0, "ANALYZER", 21, 3),
    ];
    let f = analysis::analyze(&records, &r);
    assert_eq!(f.scores.total, 0);
    assert!(f.burst.is_none() && f.repeat.is_none() && f.trigger.is_none());
}

#[test]
fn a_ninth_app_is_counted_but_not_named() {
    let names = ["A", "B", "C", "D", "E", "F", "G", "H", "I"];
    let records: Vec<Record> = names
        .iter()
        .enumerate()
        .map(|(i, n)| rec(i as u32 + 1, 0, n, 1, 3))
        .collect();
    let scores = analysis::score(&records, &rules());
    assert_eq!((scores.used, scores.other, scores.total), (8, 1, 9));
}

#[test]
fn burst_needs_speed() {
    let fast = [
        rec(1, 0, "A", 1, 3),
        rec(2, 1, "A", 2, 3),
        rec(3, 2, "A", 3, 3),
    ];
    let slow = [
        rec(1, 0, "A", 1, 3),
        rec(2, 10, "A", 2, 3),
        rec(3, 20, "A", 3, 3),
    ];
    assert_eq!(analysis::find_burst(&fast, &rules()).unwrap().count, 3);
    assert!(analysis::find_burst(&slow, &rules()).is_none());
}

#[test]
fn burst_is_per_app() {
    let mixed = [
        rec(1, 0, "A", 1, 3),
        rec(2, 0, "B", 1, 3),
        rec(3, 0, "A", 1, 3),
        rec(4, 0, "B", 1, 3),
    ];
    assert!(analysis::find_burst(&mixed, &rules()).is_none());
}

#[test]
fn repeat_is_slow_and_stubborn() {
    let slow = [
        rec(1, 0, "A", 7, 3),
        rec(2, 500, "A", 7, 3),
        rec(3, 900, "A", 7, 3),
    ];
    let r = analysis::find_repeat(&slow, &rules()).unwrap();
    assert_eq!((r.event_id, r.count), (7, 3));
}

#[test]
fn same_event_id_in_two_apps_is_not_a_repeat() {
    let records = [
        rec(1, 0, "A", 7, 3),
        rec(2, 0, "B", 7, 3),
        rec(3, 0, "C", 7, 3),
    ];
    assert!(analysis::find_repeat(&records, &rules()).is_none());
}

#[test]
fn time_going_backwards_does_not_wrap() {
    // A later record with an earlier time stamp: the subtraction must stop
    // at zero instead of becoming four billion.
    let records = [
        rec(1, 100, "A", 1, 3),
        rec(2, 50, "A", 2, 3),
        rec(3, 50, "A", 3, 3),
    ];
    let b = analysis::find_burst(&records, &rules());
    assert!(b.is_some());
}

#[test]
fn trigger_is_burst_start_or_last_trouble() {
    let burst = [
        rec(1, 0, "X", 1, 2),
        rec(2, 1, "A", 1, 3),
        rec(3, 1, "A", 2, 3),
        rec(4, 2, "A", 3, 3),
    ];
    assert_eq!(analysis::analyze(&burst, &rules()).trigger, Some(1));

    let single = [rec(1, 0, "A", 1, 3), rec(2, 9, "B", 1, 2)];
    assert_eq!(analysis::analyze(&single, &rules()).trigger, Some(0));

    let clean = [rec(1, 0, "A", 1, 2)];
    assert_eq!(analysis::analyze(&clean, &rules()).trigger, None);
    assert_eq!(analysis::analyze(&[], &rules()).trigger, None);
}

#[test]
fn window_stays_inside_the_recording() {
    let w = timeline::window(10, 1, 5, 8);
    assert_eq!((w.start, w.end), (0, 10));
    let w = timeline::window(10, 9, 5, 8);
    assert_eq!((w.start, w.end), (4, 10));
    let w = timeline::window(3, 0, 0, usize::MAX);
    assert_eq!((w.start, w.end), (0, 3));
}

#[test]
fn line_buffer_cuts_and_cleans() {
    let mut b = LineBuf::<8>::new();
    b.push_untrusted(b"ab\x1b[31mcdefgh");
    assert_eq!(b.as_bytes(), b"ab?[31m");
    assert_eq!(b.as_bytes().len(), 7); // one byte stays free for the zero
}

#[test]
fn rules_are_checked_one_reason_at_a_time() {
    assert_eq!(rules::check(&rules()), Ok(()));
    let bad = |f: fn(&mut Rules)| {
        let mut r = rules();
        f(&mut r);
        rules::check(&r)
    };
    assert_eq!(bad(|r| r.min_type = 0), Err(RulesError::BadMinType));
    assert_eq!(bad(|r| r.min_type = 9), Err(RulesError::BadMinType));
    assert_eq!(bad(|r| r.burst_count = 0), Err(RulesError::BadBurstCount));
    assert_eq!(bad(|r| r.burst_count = 129), Err(RulesError::BadBurstCount));
    assert_eq!(
        bad(|r| r.burst_seconds = 0),
        Err(RulesError::BadBurstSeconds)
    );
    assert_eq!(bad(|r| r.repeat_count = 0), Err(RulesError::BadRepeatCount));
    assert_eq!(
        bad(|r| r.ignore_app = [b'x'; APP_LEN]),
        Err(RulesError::NameNotTerminated)
    );
}

struct Lines(Vec<String>);

impl Sink for Lines {
    fn line(&mut self, text: &mut LineBuf<128>) {
        self.0
            .push(String::from_utf8_lossy(text.as_bytes()).into_owned());
    }
}

#[test]
fn the_report_names_the_culprit_and_marks_the_trigger() {
    let records = [
        rec(1, 0, "A", 1, 3),
        rec(2, 1, "A", 1, 3),
        rec(3, 2, "A", 1, 3),
    ];
    let f = analysis::analyze(&records, &rules());
    let w = timeline::window(records.len(), f.trigger.unwrap(), 5, 8);
    let mut out = Lines(Vec::new());
    report::write(&mut out, &records, &f, &w);

    let all = out.0.join("\n");
    assert!(all.contains("Burst: 3 errors from A"));
    assert!(all.contains("Repeat: event 1 from A 3 times"));
    assert_eq!(out.0.iter().filter(|l| l.starts_with('>')).count(), 1);
}
