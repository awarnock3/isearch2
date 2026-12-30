//! The very common words that searches ignore (INDEX::IsStopWord and
//! STOPHASH in src/index.cxx). The lists are read from the C++ sources when
//! this program is compiled, so there is one copy of them.

use crate::search::is_alnum;
use crate::text::{fold_letters, small_letters};
use std::collections::HashSet;

const ENGLISH: &[u8] = include_bytes!("../../src/sw.hxx");
const OTHERS: &[u8] = include_bytes!("../../src/language.hxx");

/// The contents of the string literals in a piece of C++, without those in
/// comments. The lists have no escapes.
fn literals(code: &[u8]) -> Vec<&[u8]> {
    let mut out = Vec::new();
    for line in code.split(|&c| c == b'\n') {
        let mut parts = line.split(|&c| c == b'"');
        loop {
            // Outside of quotes, then inside.
            match parts.next() {
                Some(outside) if !outside.windows(2).any(|w| w == b"//") => {}
                _ => break,
            }
            match parts.next() {
                Some(inside) => out.push(inside),
                None => break,
            }
        }
    }
    out
}

/// What follows `mark`: the comments before it may have quotes.
fn after<'a>(code: &'a [u8], mark: &[u8]) -> &'a [u8] {
    let at = code.windows(mark.len()).position(|w| w == mark);
    &code[at.expect("the C++ word lists have changed") + mark.len()..]
}

pub struct StopWords {
    words: HashSet<Vec<u8>>,
    longest: usize,
}

impl StopWords {
    /// `languages` is as `Iindex -language` takes it: "en", or "de,fr". With
    /// `fold_accents`, the words without their accents are common too.
    pub fn new(languages: &str, fold_accents: bool) -> StopWords {
        let mut words: HashSet<Vec<u8>> = (b'0'..=b'9').chain(b'a'..=b'z').map(|c| vec![c]).collect();
        let mut add = |w: &[u8]| {
            if !w.is_empty() {
                words.insert(w.to_ascii_lowercase());
                if fold_accents && !w.is_ascii() {
                    let mut folded = Vec::new();
                    fold_letters(w, false, &mut folded);
                    words.insert(folded);
                }
            }
        };
        for code in languages.split(',') {
            if code == "en" {
                literals(after(ENGLISH, b"stoplist[]")).into_iter().for_each(&mut add);
            }
            // { "de", "words words " "words" }, ...
            for entry in after(OTHERS, b"LanguageWords[]").split(|&c| c == b'{') {
                let list = literals(entry);
                if list.first() == Some(&code.as_bytes()) {
                    for text in &list[1..] {
                        text.split(|&c| c == b' ').for_each(&mut add);
                    }
                }
            }
        }
        let longest = words.iter().map(Vec::len).max().unwrap_or(0);
        StopWords { words, longest }
    }

    /// INDEX::IsStopWord: the word at the start of `text`, which has at most
    /// `max` characters.
    pub fn contains(&self, text: &[u8], max: usize) -> bool {
        let text = &text[..max.min(text.len())];
        let len = text.iter().take(self.longest + 1).take_while(|&&c| is_alnum(c)).count();
        len > 0 && len <= self.longest && self.words.contains(&small_letters(&text[..len]))
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn english() {
        let s = StopWords::new("en", true);
        assert!(s.words.len() > 390);
        assert!(s.contains(b"the", 3));
        assert!(s.contains(b"The quick", 9));
        assert!(s.contains(b"yourselves", 10));
        assert!(!s.contains(b"patent", 6));
        assert!(!s.contains(b"", 0));
        assert!(!s.contains(b"die", 3));
    }

    #[test]
    fn others() {
        let s = StopWords::new("de,fr,it,rm", false);
        for w in ["die", "für", "zur", "été", "à", "à", "ad", "è", "vus", "x", "7"] {
            assert_eq!(s.contains(w.as_bytes(), w.len()), w != "été", "{w}");
        }
        assert!(!s.contains(b"the", 3));
        assert!(!s.contains(b"or", 2));
        assert!(!StopWords::new("fr", false).contains(b"die", 3));
        assert!(s.contains("MÊME".as_bytes(), 5) && s.contains(b"M\xCAME", 4));
        assert!(!s.contains(b"meme", 4));
        let s = StopWords::new("fr", true);
        assert!(s.contains(b"meme", 4) && s.contains(b"sur", 3) && !s.contains("sûr".as_bytes(), 4));
    }
}
