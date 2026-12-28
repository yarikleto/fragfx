use std::fs;

const SHARED: [&str; 12] = [
    "campath",
    "effects",
    "formats",
    "killrules",
    "layers",
    "looks",
    "materials",
    "outputs",
    "pathfile",
    "presets",
    "shutter",
    "text",
];
const HEADERS: [&str; 2] = ["effectprogram", "rotation"];
const HEVC: &str = "src/platform/macos/hevc.cpp";
const SLOW_TO_OPTIMIZE: &str = "effect_symbol_table.cpp";

fn compile_reshade(root: &str) {
    let folder = format!("{root}/third_party/reshade/source");
    let files = fs::read_dir(&folder).expect("third_party/reshade").map(|file| file.unwrap().path());
    let (slow, usual): (Vec<_>, Vec<_>) = files
        .filter(|file| file.extension().is_some_and(|e| e == "cpp"))
        .partition(|file| file.ends_with(SLOW_TO_OPTIMIZE));
    let build = || {
        let mut build = cc::Build::new();
        build.cpp(true).std("c++17").warnings(false).flag("-w").flag("-Wno-c++11-narrowing").define("NDEBUG", None);
        build.include(format!("{root}/third_party/stand-ins"));
        build
    };
    build().files(usual).compile("reshade");
    build().files(slow).opt_level(1).compile("reshade-symbols");
}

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
        .flag(format!("-isystem{root}/third_party/reshade/source"))
        .files(["src/campath.cpp", "src/killrules.cpp", "src/layers.cpp", "src/outputs.cpp"])
        .file(format!("{root}/{HEVC}"))
        .file(format!("{core}/glsl.cpp"))
        .files(SHARED.map(|name| format!("{core}/{name}.cpp")))
        .compile("shared");
    compile_reshade(root);
    let sources = SHARED.iter().flat_map(|name| [format!("src/core/{name}.cpp"), format!("src/core/{name}.h")]);
    let headers = HEADERS.map(|name| format!("src/core/{name}.h"));
    let own = [
        "Makefile",
        "third_party",
        "src/core/glsl.cpp",
        "src/platform/hevc.h",
        HEVC,
        "crates/fragfx-core/src/campath.cpp",
        "crates/fragfx-core/src/killrules.cpp",
        "crates/fragfx-core/src/layers.cpp",
        "crates/fragfx-core/src/outputs.cpp",
    ];
    for file in sources.chain(headers).chain(own.map(String::from)) {
        println!("cargo:rerun-if-changed={root}/{file}");
    }
}
