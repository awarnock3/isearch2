//! Query parsing: TOKENGEN (src/tokengen.cxx) and SQUERY::SetTerm /
//! SetRpnTerm (src/squery.cxx). The quirks are kept on purpose so a query
//! means the same thing to both programs; see the notes on each.

#[derive(Debug, Clone, PartialEq)]
pub struct Term {
    pub term: Vec<u8>,
    /// Empty when no field was given.
    pub field: Option<Vec<u8>>,
    pub right_truncation: bool,
    /// The `:N` suffix (atoi of N), if given.
    pub weight: Option<i32>,
}

#[derive(Debug, Clone, Copy, PartialEq)]
pub enum Operator {
    Or,
    And,
    AndNot,
    Near,
}

#[derive(Debug, Clone, PartialEq)]
pub enum Op {
    Term(Term),
    Op(Operator),
}

fn is_space(c: u8) -> bool {
    matches!(c, b' ' | b'\t' | b'\n' | b'\x0b' | b'\x0c' | b'\r')
}

/// TOKENGEN::nexttoken over the whole input, with quote stripping off (the
/// default). Notes kept from the C++:
/// - `(`, `)` and `!` are tokens of their own.
/// - `"..."` is one token, quotes included; a `:digits` right after the
///   closing quote stays in the token.
/// - `{...}` is one token, but the closing brace is dropped.
/// - An unmatched `"` or `{` is dropped and scanning goes on after it.
pub fn tokenize(input: &[u8]) -> Vec<Vec<u8>> {
    let mut out = Vec::new();
    let mut i = 0;
    loop {
        let mut tok: Vec<u8> = Vec::new();
        let mut istoken = false;
        let mut ended = false;
        while i < input.len() {
            let c = input[i];
            if is_space(c) {
                i += 1;
                if istoken {
                    ended = true;
                    break;
                }
                continue;
            }
            if c == b'(' || c == b')' || c == b'!' {
                if !istoken {
                    tok.push(c);
                    i += 1;
                }
                ended = true;
                break;
            }
            if c == b'"' {
                let before = tok.len();
                let begin = i;
                loop {
                    tok.push(input[i]);
                    i += 1;
                    if i >= input.len() || input[i] == b'"' {
                        break;
                    }
                }
                if i < input.len() {
                    tok.push(b'"');
                    i += 1;
                    istoken = true;
                    if i + 1 < input.len() && input[i] == b':' && input[i + 1].is_ascii_digit() {
                        loop {
                            tok.push(input[i]);
                            i += 1;
                            if i >= input.len() || !input[i].is_ascii_digit() {
                                break;
                            }
                        }
                    }
                } else {
                    i = begin + 1;
                    tok.truncate(before);
                }
                continue;
            }
            if c == b'{' {
                let before = tok.len();
                let begin = i;
                loop {
                    tok.push(input[i]);
                    i += 1;
                    if i >= input.len() || input[i] == b'}' {
                        break;
                    }
                }
                if i < input.len() {
                    i += 1;
                    istoken = true;
                } else {
                    i = begin + 1;
                    tok.truncate(before);
                }
                continue;
            }
            if c == b'&' || c == b'|' {
                let next = input.get(i + 1).copied().unwrap_or(0);
                if next == c || (c == b'&' && next == b'!') {
                    if !istoken {
                        tok.push(c);
                        tok.push(next);
                        i += 2;
                    }
                    ended = true;
                    break;
                }
                istoken = true;
                tok.push(c);
                i += 1;
                continue;
            }
            istoken = true;
            tok.push(c);
            i += 1;
        }
        if ended || istoken {
            out.push(tok);
        } else {
            return out;
        }
    }
}

/// StripQuotes in squery.cxx: removes one quote from each end, or nothing.
fn strip_quotes(s: &mut Vec<u8>) -> bool {
    let quoted = s.len() >= 2 && s[0] == b'"' && s[s.len() - 1] == b'"';
    if quoted {
        s.pop();
        s.remove(0);
    }
    quoted
}

/// SplitPhraseWeight in squery.cxx: takes the weight off `"a b":5`.
fn split_phrase_weight(s: &mut Vec<u8>) -> Option<i32> {
    let colon = s.iter().rposition(|&c| c == b':')?;
    let digits = &s[colon + 1..];
    if colon == 0 || s[colon - 1] != b'"' || digits.is_empty() || !digits.iter().all(u8::is_ascii_digit) {
        return None;
    }
    let weight = atoi(digits);
    s.truncate(colon);
    Some(weight)
}

/// The per-term part shared by SetTerm and SetRpnTerm.
fn parse_term(tok: &[u8]) -> Term {
    let mut s = tok.to_vec();
    let mut weight = split_phrase_weight(&mut s);
    let mut is_phrase = strip_quotes(&mut s);
    let mut field = None;
    if let Some(p) = s.iter().position(|&c| c == b'/') {
        field = Some(s[..p].to_vec());
        s.drain(..=p);
    }
    is_phrase |= strip_quotes(&mut s);
    if !is_phrase {
        // STRLIST::Split(":"): a trailing empty piece is not added.
        let parts: Vec<&[u8]> = {
            let mut v: Vec<&[u8]> = s.split(|&c| c == b':').collect();
            if v.last().is_some_and(|p| p.is_empty()) {
                v.pop();
            }
            v
        };
        if parts.len() >= 2 {
            weight = Some(atoi(parts[1]));
            s = parts[0].to_vec();
        }
    }
    let mut right_truncation = false;
    if s.last() == Some(&b'*') {
        right_truncation = true;
        s.pop();
    }
    Term { term: s, field, right_truncation, weight }
}

pub fn atoi(s: &[u8]) -> i32 {
    let mut i = 0;
    while i < s.len() && is_space(s[i]) {
        i += 1;
    }
    let mut neg = false;
    if i < s.len() && (s[i] == b'-' || s[i] == b'+') {
        neg = s[i] == b'-';
        i += 1;
    }
    let mut v: i64 = 0;
    while i < s.len() && s[i].is_ascii_digit() {
        v = (v * 10 + (s[i] - b'0') as i64).min(i32::MAX as i64 + 1);
        i += 1;
    }
    (if neg { -v } else { v }) as i32
}

/// SQUERY::SetTerm: every token is a term, ORed together.
pub fn parse_default(q: &[u8]) -> Vec<Op> {
    let mut ops = Vec::new();
    for (x, tok) in tokenize(q).iter().enumerate() {
        ops.push(Op::Term(parse_term(tok)));
        if x > 0 {
            ops.push(Op::Op(Operator::Or));
        }
    }
    ops
}

/// SQUERY::SetRpnTerm: postfix, with OR / AND / ANDNOT / NEAR operators
/// (any case).
pub fn parse_rpn(q: &[u8]) -> Vec<Op> {
    let mut ops = Vec::new();
    for tok in tokenize(q) {
        if tok.is_empty() || tok == b" " {
            continue;
        }
        let op = match tok.to_ascii_uppercase().as_slice() {
            b"OR" => Some(Operator::Or),
            b"AND" => Some(Operator::And),
            b"ANDNOT" => Some(Operator::AndNot),
            b"NEAR" => Some(Operator::Near),
            _ => None,
        };
        match op {
            Some(o) => ops.push(Op::Op(o)),
            None => ops.push(Op::Term(parse_term(&tok))),
        }
    }
    ops
}

/// INDEX::AndSearch: every operator becomes AND.
pub fn all_and(ops: &mut [Op]) {
    for op in ops {
        if let Op::Op(o) = op {
            *o = Operator::And;
        }
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    fn toks(s: &str) -> Vec<String> {
        tokenize(s.as_bytes()).into_iter().map(|t| String::from_utf8(t).unwrap()).collect()
    }

    #[test]
    fn tokens() {
        assert_eq!(toks("  fox  dog "), ["fox", "dog"]);
        assert_eq!(toks("(a)"), ["(", "a", ")"]);
        assert_eq!(toks("\"lazy dog\":3 x"), ["\"lazy dog\":3", "x"]);
        assert_eq!(toks("a&&b"), ["a", "&&", "b"]);
        assert_eq!(toks("a&b"), ["a&b"]);
        assert_eq!(toks("RECT{1 2 3 4} z"), ["RECT{1 2 3 4", "z"]);
        assert_eq!(toks("\"open"), ["open"]);
    }

    #[test]
    fn terms() {
        let t = parse_term(b"title/fox*");
        assert_eq!(t.field.as_deref(), Some(&b"title"[..]));
        assert_eq!(t.term, b"fox");
        assert!(t.right_truncation);
        let t = parse_term(b"fox:3");
        assert_eq!(t.weight, Some(3));
        assert_eq!(t.term, b"fox");
        assert_eq!(parse_term(b"\"").term, b"\"");
    }

    #[test]
    fn phrases() {
        for (q, term, field, weight, trunc) in [
            ("\"lazy dog\"", "lazy dog", None, None, false),
            ("\"lazy dog\":5", "lazy dog", None, Some(5), false),
            ("\"lazy do*\"", "lazy do", None, None, true),
            ("ti/\"lazy dog\"", "lazy dog", Some("ti"), None, false),
            ("ti/\"lazy dog\":2", "lazy dog", Some("ti"), Some(2), false),
        ] {
            let t = parse_term(q.as_bytes());
            assert_eq!(t.term, term.as_bytes(), "{q}");
            assert_eq!(t.field.as_deref(), field.map(str::as_bytes), "{q}");
            assert_eq!((t.weight, t.right_truncation), (weight, trunc), "{q}");
        }
    }

    #[test]
    fn weight_after_a_phrase() {
        let ops = parse_default(b"\"lazy dog\" fox:3");
        let Op::Term(t) = &ops[1] else { panic!() };
        assert_eq!((t.term.as_slice(), t.weight), (&b"fox"[..], Some(3)));
    }

    #[test]
    fn default_is_or() {
        let ops = parse_default(b"a b c");
        assert_eq!(ops.len(), 5);
        assert_eq!(ops[2], Op::Op(Operator::Or));
        assert_eq!(ops[4], Op::Op(Operator::Or));
    }

    #[test]
    fn rpn() {
        let ops = parse_rpn(b"a b and c andnot");
        assert_eq!(ops[2], Op::Op(Operator::And));
        assert_eq!(ops[4], Op::Op(Operator::AndNot));
    }
}
