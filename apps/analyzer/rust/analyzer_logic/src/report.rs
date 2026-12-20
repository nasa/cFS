use crate::analysis::{name_of, Findings};
use crate::record::Record;
use crate::text::LineBuf;
use crate::timeline::{self, Window};
use core::fmt::Write;

// (D8.13) Where does a report line go? To a file when we can, to the console
// when we cannot. Both do the same thing with a line, so both fit behind one
// trait: a list of things a type must be able to do. The code that writes the
// report does not know, or need to know, which one it was handed. If you know
// C, think of a struct of function pointers, but checked by the compiler:
// "impl Sink for X" below is the promise that X has every function the trait
// lists, and the compiler refuses to build if one is missing.
pub trait Sink {
    fn line(&mut self, text: &mut LineBuf<128>);
}

fn text_of(bytes: &[u8]) -> &str {
    core::str::from_utf8(bytes).unwrap_or("?")
}

// (D8.18) The report itself: what was found, then the timeline. It is the same
// text whether it goes to a file or the console, and a person is going to read it
// at two in the morning, so it says things in words.
// "<S: Sink>" makes this function generic: it works for any type S that
// implements Sink, and the compiler writes one copy per type actually used.
pub fn write<S: Sink>(sink: &mut S, records: &[Record], findings: &Findings, win: &Window) {
    let mut line = LineBuf::<128>::new();
    let trigger = &records[win.trigger];

    let _ = write!(line, "Black Box recording: {} records", records.len());
    sink.line(&mut line);

    let mut line = LineBuf::<128>::new();
    let _ = write!(
        line,
        "Trouble began at record #{} ({})",
        trigger.sequence,
        text_of(name_of(&trigger.app))
    );
    sink.line(&mut line);

    if let Some(worst) = findings.scores.worst() {
        let mut line = LineBuf::<128>::new();
        let _ = write!(
            line,
            "Most errors: {} with {} of {}",
            text_of(name_of(&worst.app)),
            worst.errors,
            findings.scores.total
        );
        sink.line(&mut line);
    }
    if let Some(burst) = &findings.burst {
        let mut line = LineBuf::<128>::new();
        let _ = write!(
            line,
            "Burst: {} errors from {}",
            burst.count,
            text_of(name_of(&burst.app))
        );
        sink.line(&mut line);
    }
    if let Some(repeat) = &findings.repeat {
        let mut line = LineBuf::<128>::new();
        let _ = write!(
            line,
            "Repeat: event {} from {} {} times",
            repeat.event_id,
            text_of(name_of(&repeat.app)),
            repeat.count
        );
        sink.line(&mut line);
    }

    let mut line = LineBuf::<128>::new();
    let _ = write!(line, "Timeline (seconds from the trigger, > marks it):");
    sink.line(&mut line);

    for (i, rec) in records[win.start..win.end].iter().enumerate() {
        let mut line = LineBuf::<128>::new();
        let mark = if win.start + i == win.trigger {
            '>'
        } else {
            ' '
        };

        let _ = write!(
            line,
            "{} {:+4}s {:<10} {:>4} {:<8} ",
            mark,
            timeline::offset(rec, trigger),
            text_of(name_of(&rec.app)),
            rec.event_id,
            timeline::type_name(rec.event_type)
        );
        line.push_untrusted(name_of(&rec.text));
        sink.line(&mut line);
    }
}
