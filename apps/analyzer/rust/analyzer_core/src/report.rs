use crate::analysis::{name_of, Findings};
use crate::console;
use crate::record::Record;
use crate::text::LineBuf;
use crate::timeline::{self, Window};
use core::ffi::{c_char, c_void};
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

pub struct ConsoleSink;

impl Sink for ConsoleSink {
    fn line(&mut self, text: &mut LineBuf<128>) {
        console::line(text);
    }
}

// (D8.14) OSAL, the layer under cFE that hides the operating system. These
// are copied from osapi-file.h. An osal_id_t is a plain 32-bit number, not a
// pointer, which is why the file "descriptor" is a u32 here.
// A flag is one bit in a number, and | combines them (create AND truncate).
const OS_WRITE_ONLY: i32 = 1;
const OS_FILE_FLAG_CREATE: i32 = 0x01;
const OS_FILE_FLAG_TRUNCATE: i32 = 0x02;

extern "C" {
    fn OS_OpenCreate(fd: *mut u32, path: *const c_char, flags: i32, access: i32) -> i32;
    fn OS_write(fd: u32, buffer: *const c_void, nbytes: usize) -> i32;
    fn OS_close(fd: u32) -> i32;
    fn OS_remove(path: *const c_char) -> i32;
}

// (D8.14a) A FileSink is an open file plus a note of whether anything went wrong
// while writing it. The field "fd" is private (no pub): only code in this file
// can touch the descriptor, so nobody can close it behind our back.
pub struct FileSink {
    fd: u32,
    pub failed: bool,
}

impl FileSink {
    // (D8.15) Err carries what OSAL said, a negative number. The path is a C
    // string: the caller builds it in a LineBuf, which keeps the final zero.
    // Result<FileSink, i32> is Rust's "this worked or here is why not": Ok holds
    // the sink, Err holds the number. The caller must look at which it got.
    // "&mut fd" below is an ordinary reference that Rust turns into the raw
    // pointer C wants. Making a raw pointer is safe, using it is not.
    pub fn create(path: &mut LineBuf<64>) -> Result<FileSink, i32> {
        let mut fd = 0u32;
        // SAFETY: `fd` is a valid place to write one u32, and the path ends in a zero.
        let status = unsafe {
            OS_OpenCreate(
                &mut fd,
                path.as_c_ptr() as *const c_char,
                OS_FILE_FLAG_CREATE | OS_FILE_FLAG_TRUNCATE,
                OS_WRITE_ONLY,
            )
        };
        if status == 0 {
            Ok(FileSink { fd, failed: false })
        } else {
            Err(status)
        }
    }

    // (D8.16) The same "write all or say so" rule as in Black Box, because
    // OS_write is allowed to write less than asked without it being an error.
    fn write_all(&mut self, bytes: &[u8]) {
        if self.failed || bytes.is_empty() {
            return;
        }
        // SAFETY: the pointer and length come from one slice.
        let written = unsafe { OS_write(self.fd, bytes.as_ptr() as *const c_void, bytes.len()) };
        if written != bytes.len() as i32 {
            self.failed = true;
        }
    }

    // "self" without & means this call takes the FileSink away from the caller:
    // it is moved in, and Rust will not let anyone use it afterwards. That is how
    // "never close twice" is enforced at compile time instead of by discipline.
    pub fn close(self) -> bool {
        // SAFETY: closing a descriptor we opened and have not closed. `self`
        // is consumed here, so nobody can close it twice.
        let closed = unsafe { OS_close(self.fd) } == 0;
        closed && !self.failed
    }
}

impl Sink for FileSink {
    fn line(&mut self, text: &mut LineBuf<128>) {
        self.write_all(text.as_bytes());
        self.write_all(b"\n");
    }
}

// (D8.17) A half-written report is worse than none, because somebody will
// read it. If anything failed, the file is removed again.
pub fn remove(path: &mut LineBuf<64>) {
    // SAFETY: the path ends in a zero. Failure to remove is not reportable.
    let _ = unsafe { OS_remove(path.as_c_ptr() as *const c_char) };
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
