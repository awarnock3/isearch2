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
