//! Takes the version from Makefile, and compiles the rules for camera paths, kills and layers that the game library also uses.
use std::fs;

const SHARED: [&str; 7] = ["campath", "killrules", "layers", "looks", "materials", "pathfile", "text"];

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
        .files(["src/campath.cpp", "src/killrules.cpp", "src/layers.cpp"])
        .files(SHARED.map(|name| format!("{core}/{name}.cpp")))
        .compile("shared");
    let sources = SHARED.iter().flat_map(|name| [format!("src/core/{name}.cpp"), format!("src/core/{name}.h")]);
    let own = [
        "Makefile",
        "src/core/rotation.h",
        "crates/fragfx-core/src/campath.cpp",
        "crates/fragfx-core/src/killrules.cpp",
        "crates/fragfx-core/src/layers.cpp",
    ];
    for file in sources.chain(own.map(String::from)) {
        println!("cargo:rerun-if-changed={root}/{file}");
    }
}
