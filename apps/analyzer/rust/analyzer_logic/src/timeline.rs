use crate::analysis::{is_trouble, Burst, Rules};
use crate::record::Record;

// (D7.11) Which record is "the" trigger? A fault leaves many marks, and the
// useful one is the first. If we found a burst, it is the record where the
// burst began. Without a burst, the newest trouble record is the best guess.
// None means everything in the recording is fine. "if let Some(b) = burst" is
// the short way to say "if this Option holds something, call it b and run
// this block". The index we return is always inside the slice, because it
// comes from the slice itself, and window() below relies on that.
pub fn find_trigger(records: &[Record], rules: &Rules, burst: &Option<Burst>) -> Option<usize> {
    if let Some(b) = burst {
        return Some(b.first_index);
    }
    records.iter().rposition(|r| is_trouble(r, rules))
}

// (D11.6) How much of the story to tell: five records of lead-up and eight
// of aftermath. Black Box keeps eight after a trigger as well, which is why
// the numbers match. They moved here from ffi.rs when a second user, the
// ground tool, needed them too.
pub const BEFORE: usize = 5;
pub const AFTER: usize = 8;

// (D7.12) A window is a range of positions in the recording, not a copy of the
// records. Copying fourteen records would be cheap too, but a range cannot
// disagree with the recording about what happened.
pub struct Window {
    pub start: usize,
    pub trigger: usize,
    pub end: usize, // one past the last record, as in a..b
}

pub fn window(len: usize, trigger: usize, before: usize, after: usize) -> Window {
    // (D7.13) usize cannot go below zero, it wraps around, so "trigger minus
    // before" must not be written naively for a trigger near the start.
    let start = trigger.saturating_sub(before);
    let end = trigger.saturating_add(after).saturating_add(1).min(len);
    Window {
        start,
        trigger,
        end,
    }
}

// (D7.14) Seconds from the trigger, negative before it. i64 holds the
// difference of any two u32 values without trouble.
pub fn offset(rec: &Record, trigger: &Record) -> i64 {
    rec.seconds as i64 - trigger.seconds as i64
}

pub fn type_name(event_type: u16) -> &'static str {
    match event_type {
        1 => "debug",
        2 => "info",
        3 => "error",
        4 => "critical",
        _ => "?",
    }
}
