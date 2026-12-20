use crate::record::{Record, APP_LEN};

// (D5.10) From this file on, the code is plain safe Rust: no raw pointers, no
// unsafe. All of the risky work happens at the border in ffi.rs, which hands
// us an ordinary slice of records. That is the payoff of the wrapper idea in
// chapter D4: the interesting logic can be read, and tested, without worrying
// about memory at all.

// (D6.5) What counts as trouble is now a setting and not a number buried in
// the code. C owns the real values and hands us a pointer. The four numbers
// are u16, so they take eight bytes and the name that follows starts on a
// boundary of two with no padding. It is repr(C) because C
// fills it in and Rust reads it: the same struct is ANALYZER_Rules_t in
// analyzer_core.h. The text after // on a field is an ordinary comment.
#[repr(C)]
#[derive(Clone, Copy)]
pub struct Rules {
    pub min_type: u16, // events of this severity or worse count as trouble, 3 is "error"
    pub burst_count: u16, // this many trouble events from one app ...
    pub burst_seconds: u16, // ... within this many seconds make a burst
    pub repeat_count: u16, // the same event this many times makes a repeat
    pub ignore_app: [u8; APP_LEN], // (D8.3) events from this app are never trouble, "" for none
}

const _: () = assert!(core::mem::size_of::<Rules>() == 28);

// (D8.4) Why would we ignore an app? Because of ourselves. From now on the
// Analyzer talks: it sends events, and one of them says that writing a report
// failed. Black Box records that event, an error starts a capture, and the
// analysis of that capture finds an error from the Analyzer ... the same
// loop that chapter C8 closed in Black Box. C passes our own name in here.
pub fn is_trouble(rec: &Record, rules: &Rules) -> bool {
    rec.event_type >= rules.min_type && name_of(&rec.app) != name_of(&rules.ignore_app)
}

// (D5.12) How many different apps we keep a score for. A fixed number, because
// there is no heap in here: Power of 10 rule 3, JPL rule 5. A cFS system of
// this size has a dozen apps at most and a handful of them misbehave at
// once, so eight is a deliberate guess. Apps that do not fit are counted
// together in "other" so their errors are not lost, only their names.
pub const MAX_APPS: usize = 8;

// (D5.13) A struct groups values, like a C struct. "pub" on each field lets
// other files read it. The derive line lets an AppScore be copied by simple
// assignment, which the array initialisation below needs.
#[derive(Clone, Copy)]
pub struct AppScore {
    pub app: [u8; APP_LEN],
    pub errors: u32,
}

pub struct Scores {
    pub apps: [AppScore; MAX_APPS],
    pub used: usize,
    pub other: u32,
    pub total: u32,
}

// (D5.14) A record's app name is a C string: bytes up to the first zero. The
// array is 20 bytes long no matter how short the name is, so comparing whole
// arrays would be wrong if the bytes after the zero were ever different.
// The result &[u8] is a slice that borrows from the argument: it points into
// the same memory and cannot outlive it. Rust works out the connection by itself.
pub fn name_of(field: &[u8]) -> &[u8] {
    let end = field.iter().position(|&b| b == 0).unwrap_or(field.len());
    &field[..end]
}

// (D5.15) "impl Scores" is where the functions that belong to the type live.
// A function whose first argument is "&mut self" is a method: it can change
// the Scores it is called on, borrowing it for the duration of the call, and
// nobody else can use it meanwhile. Plain "&self" only looks.
impl Scores {
    pub fn new() -> Scores {
        Scores {
            apps: [AppScore {
                app: [0; APP_LEN],
                errors: 0,
            }; MAX_APPS],
            used: 0,
            other: 0,
            total: 0,
        }
    }

    // (D5.16) Find the app's row, or start a new one. The answer is an Option:
    // either Some(a mutable reference to the row) or None, which here means
    // "all eight rows are taken". Rust has no null reference, so a function that
    // might have nothing to return must say so in its type, and the caller
    // is forced by "match" to handle both cases. `|s| ...` is a closure, a tiny
    // unnamed function, and "position" returns the index of the first element
    // for which it says true. The loop is bounded by
    // `used`, which can never be more than MAX_APPS (Power of 10 rule 2).
    fn row_for(&mut self, app: &[u8; APP_LEN]) -> Option<&mut AppScore> {
        let name = name_of(app);
        let found = self.apps[..self.used]
            .iter()
            .position(|s| name_of(&s.app) == name);

        match found {
            Some(i) => Some(&mut self.apps[i]),
            None if self.used < MAX_APPS => {
                self.apps[self.used].app = *app;
                self.used += 1;
                Some(&mut self.apps[self.used - 1])
            }
            None => None,
        }
    }

    pub fn add(&mut self, rec: &Record, rules: &Rules) {
        if !is_trouble(rec, rules) {
            return;
        }
        self.total += 1;
        match self.row_for(&rec.app) {
            Some(row) => row.errors += 1,
            None => self.other += 1,
        }
    }

    // (D5.17) The app with the most errors. Ties go to the one seen first,
    // so the answer does not change from run to run.
    pub fn worst(&self) -> Option<&AppScore> {
        let mut best: Option<&AppScore> = None;
        for s in &self.apps[..self.used] {
            if best.map_or(true, |b| s.errors > b.errors) {
                best = Some(s);
            }
        }
        best
    }
}

pub fn score(records: &[Record], rules: &Rules) -> Scores {
    let mut scores = Scores::new();
    for rec in records {
        scores.add(rec, rules);
    }
    scores
}

#[derive(Clone, Copy)]
pub struct Burst {
    pub app: [u8; APP_LEN],
    pub count: u32,
    pub first_index: usize, // (D7.2) position in the recording, the timeline starts from here
}

#[derive(Clone, Copy)]
pub struct Repeat {
    pub app: [u8; APP_LEN],
    pub event_id: u16,
    pub count: u32,
}

// (D6.6) A burst is trouble that arrives fast: one app, many errors, a short
// time. For every trouble record we count how many more from the same app
// follow within the window, and keep the biggest crowd. That is two nested
// loops over at most 128 records, a little over sixteen thousand steps in
// the worst case, and both loops have a visible end (Power of 10 rule 2).
// A smarter algorithm would be faster and harder to trust, and nothing here
// is in a hurry.
//
// Reading the loops: "records.iter().enumerate()" walks the records and hands
// us each one together with its position i. "&records[i..]" is the slice
// from position i to the end, so we only look at records that are not older
// than the first. "continue" skips to the next round. The result is an
// Option<Burst>: Some(a burst) if we found one, None if not, and "best" starts
// as None. map_or(true, |b| ...) means "if best is None, say yes, otherwise ask
// the question". A closure is |b| ..., a small function with no name.
pub fn find_burst(records: &[Record], rules: &Rules) -> Option<Burst> {
    let mut best: Option<Burst> = None;

    for (i, first) in records.iter().enumerate() {
        if !is_trouble(first, rules) {
            continue;
        }
        let mut count = 0u32;
        for later in &records[i..] {
            // (D6.7) Seconds are unsigned, so subtracting a later time from
            // an earlier one would wrap around to a huge number instead of
            // going negative. saturating_sub stops at zero.
            let age = later.seconds.saturating_sub(first.seconds);
            if is_trouble(later, rules)
                && name_of(&later.app) == name_of(&first.app)
                && age <= rules.burst_seconds as u32
            {
                count += 1;
            }
        }
        if count >= rules.burst_count as u32 && best.map_or(true, |b| count > b.count) {
            best = Some(Burst {
                app: first.app,
                count,
                first_index: i,
            });
        }
    }
    best
}

// (D6.8) A repeat is the same complaint again and again, however slowly. It
// is a different kind of clue: a burst says "something just broke", a
// repeat says "something keeps being wrong". The identity of an event is
// the pair (app, event id), because ids are only unique inside one app.
pub fn find_repeat(records: &[Record], rules: &Rules) -> Option<Repeat> {
    let mut best: Option<Repeat> = None;

    for first in records {
        if !is_trouble(first, rules) {
            continue;
        }
        // (D6.9) Only trouble is counted. Event 7 from an app can be an error
        // today and, after an update, an information message with the same
        // number. Counting both would turn a quiet message into evidence.
        // "filter" keeps the records for which the closure says true, and
        // "count" is how many survived.
        let count = records
            .iter()
            .filter(|r| {
                r.event_type >= rules.min_type
                    && r.event_id == first.event_id
                    && name_of(&r.app) == name_of(&first.app)
            })
            .count() as u32;
        if count >= rules.repeat_count as u32 && best.map_or(true, |b| count > b.count) {
            best = Some(Repeat {
                app: first.app,
                event_id: first.event_id,
                count,
            });
        }
    }
    best
}

// (D8.5) Everything an analysis finds, in one value, so the part that reports
// does not have to run the rules again or know how they work.
pub struct Findings {
    pub scores: Scores,
    pub burst: Option<Burst>,
    pub repeat: Option<Repeat>,
    pub trigger: Option<usize>,
}

pub fn analyze(records: &[Record], rules: &Rules) -> Findings {
    let burst = find_burst(records, rules);
    let repeat = find_repeat(records, rules);
    let trigger = crate::timeline::find_trigger(records, rules, &burst);

    Findings {
        scores: score(records, rules),
        burst,
        repeat,
        trigger,
    }
}
