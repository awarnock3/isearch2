//! Compiles the stemmers and the FTS5 tokenizer of the C++ Isearch, so that both
//! programs have the same rules for `Iindex -stem`.

fn main() {
    let snowball = "../vendor/snowball";
    let mut c = cc::Build::new();
    for file in ["runtime/api.c", "runtime/snowball_runtime.c"] {
        c.file(format!("{snowball}/{file}"));
    }
    for language in ["english", "french", "german", "italian"] {
        c.file(format!("{snowball}/src_c/stem_UTF_8_{language}.c"));
    }
    c.warnings(false).compile("snowball");
    cc::Build::new()
        .cpp(true)
        .std("c++17")
        .file("../src/stem.cxx")
        .file("../src/stemfts.cxx")
        .compile("isearch_stem");
    for path in ["../src/stem.cxx", "../src/stem.hxx", "../src/stemfts.cxx", "../src/stemfts.hxx", snowball] {
        println!("cargo:rerun-if-changed={path}");
    }
}
