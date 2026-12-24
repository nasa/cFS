use analyzer_logic::record::{Record, APP_LEN, TEXT_LEN};
use std::fmt;

// (D11.10) The size and layout of the file are written down in
// blackbox_lib.h as BLACKBOX_FileHeader_t. These are the same numbers, in
// Rust. They are copied by hand, so a test (and the version field) must catch
// the day they stop matching.
pub const HEADER_LEN: usize = 20;
pub const RECORD_LEN: usize = 96;
pub const MAGIC: &[u8; 4] = b"BBOX";
pub const VERSION: u16 = 1;

// (D11.11) Nothing about a Black Box file is larger than a few kilobytes. If
// somebody points the tool at a gigabyte, it is the wrong file, and reading it
// into memory would only be a way to run out of it.
pub const MAX_FILE: usize = 1024 * 1024;

// (D11.4a) An enum whose variants can carry data: BadVersion(u16) holds the
// version it found, LengthMismatch holds two numbers, by name. That is what
// lets the message say what was wrong instead of just "bad file". The derive
// lines write the code for printing it in a debugger (Debug) and for
// comparing two values (PartialEq), which the tests use.
#[derive(Debug, PartialEq)]
pub enum ParseError {
    TooShort,
    TooLong,
    BadMagic,
    BadVersion(u16),
    BadRecordSize(u16),
    LengthMismatch { expected: u64, actual: u64 },
    BadChecksum { stored: u32, computed: u32 },
}

// "impl fmt::Display" is what makes {} work on a ParseError in format strings,
// so main can print the reason straight into its message.
impl fmt::Display for ParseError {
    fn fmt(&self, f: &mut fmt::Formatter) -> fmt::Result {
        match self {
            ParseError::TooShort => write!(f, "file is shorter than the {HEADER_LEN}-byte header"),
            ParseError::TooLong => write!(
                f,
                "file is larger than {MAX_FILE} bytes, this is not a Black Box file"
            ),
            ParseError::BadMagic => write!(f, "does not start with BBOX, not a Black Box file"),
            ParseError::BadVersion(v) => write!(
                f,
                "file format version {v}, this tool reads version {VERSION}"
            ),
            ParseError::BadRecordSize(n) => write!(
                f,
                "records are {n} bytes in this file, this tool expects {RECORD_LEN}"
            ),
            ParseError::LengthMismatch { expected, actual } => {
                write!(
                    f,
                    "header promises {expected} bytes of file, there are {actual}"
                )
            }
            ParseError::BadChecksum { stored, computed } => {
                write!(f, "checksum is 0x{stored:04X} in the header but the records give 0x{computed:04X}")
            }
        }
    }
}

// A Vec is Rust's growable array and it lives on the heap. That would be
// forbidden on the spacecraft, but this program runs on the ground, where
// the rule that applies is a different one: never trust the input.
pub struct Parsed {
    pub trigger_sequence: u32,
    pub records: Vec<Record>,
}

// (D11.12) The checksum cFE uses for CFE_MISSION_ES_CRC_16: CRC-16 with the
// reflected polynomial 0xA001 and a start value of zero, one bit at a time.
// It is slow and short, and for a few kilobytes that is the right trade.
// The usual way to read a whole file is std::fs::read, but it first allocates
// as much memory as the file is long: a gigabyte file, or a device that never
// ends, would be read in full before our size check ever ran. So the limit
// is applied while reading. "take" stops after MAX_FILE + 1 bytes (one more than
// allowed, so that parse() can see the file was too big and say so).
pub fn read_limited(path: &str) -> Result<Vec<u8>, String> {
    use std::io::Read;

    let file = std::fs::File::open(path).map_err(|e| format!("cannot open {path}: {e}"))?;
    let mut bytes = Vec::new();
    file.take(MAX_FILE as u64 + 1)
        .read_to_end(&mut bytes)
        .map_err(|e| format!("cannot read {path}: {e}"))?;
    Ok(bytes)
}

pub fn crc16(data: &[u8]) -> u32 {
    let mut crc: u16 = 0;
    for &byte in data {
        crc ^= byte as u16;
        for _ in 0..8 {
            crc = if crc & 1 != 0 {
                (crc >> 1) ^ 0xA001
            } else {
                crc >> 1
            };
        }
    }
    crc as u32
}

// These two index into the slice and would panic if it were too short. They
// are only called after parse() has checked the length, which is the reason
// the length check comes first and is not a detail.
fn u16_at(b: &[u8], at: usize) -> u16 {
    u16::from_le_bytes([b[at], b[at + 1]])
}

fn u32_at(b: &[u8], at: usize) -> u32 {
    u32::from_le_bytes([b[at], b[at + 1], b[at + 2], b[at + 3]])
}

// (D11.13) The file came from a spacecraft, through who knows how many
// radios, disks and hands. Every field is checked before it is used for
// anything: length before indexing, count before multiplying, checksum
// before believing a single record. All numbers are read as little-endian
// because that is what an x86 or ARM flight computer writes. A big-endian
// machine would need its own version number.
pub fn parse(bytes: &[u8]) -> Result<Parsed, ParseError> {
    if bytes.len() > MAX_FILE {
        return Err(ParseError::TooLong);
    }
    if bytes.len() < HEADER_LEN {
        return Err(ParseError::TooShort);
    }
    if &bytes[0..4] != MAGIC {
        return Err(ParseError::BadMagic);
    }
    let version = u16_at(bytes, 4);
    if version != VERSION {
        return Err(ParseError::BadVersion(version));
    }
    let record_size = u16_at(bytes, 6);
    if record_size as usize != RECORD_LEN {
        return Err(ParseError::BadRecordSize(record_size));
    }

    // (D11.14) 64-bit arithmetic: a count taken from the file, times 96, could
    // overflow a 32-bit number and come out small and plausible. In Rust an
    // overflow in release mode wraps silently, so the width is our defence.
    let count = u32_at(bytes, 8);
    let expected = HEADER_LEN as u64 + count as u64 * RECORD_LEN as u64;
    if expected != bytes.len() as u64 {
        return Err(ParseError::LengthMismatch {
            expected,
            actual: bytes.len() as u64,
        });
    }

    let body = &bytes[HEADER_LEN..];
    let stored = u32_at(bytes, 16);
    let computed = crc16(body);
    if stored != computed {
        return Err(ParseError::BadChecksum { stored, computed });
    }

    // chunks_exact cuts the body into pieces of exactly RECORD_LEN bytes (the
    // length check above guarantees there is no remainder), map turns each
    // piece into a Record, and collect gathers the results into a Vec.
    let records = body.chunks_exact(RECORD_LEN).map(record_from).collect();
    Ok(Parsed {
        trigger_sequence: u32_at(bytes, 12),
        records,
    })
}

// (D11.15) Building a Record field by field from bytes, instead of casting the
// buffer to a pointer to Record. A cast would need the buffer to be aligned
// and the same byte order as this computer, and it would be undefined
// behaviour if either was wrong. Copying is slower and has no such rules.
fn record_from(b: &[u8]) -> Record {
    let mut app = [0u8; APP_LEN];
    let mut text = [0u8; TEXT_LEN];
    app.copy_from_slice(&b[12..12 + APP_LEN]);
    text.copy_from_slice(&b[32..32 + TEXT_LEN]);

    Record {
        sequence: u32_at(b, 0),
        seconds: u32_at(b, 4),
        event_id: u16_at(b, 8),
        event_type: u16_at(b, 10),
        app,
        text,
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    // (D12.9) A file as Black Box writes it, built by hand, so every test can
    // damage exactly one thing.
    fn file(count: u32, body: &[u8]) -> Vec<u8> {
        let mut f = Vec::new();
        f.extend_from_slice(MAGIC);
        f.extend_from_slice(&VERSION.to_le_bytes());
        f.extend_from_slice(&(RECORD_LEN as u16).to_le_bytes());
        f.extend_from_slice(&count.to_le_bytes());
        f.extend_from_slice(&7u32.to_le_bytes());
        f.extend_from_slice(&crc16(body).to_le_bytes());
        f.extend_from_slice(body);
        f
    }

    fn two_records() -> Vec<u8> {
        let mut body = vec![0u8; 2 * RECORD_LEN];
        body[0] = 1; // sequence 1
        body[RECORD_LEN] = 2; // sequence 2
        body[12..15].copy_from_slice(b"APP");
        file(2, &body)
    }

    #[test]
    fn crc_matches_the_published_check_value() {
        // The standard test string for CRC-16/ARC, the algorithm cFE calls CRC_16.
        assert_eq!(crc16(b"123456789"), 0xBB3D);
    }

    #[test]
    fn a_good_file_parses() {
        let p = parse(&two_records()).unwrap();
        assert_eq!((p.records.len(), p.trigger_sequence), (2, 7));
        assert_eq!((p.records[0].sequence, p.records[1].sequence), (1, 2));
        assert_eq!(&p.records[0].app[..3], b"APP");
    }

    #[test]
    fn an_empty_recording_is_fine() {
        assert_eq!(parse(&file(0, &[])).unwrap().records.len(), 0);
    }

    #[test]
    fn short_or_foreign_files_are_refused() {
        assert_eq!(parse(&[]).err(), Some(ParseError::TooShort));
        assert_eq!(parse(b"BBOX").err(), Some(ParseError::TooShort));
        let mut f = two_records();
        f[0] = b'X';
        assert_eq!(parse(&f).err(), Some(ParseError::BadMagic));
    }

    #[test]
    fn other_versions_and_record_sizes_are_refused() {
        let mut f = two_records();
        f[4] = 2;
        assert_eq!(parse(&f).err(), Some(ParseError::BadVersion(2)));
        let mut f = two_records();
        f[6] = 100;
        assert_eq!(parse(&f).err(), Some(ParseError::BadRecordSize(100)));
    }

    #[test]
    fn a_lying_count_cannot_make_us_read_past_the_file() {
        let mut f = two_records();
        f[8..12].copy_from_slice(&u32::MAX.to_le_bytes());
        assert!(matches!(
            parse(&f).err(),
            Some(ParseError::LengthMismatch { .. })
        ));
        let mut f = two_records();
        f.push(0); // one stray byte at the end
        assert!(matches!(
            parse(&f).err(),
            Some(ParseError::LengthMismatch { .. })
        ));
    }

    #[test]
    fn a_single_flipped_bit_is_caught() {
        let mut f = two_records();
        f[HEADER_LEN + 50] ^= 1;
        assert!(matches!(
            parse(&f).err(),
            Some(ParseError::BadChecksum { .. })
        ));
    }

    #[test]
    fn huge_files_are_not_read() {
        assert_eq!(
            parse(&vec![0u8; MAX_FILE + 1]).err(),
            Some(ParseError::TooLong)
        );
    }
}
