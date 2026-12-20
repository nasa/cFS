// (D2.7) "no_std" says: do not link Rust's standard library. It wants an
// operating system underneath (files, threads, a heap) and we are running
// inside cFS, which has its own ideas about all of those. What stays is
// "core", the part of Rust that needs nothing from the outside. Tests run on
// a normal computer, so they get std back. A line starting with #! is an
// attribute that applies to the whole crate, and cfg_attr means "only when".
#![cfg_attr(not(test), no_std)]

pub mod analysis;
pub mod bb;
pub mod console;
pub mod events;
pub mod ffi;
// (D3.3) A module is one file of the crate. This line pulls src/record.rs in,
// and "pub" lets other crates and C see what it exports.
pub mod record;
pub mod report;
pub mod rules;
pub mod text;
pub mod timeline;

// (D2.8) Without std, somebody has to say what a panic does. A panic is
// Rust's reaction to a bug it notices at run time, such as an array index
// past the end. cFS has a function for leaving an app in an orderly way, so
// we call it. 3 is CFE_ES_RunStatus_APP_ERROR, copied by hand from cFE for
// now. The "-> !" says this function never returns, and the "_" in front of
// the argument says we know we are not using it.
#[cfg(not(test))]
#[panic_handler]
fn panic(_info: &core::panic::PanicInfo) -> ! {
    // (D2.9) This is the first time we meet "extern" and "unsafe", and you
    // will see them in every chapter from here on. "extern "C"" declares a
    // function that is written in C and lives somewhere else. Rust has to
    // take our word for its name and its arguments, it cannot look inside.
    // That is exactly why calling it needs the word "unsafe": inside an unsafe
    // block the compiler stops checking the things it normally guarantees
    // (that pointers are valid, that nothing is changed from two places at
    // once) and we promise to have checked them ourselves. It does not
    // switch the compiler off, everything else is still checked. The comment
    // that starts with SAFETY says what we promised, and every unsafe block in
    // this project has one.
    extern "C" {
        fn CFE_ES_ExitApp(status: u32);
    }
    // SAFETY: CFE_ES_ExitApp takes a plain number and has no other
    // requirements. It should not return, the loop is for the compiler.
    unsafe { CFE_ES_ExitApp(3) };
    loop {}
}

// (D5.22) The first time real code (slices, bounds checks) joined the library,
// cFE refused to load the app: "undefined symbol: rust_eh_personality". Rust's
// own "core" library ships already compiled, with the option to unwind the
// stack on a panic, and the code that handles that expects this function to
// exist. We set panic to "abort", so it is never called, but the linker
// still looks for it. An empty function satisfies the linker and nothing
// else. The name is fixed by the compiler, hence the no_mangle. If your own
// build ever fails to load with some other "undefined symbol: rust_...", the
// cause is the same: a piece of the precompiled core library wants a hook
// that a no_std build must provide itself.
#[cfg(not(test))]
#[no_mangle]
pub extern "C" fn rust_eh_personality() {}

// (D2.10) The first function C can call. Three things in one line. "pub" makes
// it visible outside the crate. "extern "C"" picks the C calling convention,
// the agreement about where arguments and the result are placed in registers,
// so a C caller and a Rust function understand each other (this agreement is
// called an ABI). And "no_mangle" keeps the symbol's name exactly as written:
// without it Rust would rename the function to something unreadable that
// encodes its module and type information, and the C linker would not find
// "analyzer_core_version". u32 is an unsigned 32-bit integer, the same as
// cFS's uint32.
#[no_mangle]
pub extern "C" fn analyzer_core_version() -> u32 {
    1
}
