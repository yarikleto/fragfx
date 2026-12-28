use std::ffi::CString;
use std::os::unix::ffi::OsStrExt;
use std::os::unix::net::UnixStream;
use std::os::unix::process::CommandExt;
use std::path::Path;
use std::process::{Child, Command, Stdio};
use std::sync::atomic::{AtomicBool, Ordering};

fn access(path: &Path, mode: i32) -> bool {
    CString::new(path.as_os_str().as_bytes()).is_ok_and(|p| unsafe { libc::access(p.as_ptr(), mode) } == 0)
}

pub fn is_program(path: &Path) -> bool {
    path.is_file() && access(path, libc::X_OK)
}

pub fn can_write(folder: &Path) -> bool {
    folder.is_dir() && access(folder, libc::W_OK)
}

pub(super) fn is_running(name: &str) -> bool {
    let ask =
        |pgrep: &str| Command::new(pgrep).args(["-x", "-q", name]).stdout(Stdio::null()).stderr(Stdio::null()).status();
    ask("pgrep").or_else(|_| ask("/usr/bin/pgrep")).is_ok_and(|s| s.success())
}

pub fn run_instead(mut command: Command) -> std::io::Error {
    command.exec()
}

pub fn interruption() -> &'static AtomicBool {
    static INTERRUPTED: AtomicBool = AtomicBool::new(false);
    extern "C" fn interrupt(_: libc::c_int) {
        INTERRUPTED.store(true, Ordering::Relaxed);
    }
    for signal in [libc::SIGINT, libc::SIGTERM, libc::SIGHUP] {
        unsafe { libc::signal(signal, interrupt as extern "C" fn(libc::c_int) as libc::sighandler_t) };
    }
    &INTERRUPTED
}

pub type Connection = UnixStream;

pub fn connect(address: &Path) -> std::io::Result<Connection> {
    UnixStream::connect(address)
}

pub fn ask_to_end(process: &Child) {
    unsafe { libc::kill(process.id() as i32, libc::SIGTERM) };
}

pub(super) fn limit_open_files(command: &mut Command, count: libc::rlim_t) {
    unsafe {
        command.pre_exec(move || {
            let mut limit = libc::rlimit { rlim_cur: 0, rlim_max: 0 };
            if libc::getrlimit(libc::RLIMIT_NOFILE, &mut limit) != 0 {
                return Err(std::io::Error::last_os_error());
            }
            limit.rlim_cur = count.min(limit.rlim_max);
            if libc::setrlimit(libc::RLIMIT_NOFILE, &limit) != 0 {
                return Err(std::io::Error::last_os_error());
            }
            Ok(())
        });
    }
}
