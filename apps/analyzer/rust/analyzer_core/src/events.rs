use analyzer_logic::text::LineBuf;
#[cfg(not(test))]
use core::ffi::c_char;

// (D8.6) Event ids 20 and up are sent from Rust. C uses 1 to 19, see
// analyzer_eventids.h, so no id is ever shared.
pub const INCIDENT_EID: u16 = 20;
pub const REPORT_ERR_EID: u16 = 21;

// (D8.7) cFE's numbers for the severity, copied by hand from the enum
// CFE_EVS_EventType in cfe_evs_extern_typedefs.h. The type that carries them,
// CFE_EVS_EventType_Enum_t, is a typedef of uint16, which is why u16 is the
// right type here and not a 32-bit integer like a plain C enum would be. The
// numbers have been stable for as long as cFS exists, but only a test that
// includes the C header could really prove it, and we have none.
pub const INFORMATION: u16 = 2;
pub const ERROR: u16 = 3;

// (D8.8) Another variadic function, like OS_printf. The format is always
// "%s" and the text is always ours, for the same reason as there: the text
// is data, never a format. A message longer than 122 bytes would be cut by
// EVS anyway, and LineBuf cuts first so that it happens in a place we chose.
// The "-> i32" is cFE's status code, 0 for success.
// (D12.4) Left out under test, for the same reason as in console.rs.
#[cfg(not(test))]
extern "C" {
    fn CFE_EVS_SendEvent(event_id: u16, event_type: u16, spec: *const c_char, ...) -> i32;
}

#[cfg(not(test))]
pub fn send(event_id: u16, event_type: u16, text: &mut LineBuf<122>) {
    // SAFETY: the format and the text are zero-terminated and live until the
    // call returns. The format needs exactly one string and gets one. The
    // result is ignored on purpose: if EVS refuses, there is nobody left
    // to tell (JPL rule 14 asks for that to be written down, so here it is).
    let _ = unsafe {
        CFE_EVS_SendEvent(
            event_id,
            event_type,
            b"%s\0".as_ptr() as *const c_char,
            text.as_c_ptr(),
        )
    };
}

// (D12.5) A variadic C function cannot be written in stable Rust, so the test
// build cannot provide a fake CFE_EVS_SendEvent the way it can for the
// others. Instead the test build gets its own `send`, which writes into a
// list the tests can look at. The border is the only code that differs.
#[cfg(test)]
pub static SENT: std::sync::Mutex<Vec<(u16, u16, String)>> = std::sync::Mutex::new(Vec::new());

#[cfg(test)]
pub fn send(event_id: u16, event_type: u16, text: &mut LineBuf<122>) {
    let text = String::from_utf8_lossy(text.as_bytes()).into_owned();
    SENT.lock().unwrap().push((event_id, event_type, text));
}
