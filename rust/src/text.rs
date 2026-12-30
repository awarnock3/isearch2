//! Character sets: Utf8Length, AppendUtf8, Windows1252 and JsonQuoted in
//! src/common.cxx, MakeUtf8 and SplitLetters in src/ftsindex.cxx.

use std::borrow::Cow;
use std::sync::OnceLock;

const FOLD: &str = include_str!("../../src/fold.hxx");

/// What a byte stands for in Windows-1252. The five that mean nothing stay
/// as they are.
fn windows_1252(byte: u8) -> char {
    const TABLE: [u16; 32] = [
        0x20AC, 0x0081, 0x201A, 0x0192, 0x201E, 0x2026, 0x2020, 0x2021, 0x02C6, 0x2030, 0x0160, 0x2039, 0x0152,
        0x008D, 0x017D, 0x008F, 0x0090, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014, 0x02DC, 0x2122,
        0x0161, 0x203A, 0x0153, 0x009D, 0x017E, 0x0178,
    ];
    match byte {
        0x80..=0x9F => char::from_u32(TABLE[byte as usize - 0x80] as u32).unwrap(),
        _ => byte as char,
    }
}

/// IsMark in src/common.cxx: neither a letter nor a digit, as FTS5 sees it.
fn is_mark(c: u32) -> bool {
    matches!(c,
        0x80..=0xA9 | 0xAB..=0xB1 | 0xB4 | 0xB6..=0xB8 | 0xBB | 0xBF | 0xD7 | 0xF7
        | 0x2000..=0x206F | 0x20A0..=0x20C0 | 0x2116 | 0x2117 | 0x2120..=0x2123
        | 0x2190..=0x245F | 0x2500..=0x2775 | 0x2794..=0x2BFF
        | 0x2E00..=0x2E2E | 0x2E30..=0x2E7F
        | 0x3000..=0x3003 | 0x3008..=0x3020 | 0x3030 | 0xFEFF | 0xFFFD
        | 0xFF01..=0xFF0F | 0xFF1A..=0xFF20 | 0xFF3B..=0xFF40 | 0xFF5B..=0xFF65
        | 0x1F000..=0x1FAFF)
}

/// BlankMarks in src/common.cxx: puts spaces in place of the characters that
/// are neither letters nor digits, such as dashes and curly quotes. Bytes that
/// are no UTF-8 are taken for Windows-1252. `ends` says that nothing follows, so
/// that no character can be cut off.
pub fn blank_marks(text: &mut [u8], ends: bool) {
    let mut x = 0;
    while x < text.len() {
        let first = text[x];
        let bytes = match first {
            0..=0x7F => {
                x += 1;
                continue;
            }
            0xC2..=0xDF => 2,
            0xE0..=0xEF => 3,
            0xF0..=0xF4 => 4,
            _ => 1,
        };
        let mut c = (first & (0xFF >> (bytes + 1))) as u32;
        let mut n = 1;
        while n < bytes && x + n < text.len() && text[x + n] & 0xC0 == 0x80 {
            c = c << 6 | (text[x + n] & 0x3F) as u32;
            n += 1;
        }
        let mark = if n < bytes && x + n == text.len() && !ends {
            matches!(first, 0xC2 | 0xE2 | 0xEF | 0xF0)
        } else if bytes > 1 && n == bytes {
            is_mark(c)
        } else {
            n = 1;
            is_mark(windows_1252(first) as u32)
        };
        if mark {
            text[x..x + n].fill(b' ');
        }
        x += n;
    }
}

/// What each character up to U+FFFF is compared as; 0 for an accent of its own.
/// The table is read from src/fold.hxx.
fn folded() -> &'static [u16] {
    static TABLE: OnceLock<Vec<u16>> = OnceLock::new();
    TABLE.get_or_init(|| {
        let mut table: Vec<u16> = (0..=0xFFFF).collect();
        let code = FOLD.split("FoldTable[] = {").nth(1).expect("src/fold.hxx has changed");
        for entry in code.split('{').skip(1) {
            let pair = entry.split('}').next().unwrap_or("");
            let mut numbers =
                pair.split(',').map(|n| u16::from_str_radix(n.trim().trim_start_matches("0x"), 16).expect("src/fold.hxx has changed"));
            let (from, to) = (numbers.next().unwrap(), numbers.next().unwrap());
            table[from as usize] = to;
        }
        table
    })
}

/// FoldLetters in src/common.cxx: adds the text to `out` with its letters as
/// they are compared, without accents and in UTF-8. ASCII stays as it is. With
/// `strokes`, letters with a stroke are those without; older databases do not
/// have that.
pub fn fold_letters(text: &[u8], strokes: bool, out: &mut Vec<u8>) {
    let table = folded();
    let mut put = |c: char| match c {
        '\0'..='\x7F' => out.push(c as u8),
        'ð' | 'Ð' | 'đ' | 'Đ' if strokes => out.push(b'd'),
        'ø' | 'Ø' if strokes => out.push(b'o'),
        'þ' | 'Þ' if strokes => out.extend(b"th"),
        'ħ' | 'Ħ' if strokes => out.push(b'h'),
        'ı' if strokes => out.push(b'i'),
        'ł' | 'Ł' if strokes => out.push(b'l'),
        'ŧ' | 'Ŧ' if strokes => out.push(b't'),
        'œ' | 'Œ' => out.extend(b"oe"),
        'æ' | 'Æ' => out.extend(b"ae"),
        'ß' | 'ẞ' => out.extend(b"ss"),
        _ => match table.get(c as usize) {
            Some(0) => {}
            Some(&to) => {
                let to = char::from_u32(to as u32).unwrap_or(c);
                out.extend(to.encode_utf8(&mut [0; 4]).as_bytes());
            }
            None => out.extend(c.encode_utf8(&mut [0; 4]).as_bytes()),
        },
    };
    for chunk in text.utf8_chunks() {
        chunk.valid().chars().for_each(&mut put);
        chunk.invalid().iter().map(|&b| windows_1252(b)).for_each(&mut put);
    }
}

/// Text from a file, up to a place where it ends, as it is compared.
pub fn comparable(text: &[u8], strokes: bool) -> Vec<u8> {
    let mut text = text.to_vec();
    if text.is_ascii() {
        return text;
    }
    blank_marks(&mut text, true);
    let mut out = Vec::with_capacity(text.len() + 8);
    fold_letters(&text, strokes, &mut out);
    out
}

/// SmallLetters in src/index.cxx: the word in UTF-8, with the capitals of ASCII
/// and of ISO 8859-1 as small letters.
pub fn small_letters(word: &[u8]) -> Vec<u8> {
    let mut out = String::new();
    let mut put = |c: char| {
        out.push(match c {
            'À'..='Þ' if c != '×' => char::from_u32(c as u32 + 0x20).unwrap(),
            _ => c.to_ascii_lowercase(),
        })
    };
    for chunk in word.utf8_chunks() {
        chunk.valid().chars().for_each(&mut put);
        chunk.invalid().iter().map(|&b| windows_1252(b)).for_each(&mut put);
    }
    out.into_bytes()
}

/// The text as UTF-8. If it is not, all of it is taken for Windows-1252.
pub fn make_utf8(text: &[u8]) -> Cow<'_, str> {
    match std::str::from_utf8(text) {
        Ok(s) => Cow::Borrowed(s),
        Err(_) => Cow::Owned(text.iter().map(|&b| windows_1252(b)).collect()),
    }
}

/// Writes the letters that stand for two as those two, as the index has them. With
/// `strokes`, letters with a stroke get an accent instead, which FTS5 takes off.
pub fn split_letters(text: &str, strokes: bool) -> String {
    let mut out = String::with_capacity(text.len());
    for c in text.chars() {
        match c {
            'œ' => out.push_str("oe"),
            'Œ' => out.push_str("OE"),
            'æ' => out.push_str("ae"),
            'Æ' => out.push_str("AE"),
            'ß' => out.push_str("ss"),
            'ẞ' => out.push_str("Sś"),
            'ø' | 'Ø' | 'ł' | 'Ł' | 'đ' | 'Đ' | 'ð' | 'Ð' | 'ħ' | 'Ħ' | 'ŧ' | 'Ŧ' | 'ı' | 'þ' | 'Þ' if strokes => {
                let mut plain = Vec::new();
                fold_letters(c.encode_utf8(&mut [0; 4]).as_bytes(), true, &mut plain);
                out.extend(plain.iter().map(|&b| b as char));
            }
            _ => out.push(c),
        }
    }
    out
}

/// Adds a JSON string. Bytes that are not UTF-8 are taken for Windows-1252,
/// one by one.
pub fn json_quoted(out: &mut Vec<u8>, text: &[u8]) {
    out.push(b'"');
    let text = &text[..text.iter().position(|&c| c == 0).unwrap_or(text.len())];
    for chunk in text.utf8_chunks() {
        let wrong = chunk.invalid().iter().map(|&b| windows_1252(b));
        for c in chunk.valid().chars().chain(wrong) {
            match c {
                '"' => out.extend_from_slice(b"\\\""),
                '\\' => out.extend_from_slice(b"\\\\"),
                '\u{8}' => out.extend_from_slice(b"\\b"),
                '\u{c}' => out.extend_from_slice(b"\\f"),
                '\n' => out.extend_from_slice(b"\\n"),
                '\r' => out.extend_from_slice(b"\\r"),
                '\t' => out.extend_from_slice(b"\\t"),
                c if (c as u32) < 0x20 => out.extend_from_slice(format!("\\u{:04x}", c as u32).as_bytes()),
                c => out.extend_from_slice(c.encode_utf8(&mut [0; 4]).as_bytes()),
            }
        }
    }
    out.push(b'"');
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn marks() {
        for (text, blank) in [
            ("“yes” l’homme", "   yes    l   homme"),
            ("war—and\u{a0}5×6", "war   and  5  6"),
            ("\u{feff}Émile naïve œuvre x²", "   Émile naïve œuvre x²"),
            ("あ。日 Acme™", "あ   日 Acme   "),
        ] {
            let mut t = text.as_bytes().to_vec();
            blank_marks(&mut t, false);
            assert_eq!(t, blank.as_bytes(), "{text}");
        }
        for (text, blank) in [(&b"caf\xE9 \xC2ge"[..], &b"caf\xE9 \xC2ge"[..]), (b"yes\xE2\x80", b"yes  "), (b"caf\xC3", b"caf\xC3")] {
            let mut t = text.to_vec();
            blank_marks(&mut t, false);
            assert_eq!(t, blank);
        }
        for (text, blank) in [(&b"\x93yes\x94"[..], &b" yes "[..]), (b"war\x97and\xA0", b"war and "), (b"Zo\xEB\x94", b"Zo\xEB ")] {
            let mut t = text.to_vec();
            blank_marks(&mut t, true);
            assert_eq!(t, blank);
        }
    }

    #[test]
    fn accents() {
        for (text, plain) in [
            ("Plain, TEXT", "Plain, TEXT"),
            ("café CAFÉ", "cafe CAFe"),
            ("cafe\u{301}", "cafe"),
            ("Straße STRAẞE", "Strasse STRAssE"),
            ("œuvre ŒUVRE æon Æ", "oeuvre oeUVRE aeon ae"),
            ("Tiếng Việt", "Tieng Viet"),
            ("Łódź", "łodz"),
            ("МО 日😀", "мо 日😀"),
        ] {
            let mut out = Vec::new();
            fold_letters(text.as_bytes(), false, &mut out);
            assert_eq!(String::from_utf8(out).unwrap(), plain);
        }
        assert_eq!(comparable(b"caf\xE9\x94 \xD6l stra\xDFe", false), b"cafe  ol strasse");
        assert_eq!(comparable("Łódź Øre Þing Đođ ħŧı ð".as_bytes(), true), b"lodz ore thing dod hti d");
        assert_eq!(comparable(b"S\xF8ren", true), b"Soren");
        assert_eq!(small_letters(b"M\xCAME"), "même".as_bytes());
        assert_eq!(small_letters("MÊME×".as_bytes()), "même×".as_bytes());
    }

    #[test]
    fn character_sets() {
        assert_eq!(make_utf8(b"c\x9cur \xe9"), "cœur é");
        assert_eq!(make_utf8("cœur".as_bytes()), "cœur");
        assert_eq!(split_letters("Straße, Œuvre, STRAẞE, ł", false), "Strasse, OEuvre, STRASśE, ł");
        assert_eq!(split_letters("Łódź þø", true), "lódź tho");
    }

    #[test]
    fn json() {
        let mut out = Vec::new();
        json_quoted(&mut out, b"a\"\\\n\x01 \xc3\xa9 \xe9 \x80");
        assert_eq!(String::from_utf8(out).unwrap(), "\"a\\\"\\\\\\n\\u0001 é é €\"");
    }
}
