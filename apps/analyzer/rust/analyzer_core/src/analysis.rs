use crate::record::{Record, APP_LEN};

// (D5.10) From this file on, the code is plain safe Rust: no raw pointers, no
// unsafe. All of the risky work happens at the border in ffi.rs, which hands
// us an ordinary slice of records. That is the payoff of the wrapper idea in
// chapter D4: the interesting logic can be read, and tested, without worrying
// about memory at all.

// (D5.11) Event severities as cFE numbers them. "Error" and up is what we call
// trouble. The numbers are copied from cFE by hand, which is not great, and
// the rules table will take them over in a later step.
pub const TYPE_ERROR: u16 = 3;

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
fn name_of(app: &[u8; APP_LEN]) -> &[u8] {
    let end = app.iter().position(|&b| b == 0).unwrap_or(APP_LEN);
    &app[..end]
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

    pub fn add(&mut self, rec: &Record) {
        if rec.event_type < TYPE_ERROR {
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

pub fn score(records: &[Record]) -> Scores {
    let mut scores = Scores::new();
    for rec in records {
        scores.add(rec);
    }
    scores
}
