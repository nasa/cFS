use core::fmt::{self, Write};

// (D7.7) Building a line of text without a heap. Rust's usual String grows
// as needed, and growing means asking the heap for memory, which a cFS app
// should not do while it runs (Power of 10 rule 3, JPL rule 5). LineBuf is
// the opposite: a fixed array that fills up, and when it is full, it cuts.
// A message that is too long being shortened is a much smaller problem
// than a message that needs memory we may not get.
//
// "const N: usize" makes this a generic type: one definition that works for
// any size, chosen where it is used, so LineBuf<128> and LineBuf<64> are two
// different types of different sizes, both fixed while compiling. It is the
// closest thing Rust has to a C array size you can pass around as a parameter.
pub struct LineBuf<const N: usize> {
    bytes: [u8; N],
    len: usize,
}

impl<const N: usize> LineBuf<N> {
    pub fn new() -> Self {
        // (D7.7a) The buffer always needs one spare byte for the final zero,
        // so a size of 0 would make "N - 1" below wrap around to a huge
        // number. This line makes such a LineBuf impossible to create: the
        // assert runs while compiling, like the ones in record.rs.
        const { assert!(N >= 1) };
        LineBuf {
            bytes: [0; N],
            len: 0,
        }
    }

    // (D7.8) Text that came from a file or from another app is not ours to
    // trust. A control character or a byte above 127 in an event message
    // could mess up a terminal, a log or a parser further down the line.
    // Anything that is not a plain printable character becomes a '?'. The
    // range 0x20..0x7f is the space character up to the tilde, the printable
    // ASCII characters, and "b" in front of a character makes it a byte.
    pub fn push_untrusted(&mut self, bytes: &[u8]) {
        for &b in bytes {
            let ch = if (0x20..0x7f).contains(&b) { b } else { b'?' };
            if self.len < N - 1 {
                self.bytes[self.len] = ch;
                self.len += 1;
            }
        }
    }

    // (D7.9) C strings end with a zero byte. We always keep one spare slot
    // (N - 1 above) so that the zero is always there, whatever was written.
    // Returning a raw pointer is safe, it is only using one that is not. The
    // pointer stays valid as long as this LineBuf is alive and not moved, and
    // every caller uses it only inside the call it was made for.
    pub fn as_c_ptr(&mut self) -> *const u8 {
        self.bytes[self.len] = 0;
        self.bytes.as_ptr()
    }

    pub fn as_bytes(&self) -> &[u8] {
        &self.bytes[..self.len]
    }
}

// (D7.10) Plugging into Rust's formatting. write! needs something that
// implements this trait. Returning Ok even when we had to cut is on purpose:
// the formatting machinery stops at the first error, and a half-printed line
// is better than none.
impl<const N: usize> Write for LineBuf<N> {
    fn write_str(&mut self, s: &str) -> fmt::Result {
        self.push_untrusted(s.as_bytes());
        Ok(())
    }
}
