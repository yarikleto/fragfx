//! Everything that differs between the platforms. A new platform adds one file here with the same functions;
//! the rest of the program must not check which platform it runs on.
#[cfg(target_os = "macos")]
mod macos;
#[cfg(target_os = "macos")]
pub use macos::*;
#[cfg(unix)]
mod unix;
#[cfg(unix)]
pub use unix::*;

#[cfg(not(target_os = "macos"))]
compile_error!("FragFX does not support this platform yet.");
