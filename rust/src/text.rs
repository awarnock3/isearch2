//! Character sets: Utf8Length, AppendUtf8, Windows1252 and JsonQuoted in
//! src/common.cxx, MakeUtf8 and SplitLetters in src/ftsindex.cxx.

use std::borrow::Cow;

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

/// BlankMarks in src/common.cxx: puts spaces in place of the UTF-8 characters
/// that are neither letters nor digits, such as dashes and curly quotes.
pub fn blank_marks(text: &mut [u8]) {
    let mut x = 0;
    while x < text.len() {
        let first = text[x];
        let bytes = match first {
            0xC2 | 0xC3 => 2,
            0xE2 | 0xE3 | 0xEF => 3,
            0xF0 => 4,
            _ => {
                x += 1;
                continue;
            }
        };
        let mut c = (first & (0xFF >> (bytes + 1))) as u32;
        let mut n = 1;
        while n < bytes && x + n < text.len() && text[x + n] & 0xC0 == 0x80 {
            c = c << 6 | (text[x + n] & 0x3F) as u32;
            n += 1;
        }
        let mark = if n == bytes {
            is_mark(c)
        } else {
            // The rest may be after the end.
            x + n == text.len() && first != 0xC3 && first != 0xE3
        };
        if mark {
            text[x..x + n].fill(b' ');
        }
        x += n;
    }
}

/// The text as UTF-8. If it is not, all of it is taken for Windows-1252.
pub fn make_utf8(text: &[u8]) -> Cow<'_, str> {
    match std::str::from_utf8(text) {
        Ok(s) => Cow::Borrowed(s),
        Err(_) => Cow::Owned(text.iter().map(|&b| windows_1252(b)).collect()),
    }
}

/// Writes the letters that stand for two as those two, as the index has them.
pub fn split_letters(text: &str) -> String {
    let mut out = String::with_capacity(text.len());
    for c in text.chars() {
        match c {
            'œ' => out.push_str("oe"),
            'Œ' => out.push_str("OE"),
            'æ' => out.push_str("ae"),
            'Æ' => out.push_str("AE"),
            'ß' => out.push_str("ss"),
            'ẞ' => out.push_str("Sś"),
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
            blank_marks(&mut t);
            assert_eq!(t, blank.as_bytes(), "{text}");
        }
        for (text, blank) in [(&b"caf\xE9 \xC2ge"[..], &b"caf\xE9 \xC2ge"[..]), (b"yes\xE2\x80", b"yes  "), (b"caf\xC3", b"caf\xC3")] {
            let mut t = text.to_vec();
            blank_marks(&mut t);
            assert_eq!(t, blank);
        }
    }

    #[test]
    fn character_sets() {
        assert_eq!(make_utf8(b"c\x9cur \xe9"), "cœur é");
        assert_eq!(make_utf8("cœur".as_bytes()), "cœur");
        assert_eq!(split_letters("Straße, Œuvre, STRAẞE"), "Strasse, OEuvre, STRASśE");
    }

    #[test]
    fn json() {
        let mut out = Vec::new();
        json_quoted(&mut out, b"a\"\\\n\x01 \xc3\xa9 \xe9 \x80");
        assert_eq!(String::from_utf8(out).unwrap(), "\"a\\\"\\\\\\n\\u0001 é é €\"");
    }
}
