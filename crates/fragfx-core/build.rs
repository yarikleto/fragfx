//! Takes the version from Makefile, and compiles the camera path rules that the game library also uses.
use std::fs;

fn main() {
    let root = concat!(env!("CARGO_MANIFEST_DIR"), "/../..");
    let makefile = fs::read_to_string(format!("{root}/Makefile")).expect("Makefile");
    let version = makefile
        .lines()
        .find_map(|line| line.strip_prefix("VERSION")?.trim_start().strip_prefix(":="))
        .expect("VERSION := in Makefile");
    println!("cargo:rustc-env=FRAGFX_VERSION={}", version.trim());

    let core = format!("{root}/src/core");
    cc::Build::new()
        .cpp(true)
        .std("c++17")
        .include(&core)
        .file("src/campath.cpp")
        .file(format!("{core}/campath.cpp"))
        .compile("campath");
    for file in ["Makefile", "src/core/campath.cpp", "src/core/campath.h", "crates/fragfx-core/src/campath.cpp"] {
        println!("cargo:rerun-if-changed={root}/{file}");
    }
}
