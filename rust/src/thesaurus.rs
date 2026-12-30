//! Synonyms: THESAURUS in src/thesaurus.cxx and SQUERY::ExpandQuery in
//! src/squery.cxx.
//!
//! `<stem>.syn` has a line `TERM=SYNONYM+SYNONYM` for each line of the user's
//! file. `.spx` and `.scx` say where the terms and the synonyms begin in it.

use crate::query::{Op, Operator, Term};
use crate::text::fold_letters;
use std::path::{Path, PathBuf};

/// MAX_SYN_LENGTH in src/thesaurus.hxx: no term or synonym is longer.
const MAX_SYN_LENGTH: usize = 1024;

/// What letters are compared as: LETTERFOLD in src/common.hxx.
#[derive(Debug, Clone, Copy, PartialEq)]
pub enum Fold {
    Nothing,
    Accents,
    Strokes,
}

/// A term or a synonym, as key() makes it.
struct Entry {
    key: Vec<u8>,
    /// Where it begins in `.syn`.
    start: usize,
    /// Where the line begins that it is in.
    line: usize,
}

pub struct Thesaurus {
    text: Vec<u8>,
    terms: Vec<Entry>,
    synonyms: Vec<Entry>,
    fold: Fold,
}

fn trim_end(mut s: &[u8]) -> &[u8] {
    while let [rest @ .., b' ' | b'\t' | b'\n' | b'\x0b' | b'\x0c' | b'\r'] = s {
        s = rest;
    }
    s
}

impl Thesaurus {
    /// Opens the synonyms of a database. If it has none, there are none to find.
    pub fn open(stem: &Path, fold: Fold, swapped: bool) -> Thesaurus {
        let read = |ext: &str| {
            let mut path = stem.as_os_str().to_owned();
            path.push(ext);
            std::fs::read(PathBuf::from(path)).unwrap_or_default()
        };
        let mut found = Thesaurus { text: read(".syn"), terms: Vec::new(), synonyms: Vec::new(), fold };
        found.terms = found.entries(&read(".spx"), 1, swapped);
        found.synonyms = found.entries(&read(".scx"), 2, swapped);
        found
    }

    /// Reads a table of 4-byte numbers: how many entries there are, and for each
    /// one its place and, if `width` is 2, that of its line.
    fn entries(&self, table: &[u8], width: usize, swapped: bool) -> Vec<Entry> {
        let mut numbers = table.chunks_exact(4).map(|b| {
            let n = i32::from_ne_bytes(b.try_into().unwrap());
            if swapped { n.swap_bytes() } else { n }
        });
        let count = numbers.next().unwrap_or(0).max(0) as usize;
        let places: Vec<usize> = numbers.map(|n| usize::try_from(n).unwrap_or(usize::MAX)).collect();
        let mut entries: Vec<Entry> = places
            .chunks_exact(width)
            .take(count)
            .map(|p| Entry { key: self.key(self.word(p[0])), start: p[0], line: p[width - 1] })
            .collect();
        // The same word on two lines: the first one counts.
        entries.sort_by(|a, b| a.key.cmp(&b.key).then(a.start.cmp(&b.start)));
        entries
    }

    /// THESAURUS::GetIndirectString: the word that begins at `start`.
    fn word(&self, start: usize) -> &[u8] {
        let rest = self.text.get(start..).unwrap_or_default();
        let line = rest.split_inclusive(|&c| c == b'\n').next().unwrap_or_default();
        let line = &line[..line.len().min(MAX_SYN_LENGTH - 1)];
        trim_end(line.split(|c| b"=+\n".contains(c)).find(|w| !w.is_empty()).unwrap_or_default())
    }

    /// THESAURUS::Key: a word as it is compared.
    fn key(&self, word: &[u8]) -> Vec<u8> {
        let mut key = Vec::with_capacity(word.len());
        match self.fold {
            Fold::Nothing => key.extend(word),
            fold => fold_letters(word, fold == Fold::Strokes, &mut key),
        }
        key.make_ascii_uppercase();
        key
    }

    fn find(entries: &[Entry], key: &[u8]) -> Option<usize> {
        let at = entries.partition_point(|e| e.key.as_slice() < key);
        entries.get(at).filter(|e| e.key == key).map(|e| e.line)
    }

    /// GetParent() and GetChildren(): the words of the line that `word` is in.
    /// None if there is no such line.
    fn line_of(&self, word: &[u8]) -> Option<Vec<&[u8]>> {
        let term = Self::find(&self.synonyms, &self.key(word)).map_or(word, |line| self.word(line));
        let start = Self::find(&self.terms, &self.key(term))?;
        let line = self.text.get(start..)?.split(|&c| c == b'\n').next()?;
        Some(line.split(|c| b"=+".contains(c)).collect())
    }

    /// The word, and a term for each of its synonyms, with its field and weight.
    fn alternatives(&self, term: Term) -> Vec<Vec<Op>> {
        let mut found = Vec::new();
        if !term.right_truncation {
            for synonym in self.line_of(&term.term).unwrap_or_default() {
                let mut synonym = trim_end(synonym);
                if synonym.is_empty() || self.key(synonym) == self.key(&term.term) {
                    continue;
                }
                let mut other = term.clone();
                if let Some(start) = synonym.strip_suffix(b"*") {
                    synonym = start;
                    other.right_truncation = true;
                }
                other.term = synonym.to_vec();
                found.push(vec![Op::Term(other)]);
            }
        }
        found.insert(0, vec![Op::Term(term)]);
        found
    }

    /// SQUERY::ExpandQuery: adds the synonyms of each word and phrase, as if they
    /// were written there with an "or" between and in parentheses. The query must
    /// be a complete one. Its operators must have been changed for `-and` before,
    /// since that is not for the "or" between synonyms.
    pub fn expand(&self, ops: Vec<Op>) -> Vec<Op> {
        // The parts that an operator can stand behind. A word has one for itself
        // and one for each synonym, so that a NEAR can go through them.
        let mut done: Vec<Vec<Vec<Op>>> = Vec::new();
        for op in ops {
            let operator = match op {
                Op::Term(term) => {
                    done.push(self.alternatives(term));
                    continue;
                }
                Op::Op(operator) => operator,
            };
            let (Some(right), Some(left)) = (done.pop(), done.pop()) else { return Vec::new() };
            done.push(if let Operator::Near(_) = operator {
                left.iter()
                    .flat_map(|a| right.iter().map(move |b| [a.as_slice(), b, &[Op::Op(operator)]].concat()))
                    .collect()
            } else {
                vec![[join(left), join(right), vec![Op::Op(operator)]].concat()]
            });
        }
        done.into_iter().flat_map(join).collect()
    }
}

/// All of them with an "or" between.
fn join(alternatives: Vec<Vec<Op>>) -> Vec<Op> {
    let mut all = Vec::new();
    for (x, part) in alternatives.into_iter().enumerate() {
        all.extend(part);
        if x > 0 {
            all.push(Op::Op(Operator::Or));
        }
    }
    all
}

/// SQUERY::GetTerm: the words of a query, without the operators.
pub fn words(ops: &[Op]) -> Vec<u8> {
    let mut out = Vec::new();
    for op in ops {
        let Op::Term(t) = op else { continue };
        if !out.is_empty() {
            out.push(b' ');
        }
        if let Some(field) = t.field.as_deref().filter(|f| !f.is_empty()) {
            out.extend(field);
            out.push(b'/');
        }
        let quote: &[u8] = if t.term.contains(&b' ') { b"\"" } else { b"" };
        let star: &[u8] = if t.right_truncation { b"*" } else { b"" };
        out.extend([quote, &t.term, star, quote].concat());
        if let Some(weight) = t.weight {
            out.extend(format!(":{weight}").bytes());
        }
    }
    out
}

#[cfg(test)]
mod tests {
    use super::*;
    use crate::query::{all_and, parse_rpn};

    fn thesaurus(text: &str, fold: Fold) -> Thesaurus {
        let mut t = Thesaurus { text: text.as_bytes().to_vec(), terms: Vec::new(), synonyms: Vec::new(), fold };
        let (mut spx, mut scx) = (vec![0], vec![0]);
        let mut line = 0;
        for l in text.split_inclusive('\n') {
            spx.push(line);
            spx[0] += 1;
            for (x, c) in l.bytes().enumerate() {
                if c == b'=' || c == b'+' {
                    scx.extend([line + x as i32 + 1, line]);
                    scx[0] += 1;
                }
            }
            line += l.len() as i32;
        }
        let bytes = |v: Vec<i32>| v.iter().flat_map(|n| n.to_ne_bytes()).collect::<Vec<u8>>();
        t.terms = t.entries(&bytes(spx), 1, false);
        t.synonyms = t.entries(&bytes(scx), 2, false);
        t
    }

    fn written(ops: &[Op]) -> String {
        ops.iter()
            .map(|op| match op {
                Op::Term(_) => String::from_utf8(words(std::slice::from_ref(op))).unwrap(),
                Op::Op(o) => format!("{o:?}"),
            })
            .collect::<Vec<_>>()
            .join(" ")
    }

    // The same cases as in tests/src/test_squery.cxx.
    #[test]
    fn expands() {
        let t = thesaurus("CAR=AUTOMOBILE+MOTOR CAR\nCAT=FELINE\nMANY=MANI*\n", Fold::Strokes);
        for (query, expanded) in [
            ("dog", "dog"),
            ("cat", "cat FELINE Or"),
            ("Feline", "Feline CAT Or"),
            ("dog car andnot", "dog car AUTOMOBILE Or \"MOTOR CAR\" Or AndNot"),
            ("\"motor car\" dog and", "\"motor car\" CAR Or AUTOMOBILE Or dog And"),
            ("title/cat:3 dog or", "TITLE/cat:3 TITLE/FELINE:3 Or dog Or"),
            ("cat*", "cat*"),
            ("many", "many MANI* Or"),
            ("cat dog near/3", "cat dog Near(3) FELINE dog Near(3) Or"),
        ] {
            assert_eq!(written(&t.expand(parse_rpn(query.as_bytes()))), expanded, "{query}");
        }
        let mut ops = parse_rpn(b"cat dog or");
        all_and(&mut ops);
        assert_eq!(written(&t.expand(ops)), "cat FELINE Or dog And");
    }

    // The same cases as in tests/src/test_thesaurus.cxx.
    #[test]
    fn accents() {
        let text = "ÉCOLE=LYCéE+STRAßE\nŁóDź=LODSCH\nABC=D\nABC=E\n";
        let count = |fold, word: &str| thesaurus(text, fold).line_of(word.as_bytes()).map_or(0, |l| l.len());
        for word in ["école", "ÉCOLE", "ecole", "lycee", "LYCÉE", "strasse", "Straße"] {
            assert_eq!(count(Fold::Strokes, word), 3, "{word}");
            assert_eq!(count(Fold::Accents, word), 3, "{word}");
        }
        assert_eq!(count(Fold::Strokes, "lodz"), 2);
        assert_eq!(count(Fold::Accents, "lodz"), 0);
        assert_eq!(count(Fold::Nothing, "ecole"), 0);
        assert_eq!(count(Fold::Nothing, "École"), 3);
        let t = thesaurus(text, Fold::Strokes);
        assert_eq!(t.line_of(b"abc").unwrap(), [&b"ABC"[..], b"D"]);
    }
}
