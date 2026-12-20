use crate::console;
use analyzer_logic::report::Sink;
use analyzer_logic::text::LineBuf;
use core::ffi::{c_char, c_void};

// (D11.3) The two places a report can go on the spacecraft. The trait they
// plug into, and the code that writes the report, moved to analyzer_logic.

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
