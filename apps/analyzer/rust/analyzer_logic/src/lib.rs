// (D11.5) The same no_std as in the border crate. Code that is allowed to
// use std can always use core's parts, but the reverse is not true, so the
// shared logic limits itself to the smaller set.
#![cfg_attr(not(test), no_std)]

pub mod analysis;
// (D3.3) A module is one file of the crate. This line pulls src/record.rs in,
// and "pub" lets other crates and C see what it exports.
pub mod record;
pub mod report;
pub mod rules;
pub mod text;
pub mod timeline;

#[cfg(test)]
mod tests;
