Snowball 3.2.1 stemmers (BSD licence, see COPYING), from
https://snowballstem.org/dist/libstemmer_c-3.2.1.tar.gz
SHA-256 15f082325f4a9aa5402eaa4af4a97edcac2b5afe96267dde42797de3fc2949e3

Only the UTF-8 stemmers for English, French, German and Italian are here, with
their runtime. The files are not changed. `src/stem.cxx` uses them, for
`Iindex -stem`. They decide how words are indexed. After an update, give `StemRules`
in `src/idb.cxx` another number: databases made with `-stem` must then be
indexed again, and Isearch says so.
