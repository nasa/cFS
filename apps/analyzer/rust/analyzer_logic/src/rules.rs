use crate::analysis::Rules;

// (D9.15) Why a rule can be refused. A Rust enum is a type that is exactly one
// of a few named things, and the compiler makes every "match" on it list all
// of them. repr(i32) fixes the numbers C will see, so the codes in an event
// or in a log can be looked up here later. The line after is a derive: it
// asks the compiler to write the code that lets us print the enum for
// debugging (Debug), compare two of them with == (PartialEq), and copy them.
// Unlike a C enum, a Rust value of this type can only ever be one of these five.
#[repr(i32)]
#[derive(Debug, PartialEq, Clone, Copy)]
pub enum RulesError {
    BadMinType = -1,
    BadBurstCount = -2,
    BadBurstSeconds = -3,
    BadRepeatCount = -4,
    NameNotTerminated = -5,
}

// (D9.16) A record ring holds 128 events. A burst or a repeat of more than
// that could never be seen, and a rule that can never fire is a mistake
// somebody should hear about when they load it, not months later.
const MAX_COUNT: u16 = 128;
const MAX_SECONDS: u16 = 3600;

// (D9.17) Result<(), E> is how Rust says "this worked, or here is why not".
// A Rust caller who wants to pass the failure on can write check(&r)? and the
// "?" means: if this failed, return the failure from my function right now,
// otherwise go on. C has no such thing, and checks every return value by
// hand, which is exactly what Power of 10 rule 7 asks of it. Here we return
// at the first problem, so the operator learns about one at a time. "1..=4" is
// the range 1 to 4 including the end.
pub fn check(rules: &Rules) -> Result<(), RulesError> {
    if !(1..=4).contains(&rules.min_type) {
        return Err(RulesError::BadMinType);
    }
    if rules.burst_count == 0 || rules.burst_count > MAX_COUNT {
        return Err(RulesError::BadBurstCount);
    }
    if rules.burst_seconds == 0 || rules.burst_seconds > MAX_SECONDS {
        return Err(RulesError::BadBurstSeconds);
    }
    if rules.repeat_count == 0 || rules.repeat_count > MAX_COUNT {
        return Err(RulesError::BadRepeatCount);
    }
    // (D9.18) The same check Black Box makes on its name: the zero must be
    // inside the array, or code further on would read past the end.
    if !rules.ignore_app.contains(&0) {
        return Err(RulesError::NameNotTerminated);
    }
    Ok(())
}
