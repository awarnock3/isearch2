//! Query parsing: TOKENGEN (src/tokengen.cxx), SQUERY::SetTerm / SetRpnTerm
//! (src/squery.cxx) and INFIX2RPN (src/infix2rpn.cxx). The quirks are kept on
//! purpose so a query means the same thing to both programs; see the notes on
//! each.

use crate::Error;

#[derive(Debug, Clone, PartialEq)]
pub struct Term {
    pub term: Vec<u8>,
    /// Empty when no field was given.
    pub field: Option<Vec<u8>>,
    pub right_truncation: bool,
    /// In quotes: other forms of the word will not do.
    pub exact: bool,
    /// The `:N` suffix (atoi of N), if given.
    pub weight: Option<i32>,
    /// `a near/5 b`, once group_near() has made one term of it. `term` is
    /// empty then.
    pub near: Option<Near>,
}

/// Before a word whose other forms will do too, if the database has stems:
/// FormsMark in ftsindex.cxx.
pub const FORMS_MARK: u8 = 3;

impl Term {
    /// The text to search for: with its `*`, or with FORMS_MARK if `stemming`.
    /// FTSINDEX::MarkForms.
    pub fn text(&self, stemming: bool) -> Vec<u8> {
        let mut text = self.term.clone();
        if self.right_truncation {
            text.push(b'*');
        } else if stemming && !self.exact && !text.is_empty() {
            text.insert(0, FORMS_MARK);
        }
        text
    }
}

/// Words and phrases, as Term::text() gives them, at most `distance` words apart.
#[derive(Debug, Clone, PartialEq)]
pub struct Near {
    pub distance: i32,
    pub parts: Vec<Vec<u8>>,
}

#[derive(Debug, Clone, Copy, PartialEq)]
pub enum Operator {
    Or,
    And,
    AndNot,
    /// How many words may be between the two.
    Near(i32),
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
/// - `{...}` is one token, as in `RECT{50 40 -10 20}`.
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
                    tok.push(b'}');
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

/// SplitWeight in squery.cxx: takes the weight off `apple:5` or `"a b":-1`.
/// Only a whole number is one.
fn split_weight(s: &mut Vec<u8>) -> Option<i32> {
    let colon = s.iter().rposition(|&c| c == b':')?;
    let number = &s[colon + 1..];
    let digits = number.strip_prefix(b"-").or(number.strip_prefix(b"+")).unwrap_or(number);
    if colon == 0 || digits.is_empty() || !digits.iter().all(u8::is_ascii_digit) {
        return None;
    }
    let weight = atoi(number);
    s.truncate(colon);
    Some(weight)
}

/// ParseTerm in squery.cxx: `[field/]word[*][:weight]`, where word may be a
/// phrase in quotes.
fn parse_term(tok: &[u8]) -> Term {
    let mut s = tok.to_vec();
    // Not the colon in a phrase: "a:5"
    let weight = if s.last() == Some(&b'"') { None } else { split_weight(&mut s) };
    let mut field = None;
    let mut exact = strip_quotes(&mut s);
    if !exact {
        if let Some(p) = s.iter().position(|&c| c == b'/') {
            field = Some(s[..p].to_ascii_uppercase());
            s.drain(..=p);
        }
        exact = strip_quotes(&mut s);
    }
    let right_truncation = s.last() == Some(&b'*');
    if right_truncation {
        s.pop();
    }
    Term { term: s, field, right_truncation, exact, weight, near: None }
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
        let digit = (s[i] - b'0') as i64;
        v = v.saturating_mul(10).saturating_add(if neg { -digit } else { digit });
        i += 1;
    }
    // atoi() of the C library takes the last 32 bits of a number that is too large.
    v as i32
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

/// OPERATOR::IsNear: `near`, or `near/` and a number.
fn near_distance(tok: &[u8]) -> Option<i32> {
    if tok.len() >= 16 || tok.len() < 4 || !tok[..4].eq_ignore_ascii_case(b"near") {
        return None;
    }
    let digits = match &tok[4..] {
        [] => return Some(10),
        [b'/', digits @ ..] if !digits.is_empty() => digits,
        _ => return None,
    };
    let mut n = 0i32;
    for &c in digits {
        if !c.is_ascii_digit() || n > 100_000 {
            return None;
        }
        n = n * 10 + (c - b'0') as i32;
    }
    Some(n)
}

/// SQUERY::SetRpnTerm: postfix, with OR / AND / ANDNOT / NEAR operators
/// (any case).
pub fn parse_rpn(q: &[u8]) -> Vec<Op> {
    tokenize(q)
        .iter()
        .map(|tok| match tok.to_ascii_uppercase().as_slice() {
            b"OR" => Op::Op(Operator::Or),
            b"AND" => Op::Op(Operator::And),
            b"ANDNOT" => Op::Op(Operator::AndNot),
            _ => match near_distance(tok) {
                Some(n) => Op::Op(Operator::Near(n)),
                None => Op::Term(parse_term(tok)),
            },
        })
        .collect()
}

/// INFIX2RPN::Parse: turns `a and (b or c)` into `a b c OR AND`, reading from
/// left to right. Where there is no operator, AND is meant.
pub fn infix_to_rpn(q: &[u8]) -> Result<Vec<u8>, Error> {
    fn name(tok: &[u8]) -> Option<&[u8]> {
        match tok.to_ascii_uppercase().as_slice() {
            b"AND" | b"&&" => Some(b"AND"),
            b"OR" | b"||" => Some(b"OR"),
            b"ANDNOT" | b"&!" => Some(b"ANDNOT"),
            // It may have a distance: near/5
            _ => near_distance(tok).map(|_| tok),
        }
    }
    fn pop_operators<'a>(stack: &mut Vec<&'a [u8]>, out: &mut Vec<&'a [u8]>) {
        while let Some(op) = stack.pop_if(|op| *op != b"(") {
            out.push(op);
        }
    }
    let show = |tok: &[u8]| String::from_utf8_lossy(tok).into_owned();
    let error = |msg: String| Err(Error::new(format!("INFIX QUERY ERROR: {msg}")));

    let tokens = tokenize(q);
    // Operators and "(" that wait for their turn.
    let mut stack: Vec<&[u8]> = Vec::new();
    let mut out: Vec<&[u8]> = Vec::new();
    let mut last: &[u8] = b"";
    let mut want_operand = true;
    let mut depth = 0;
    for tok in &tokens {
        let before = std::mem::replace(&mut last, tok);
        if let Some(op) = name(tok) {
            if want_operand {
                return error(format!("There must be a word before \"{}\".", show(tok)));
            }
            pop_operators(&mut stack, &mut out);
            stack.push(op);
            want_operand = true;
            continue;
        }
        if tok == b")" {
            if depth == 0 {
                return error("There is a \")\" without a \"(\".".into());
            }
            if want_operand {
                return error(format!("There must be a word between \"{}\" and \")\".", show(before)));
            }
            pop_operators(&mut stack, &mut out);
            stack.pop();
            depth -= 1;
            continue;
        }
        if tok.eq_ignore_ascii_case(b"NOT") && name(before) == Some(b"AND") {
            stack.pop();
            stack.push(b"ANDNOT");
            continue;
        }
        if tok == b"!" {
            return error("For \"but not\", write andnot. Put other text with a \"!\" in quotes.".into());
        }
        if before == b")" && tok.first() == Some(&b':') {
            return error("A weight goes with one word or phrase, not with parentheses.".into());
        }
        if !want_operand {
            pop_operators(&mut stack, &mut out);
            stack.push(b"AND");
        }
        if tok == b"(" {
            stack.push(b"(");
            depth += 1;
            want_operand = true;
            continue;
        }
        if tok.last() == Some(&b'/') {
            return error(format!("There must be a word or a phrase right after \"{}\".", show(tok)));
        }
        out.push(tok);
        want_operand = false;
    }
    if tokens.is_empty() {
        return error("The query is empty.".into());
    }
    if want_operand {
        return error(format!("There must be a word after \"{}\".", show(last)));
    }
    if depth > 0 {
        return error("There is a \"(\" without a \")\".".into());
    }
    pop_operators(&mut stack, &mut out);
    Ok(out.join(&b' '))
}

/// IDB::CheckQuery: do the words and the operators add up?
pub fn check(ops: &[Op]) -> Result<(), Error> {
    let mut results = 0;
    for op in ops {
        match op {
            Op::Term(_) => results += 1,
            Op::Op(_) if results < 2 => {
                return Err(Error::new("ERROR: An operator needs two words before it.".into()));
            }
            Op::Op(_) => results -= 1,
        }
    }
    if results > 1 {
        return Err(Error::new("ERROR: There are not enough operators for the words.".into()));
    }
    Ok(())
}

/// FTSINDEX::PrepareQuery: joins `a near b` and `a near b near c` into one
/// term each. `has_words` says whether a term is searched for as words.
pub fn group_near(ops: Vec<Op>, stemming: bool, has_words: impl Fn(&Term) -> bool) -> Result<Vec<Op>, Error> {
    let mut done: Vec<Op> = Vec::new();
    for op in ops {
        let Op::Op(Operator::Near(mut distance)) = op else {
            done.push(op);
            continue;
        };
        let (Some(Op::Term(b)), Some(Op::Term(mut a))) = (done.pop(), done.pop()) else {
            return Err(Error::new("ERROR: NEAR needs a word or a phrase on each side.".into()));
        };
        if !has_words(&a) || !has_words(&b) {
            return Err(Error::new("ERROR: NEAR is for words, not for numbers, dates and areas.".into()));
        }
        let given = |t: &Term| t.field.clone().filter(|f| !f.is_empty());
        let (field_a, field_b) = (given(&a), given(&b));
        if let (Some(x), Some(y)) = (&field_a, &field_b) {
            if !x.eq_ignore_ascii_case(y) {
                return Err(Error::new("ERROR: The words beside a NEAR must be in the same field.".into()));
            }
        }
        let mut parts = Vec::new();
        for side in [&a, &b] {
            match &side.near {
                // A group already. All words must be within the larger distance.
                Some(n) => {
                    distance = distance.max(n.distance);
                    parts.extend_from_slice(&n.parts);
                }
                None => parts.push(side.text(stemming)),
            }
        }
        // The first term becomes the group. "title/patent near office" looks
        // for both in the title.
        a.field = field_a.or(field_b);
        a.right_truncation = false;
        a.term.clear();
        a.near = Some(Near { distance, parts });
        done.push(Op::Term(a));
    }
    Ok(done)
}

/// INDEX::AndSearch: every operator but NEAR becomes AND.
pub fn all_and(ops: &mut [Op]) {
    for op in ops {
        match op {
            Op::Op(Operator::Near(_)) | Op::Term(_) => {}
            Op::Op(o) => *o = Operator::And,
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
    fn other_forms() {
        let text = |query: &str| parse_term(query.as_bytes()).text(true);
        assert_eq!(text("lois"), b"\x03lois");
        assert_eq!(text("ti/lois:5"), b"\x03lois");
        assert_eq!(text("\"lois\""), b"lois");
        assert_eq!(text("ti/\"lois\""), b"lois");
        assert_eq!(text("loi*"), b"loi*");
        assert_eq!(parse_term(b"lois").text(false), b"lois");
    }

    #[test]
    fn tokens() {
        assert_eq!(toks("  fox  dog "), ["fox", "dog"]);
        assert_eq!(toks("(a)"), ["(", "a", ")"]);
        assert_eq!(toks("\"lazy dog\":3 x"), ["\"lazy dog\":3", "x"]);
        assert_eq!(toks("a&&b"), ["a", "&&", "b"]);
        assert_eq!(toks("a&b"), ["a&b"]);
        assert_eq!(toks("RECT{1 2 3 4} z"), ["RECT{1 2 3 4}", "z"]);
        assert_eq!(toks("\"open"), ["open"]);
    }

    #[test]
    fn terms() {
        let t = parse_term(b"title/fox*");
        assert_eq!(t.field.as_deref(), Some(&b"TITLE"[..]));
        assert_eq!(t.term, b"fox");
        assert!(t.right_truncation);
        let t = parse_term(b"fox:3");
        assert_eq!(t.weight, Some(3));
        assert_eq!(t.term, b"fox");
        assert_eq!(parse_term(b"\"").term, b"\"");
        for (q, term, field, weight) in [
            ("fox:-1", "fox", None, Some(-1)),
            ("re:invent", "re:invent", None, None),
            ("re:invent:4", "re:invent", None, Some(4)),
            ("fox:", "fox:", None, None),
            ("\"and/or\"", "and/or", None, None),
            ("ti/\"and/or\":-2", "and/or", Some("TI"), Some(-2)),
            ("\"at 12:30\"", "at 12:30", None, None),
        ] {
            let t = parse_term(q.as_bytes());
            assert_eq!(t.term, term.as_bytes(), "{q}");
            assert_eq!(t.field.as_deref(), field.map(str::as_bytes), "{q}");
            assert_eq!(t.weight, weight, "{q}");
        }
    }

    #[test]
    fn phrases() {
        for (q, term, field, weight, trunc) in [
            ("\"lazy dog\"", "lazy dog", None, None, false),
            ("\"lazy dog\":5", "lazy dog", None, Some(5), false),
            ("\"lazy do*\"", "lazy do", None, None, true),
            ("ti/\"lazy dog\"", "lazy dog", Some("TI"), None, false),
            ("ti/\"lazy dog\":2", "lazy dog", Some("TI"), Some(2), false),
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

    // The same cases as in tests/src/test_infix2rpn.cxx.
    #[test]
    fn infix() {
        for (q, rpn) in [
            ("a AND b", "a b AND"),
            ("a || b", "a b OR"),
            ("a near/5 b", "a b near/5"),
            ("a b", "a b AND"),
            ("a (b or c)", "a b c OR AND"),
            ("(a or b) (c or d)", "a b OR c d OR AND"),
            ("a andnot (b c)", "a b c AND ANDNOT"),
            ("a (b near/2 c) d", "a b c near/2 AND d AND"),
            ("a (b (c or d) e)", "a b c d OR AND e AND AND"),
            ("a && NOT (b or c)", "a b c OR ANDNOT"),
            ("a or b and not c", "a b OR c ANDNOT"),
            ("a and \"not\"", "a \"not\" AND"),
            ("a not b", "a not AND b AND"),
        ] {
            let got = infix_to_rpn(q.as_bytes()).unwrap();
            assert_eq!(String::from_utf8(got).unwrap(), rpn, "{q}");
        }
        for (q, error) in [
            ("", "is empty"),
            ("a ()", "between \"(\" and \")\""),
            ("(a or) b", "between \"or\" and \")\""),
            ("a (or b)", "before \"or\""),
            ("a &&", "after \"&&\""),
            ("a and not", "after \"not\""),
            ("a (b", "without a \")\""),
            ("a) b", "without a \"(\""),
            ("title/(a or b)", "after \"title/\""),
            ("(a b):3", "weight"),
            ("a !b", "andnot"),
        ] {
            let got = infix_to_rpn(q.as_bytes()).unwrap_err().to_string();
            assert!(got.contains(error), "{q}: {got}");
        }
    }

    #[test]
    fn near() {
        assert_eq!(near_distance(b"NEAR"), Some(10));
        assert_eq!(near_distance(b"near/0"), Some(0));
        for bad in ["near/", "near/x", "nearby", "near/-1", "near/99999999", "nea"] {
            assert_eq!(near_distance(bad.as_bytes()), None, "{bad}");
        }
        let ops = group_near(parse_rpn(b"a* ti/b near/3 c near/5 d or"), false, |_| true).unwrap();
        assert_eq!(ops.len(), 3);
        let Op::Term(t) = &ops[0] else { panic!() };
        assert_eq!(t.field.as_deref(), Some(&b"TI"[..]));
        let near = t.near.as_ref().unwrap();
        assert_eq!(near.distance, 5);
        assert_eq!(near.parts, [&b"a*"[..], b"b", b"c"]);
        assert!(group_near(parse_rpn(b"ti/a ab/b near"), false, |_| true).is_err());
        assert!(group_near(parse_rpn(b"a b or c near"), false, |_| true).is_err());
    }

    #[test]
    fn incomplete() {
        assert!(check(&parse_rpn(b"a b and")).is_ok());
        for q in ["a and", "a b", "and a b"] {
            assert!(check(&parse_rpn(q.as_bytes())).is_err(), "{q}");
        }
    }
}
