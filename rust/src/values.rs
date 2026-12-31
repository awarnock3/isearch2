//! Searches for numbers, dates and areas: FIELDVALUE (src/fieldvalue.cxx),
//! the way SRCH_DATE reads a date (src/date.cxx), and INDEX::ValueSearch,
//! AreaSearch and BoundingRectangle (src/valsearch.cxx).
//!
//! The file of such a field, `<database>.NNN`, is a list of values: a global
//! pointer and 1, 2 or 4 numbers of 8 bytes. A search reads all of them.

use std::collections::BTreeMap;
use std::ffi::{c_char, c_double, CString};

use crate::db::{damaged, say_why, Database};
use crate::irset::{IResult, IrSet};

/// Where a range without a beginning or an end goes to.
const INFINITE: f64 = f64::INFINITY;

/// What the values of a field are.
#[derive(Debug, Clone, Copy, PartialEq)]
pub enum Kind {
    /// No values: the field is searched for words.
    Words,
    /// A number, or two from which it goes to which.
    Number,
    /// A date, or the first and the last day.
    Time,
    /// West, north, east and south, in degrees.
    Area,
}

/// FIELDVALUE::GetKind: the kind for the type of a field, such as
/// "DATE-RANGE", and how many numbers each value has.
pub fn kind(field_type: &str) -> (Kind, usize) {
    match field_type.to_ascii_uppercase().as_str() {
        "NUM" | "COMPUTED" => (Kind::Number, 1),
        "RANGE" => (Kind::Number, 2),
        "DATE" | "DATE-RANGE" => (Kind::Time, 2),
        "GPOLY" => (Kind::Area, 4),
        _ => (Kind::Words, 0),
    }
}

/// How a value has to be, compared with the one in the query.
#[derive(Debug, Clone, Copy, PartialEq)]
enum Relation {
    Less,
    LessOrEqual,
    /// They have something in common.
    Equal,
    GreaterOrEqual,
    Greater,
}

/// One value of a field.
#[derive(Debug, Clone, Copy, PartialEq)]
struct Value {
    /// Where it is among all documents.
    gp: u64,
    numbers: [f64; 4],
}

extern "C" {
    fn strtod(text: *const c_char, end: *mut *mut c_char) -> c_double;
}

/// The number at the beginning of a text, and how many bytes it takes: 0 if
/// there is none. This is strtod() of the C library, so that both programs
/// read a number in the same way.
fn leading_number(text: &[u8]) -> (f64, usize) {
    let text = &text[..text.iter().position(|&c| c == 0).unwrap_or(text.len())];
    let Ok(text) = CString::new(text) else { return (0.0, 0) };
    let mut end = std::ptr::null_mut();
    // SAFETY: the text ends with a NUL, and strtod() sets `end` to a place in it.
    unsafe {
        let number = strtod(text.as_ptr(), &mut end);
        (number, end.offset_from(text.as_ptr()) as usize)
    }
}

/// SRCH_DATE::PromoteToDayStart and PromoteToDayEnd: the first day of a date
/// such as 1985 or 198502, or the last one. Others stay as they are.
fn day(date: f64, last: bool) -> f64 {
    let whole = date.trunc();
    if date > 99.0 && date < 1e4 {
        whole * 1e4 + if last { 1231.0 } else { 101.0 }
    } else if date > 99999.0 && date < 1e6 {
        whole * 100.0 + if last { 31.0 } else { 1.0 }
    } else {
        date
    }
}

/// SRCH_DATE::Read: 1985, 1985-02, 198502 or 1985-02-03, and perhaps the time
/// or the time zone.
fn read_date(text: &[u8]) -> Option<f64> {
    let digits = |at: usize, n: usize| text.get(at..at + n).is_some_and(|d| d.iter().all(u8::is_ascii_digit));
    let number = |at: usize, n: usize| text[at..at + n].iter().fold(0, |v, c| v * 10 + (c - b'0') as u32);
    // Such as -05:00.
    let is_zone = |at: usize| digits(at + 1, 2) && text[at] == b'-' && text.get(at + 3) == Some(&b':');
    let mut at = text.iter().position(|c| !b" \t\r\n".contains(c))?;
    if !digits(at, 4) {
        return None;
    }
    let mut date = number(at, 4);
    at += 4;
    let dash = (text.get(at) == Some(&b'-')) as usize;
    for highest in [12, 31] {
        if !digits(at + dash, 2) || (dash == 1 && text[at] != b'-') || is_zone(at) {
            break;
        }
        let part = number(at + dash, 2);
        if part < 1 || part > highest {
            return None;
        }
        date = date * 100 + part;
        at += dash + 2;
    }
    if text.get(at).is_some_and(|c| !b"TZ+ \t\r\n.".contains(c)) && !is_zone(at) {
        return None;
    }
    // SRCH_DATE::SetPrecision
    let date = date as f64;
    let known = |low: f64, high: f64| date > low && date < high;
    (known(99.0, 1e4) || known(99999.0, 1e6) || known(9999999.0, 1e8)).then_some(date)
}

fn trimmed(text: &[u8]) -> &[u8] {
    let blank = |c: &u8| !b" \t".contains(c);
    match (text.iter().position(blank), text.iter().rposition(blank)) {
        (Some(first), Some(last)) => &text[first..=last],
        _ => b"",
    }
}

/// ReadValue in fieldvalue.cxx: a number or a date in a query, as its first
/// and last value.
fn read_value(text: &[u8], kind: Kind, today: &dyn Fn() -> f64) -> Option<(f64, f64)> {
    if kind == Kind::Time {
        let date = match text {
            b"now" | b"today" | b"present" => today(),
            _ => read_date(text)?,
        };
        return Some((day(date, false), day(date, true)));
    }
    let (number, length) = leading_number(text);
    (length > 0 && length == text.len() && number.is_finite()).then_some((number, number))
}

/// FIELDVALUE::ReadQuery: a value; one after `<`, `<=`, `>`, `>=` or `=`; or
/// two with `..` between them, of which one can be left out.
fn read_query(text: &[u8], kind: Kind, today: &dyn Fn() -> f64) -> Option<(Relation, f64, f64)> {
    let text = trimmed(text);
    let signs: [(&[u8], Relation); 5] = [
        (b"<=", Relation::LessOrEqual),
        (b">=", Relation::GreaterOrEqual),
        (b"<", Relation::Less),
        (b">", Relation::Greater),
        (b"=", Relation::Equal),
    ];
    for (sign, relation) in signs {
        if let Some(rest) = text.strip_prefix(sign) {
            return read_value(trimmed(rest), kind, today).map(|(from, to)| (relation, from, to));
        }
    }
    let dots = match text.windows(2).position(|w| w == b"..") {
        Some(at) => Some((at, at + 2)),
        // For dates, "1985/1990" and "1985 1990" are the same.
        None if kind == Kind::Time => text.iter().position(|c| b"/ ,".contains(c)).map(|at| (at, at + 1)),
        None => None,
    };
    let Some((end, behind)) = dots else {
        return read_value(text, kind, today).map(|(from, to)| (Relation::Equal, from, to));
    };
    let (first, last) = (trimmed(&text[..end]), trimmed(&text[behind..]));
    if first.is_empty() && last.is_empty() {
        return None;
    }
    let from = if first.is_empty() { -INFINITE } else { read_value(first, kind, today)?.0 };
    let to = if last.is_empty() { INFINITE } else { read_value(last, kind, today)?.1 };
    Some((Relation::Equal, from, to))
}

impl Value {
    /// FIELDVALUE::Fits: whether this number or time fits the one from `from`
    /// to `to`.
    fn fits(&self, kind: Kind, relation: Relation, from: f64, to: f64) -> bool {
        let [mut low, mut high, ..] = self.numbers;
        if kind == Kind::Time {
            (low, high) = (day(low, false), day(high, true));
        }
        match relation {
            Relation::Less => low < from,
            Relation::LessOrEqual => low <= to,
            Relation::Equal => low <= to && high >= from,
            Relation::GreaterOrEqual => high >= from,
            Relation::Greater => high > to,
        }
    }

    /// FIELDVALUE::Meets: whether this area and another have a place in common.
    fn meets(&self, area: &Rectangle) -> bool {
        let [west, north, east, south] = self.numbers;
        if south > area.north || north < area.south {
            return false;
        }
        // An area across the line where the date changes ends beyond 180.
        let beyond = |west: f64, east: f64| east + if east < west { 360.0 } else { 0.0 };
        let (east, other_east) = (beyond(west, east), beyond(area.west, area.east));
        (-3..=3).map(|turn| turn as f64 * 360.0).any(|turn| west <= other_east + turn && area.west + turn <= east)
    }
}

/// An area in a query, in degrees.
#[derive(Debug, Clone, Copy, PartialEq)]
struct Rectangle {
    north: f64,
    south: f64,
    west: f64,
    east: f64,
}

/// Whether a term is an area for any field: INDEX::Search looks for this.
pub fn is_area(term: &[u8]) -> bool {
    rect(term).is_some()
}

/// Where the numbers of `RECT{north south west east}` begin.
fn rect(term: &[u8]) -> Option<usize> {
    term.windows(5).position(|w| w.eq_ignore_ascii_case(b"RECT{")).map(|at| at + 5)
}

/// The area in a query, as INDEX::AreaSearch reads it. `south_second` is the order
/// that the field BOUNDING of FGDC has without `RECT{}`.
fn read_area(term: &[u8], south_second: bool) -> Option<Rectangle> {
    let rect = rect(term);
    let text = &term[rect.unwrap_or(0)..];
    let text = text.split(|&c| c == b'}').next().unwrap_or(b"");
    let text: Vec<u8> = text.iter().map(|&c| if c == b',' { b' ' } else { c }).collect();
    let mut rest = text.as_slice();
    let mut edges = [0.0; 4];
    for edge in &mut edges {
        let (number, length) = leading_number(rest);
        if length == 0 || !number.is_finite() {
            return None;
        }
        *edge = number;
        rest = &rest[length..];
    }
    let [north, mut south, mut west, east] = edges;
    if rect.is_none() && !south_second {
        // As in Z39.50: north, west, south and east.
        std::mem::swap(&mut south, &mut west);
    }
    (trimmed(rest).is_empty() && north >= south).then_some(Rectangle { north, south, west, east })
}

/// INDEX::RecordsAt: the documents in which these places are. Those that are
/// marked as deleted are left out.
fn records_at(db: &Database, mut places: Vec<u64>) -> IrSet {
    let mut set = IrSet::new();
    places.sort_unstable();
    db.expect_lookups(places.len());
    let mut last = 0;
    for doc in places.into_iter().filter_map(|gp| db.lookup_gp(gp)) {
        if !doc.deleted && doc.id != last {
            last = doc.id;
            set.push(IResult { mdt: doc.id, hits: 1, score: 0.0 });
        }
    }
    set.sort_by_index();
    set.merge_entries(true);
    set
}

/// INDEX::FieldValues: all values of a field, none if it has words.
fn field_values(db: &Database, name: &[u8]) -> Vec<Value> {
    let Some((field, path)) = db.field(name) else { return Vec::new() };
    let (_, size) = kind(&field.field_type);
    if size == 0 {
        return Vec::new();
    }
    let data = match std::fs::read(&path) {
        Ok(data) => data,
        Err(e) => {
            say_why(&path, &e);
            db.set_problem(damaged(&format!("the values of {}", String::from_utf8_lossy(name))));
            return Vec::new();
        }
    };
    let bytes = 8 * (size + 1);
    if data.len() % bytes != 0 {
        eprintln!("Cannot read the values in {}. Index the documents again.", path.display());
        db.set_problem(damaged(&format!("the values of {}", String::from_utf8_lossy(name))));
        return Vec::new();
    }
    data.chunks_exact(bytes)
        .map(|value| {
            let number = |x: usize| f64::from_bits(db.read_gp(value, x));
            let mut numbers = [0.0; 4];
            for (x, n) in numbers.iter_mut().enumerate().take(size) {
                *n = number(x + 1);
            }
            if size == 1 {
                numbers[1] = numbers[0];
            }
            Value { gp: db.read_gp(value, 0), numbers }
        })
        .collect()
}

/// INDEX::ValueSearch: the documents whose value in a field of numbers, dates
/// or areas fits `term`.
pub fn value_search(db: &Database, term: &[u8], field: &[u8], kind: Kind) -> IrSet {
    if kind == Kind::Area {
        return area_search(db, term, field, field);
    }
    let Some((relation, from, to)) = read_query(term, kind, &|| db.today()) else {
        let (what, examples) = match kind {
            Kind::Time => ("dates", "1985, 1985-02, >=1985-02-01, 1985..1990"),
            _ => ("numbers", "7.5, >=7.5, 7..10"),
        };
        let (term, field) = (String::from_utf8_lossy(term), String::from_utf8_lossy(field));
        eprintln!("Field {field} has {what}, and \"{term}\" is none. Examples: {examples}");
        return IrSet::new();
    };
    let values = field_values(db, field);
    records_at(db, values.iter().filter(|v| v.fits(kind, relation, from, to)).map(|v| v.gp).collect())
}

/// INDEX::AreaSearch and BoundingRectangle: the documents with an area that
/// has a place in common with the one in `term`. Without a field, it looks in
/// all fields that have areas. `asked` is the field in the query.
pub fn area_search(db: &Database, term: &[u8], field: &[u8], asked: &[u8]) -> IrSet {
    let is_fgdc = db.doctype.eq_ignore_ascii_case("FGDC");
    let Some(area) = read_area(term, is_fgdc && asked == b"BOUNDING") else {
        let term = String::from_utf8_lossy(term);
        eprintln!("\"{term}\" is no area. It has to be RECT{{north south west east}}, in degrees.");
        return IrSet::new();
    };
    let mut places = Vec::new();
    let mut known = false;
    for f in &db.fields {
        if kind(&f.field_type).0 == Kind::Area && (field.is_empty() || field.eq_ignore_ascii_case(&f.name)) {
            known = true;
            places.extend(field_values(db, &f.name).iter().filter(|v| v.meets(&area)).map(|v| v.gp));
        }
    }
    // Older databases can have an area in four fields of numbers. The first one of
    // each belong together, and so on. FGDC has whole areas.
    if !known && field.is_empty() && !is_fgdc {
        let mut edges: [BTreeMap<u64, Vec<Value>>; 4] = Default::default();
        for (edge, name) in edges.iter_mut().zip([&b"WESTBC"[..], b"NORTHBC", b"EASTBC", b"SOUTHBC"]) {
            for value in field_values(db, name) {
                known = true;
                edge.entry(db.lookup_gp(value.gp).map_or(0, |doc| doc.id)).or_default().push(value);
            }
        }
        for (record, wests) in &edges[0] {
            for (n, west) in wests.iter().enumerate() {
                let edge = |x: usize| Some(edges[x].get(record)?.get(n)?.numbers[0]);
                let (Some(north), Some(east), Some(south)) = (edge(1), edge(2), edge(3)) else { continue };
                if (Value { gp: west.gp, numbers: [west.numbers[0], north, east, south] }).meets(&area) {
                    places.push(west.gp);
                }
            }
        }
    }
    if !known {
        if field.is_empty() {
            eprintln!("This database has no field with areas.");
        } else {
            eprintln!("Field {} has no areas.", String::from_utf8_lossy(field));
        }
    }
    records_at(db, places)
}

#[cfg(test)]
mod tests {
    use super::*;

    fn query(text: &str, kind: Kind) -> Option<(Relation, f64, f64)> {
        read_query(text.as_bytes(), kind, &|| 20261230.0)
    }

    #[test]
    fn dates() {
        for (text, date) in [
            ("1985", Some(1985.0)),
            ("1985-02", Some(198502.0)),
            (" 1985-02-03T10:00:00Z", Some(19850203.0)),
            ("19850203", Some(19850203.0)),
            ("1985-05:00", Some(1985.0)),
            ("1985.0", Some(1985.0)),
            ("1985-13", None),
            ("1985-02-32", None),
            ("1985x", None),
            ("198", None),
            ("0050", None),
            ("", None),
            ("1985-", None),
            ("1985-0203", None),
        ] {
            assert_eq!(read_date(text.as_bytes()), date, "{text}");
        }
        assert_eq!((day(1985.0, false), day(1985.0, true)), (19850101.0, 19851231.0));
        assert_eq!((day(198502.0, false), day(198502.0, true)), (19850201.0, 19850231.0));
        assert_eq!((day(19850203.0, true), day(100000001.0, true)), (19850203.0, 100000001.0));
    }

    #[test]
    fn queries() {
        use Relation::*;
        assert_eq!(query(">=1985-02", Kind::Time), Some((GreaterOrEqual, 19850201.0, 19850231.0)));
        assert_eq!(query("< 1985", Kind::Time), Some((Less, 19850101.0, 19851231.0)));
        for text in ["1985..1990", "1985/1990", "1985 1990", " 1985 .. 1990 "] {
            assert_eq!(query(text, Kind::Time), Some((Equal, 19850101.0, 19901231.0)), "{text}");
        }
        assert_eq!(query("..1990", Kind::Time), Some((Equal, -INFINITE, 19901231.0)));
        assert_eq!(query("today", Kind::Time), Some((Equal, 20261230.0, 20261230.0)));
        assert_eq!(query("7..", Kind::Number), Some((Equal, 7.0, INFINITE)));
        assert_eq!(query("-1.5e2", Kind::Number), Some((Equal, -150.0, -150.0)));
        for text in ["", "..", "x", "7x", "inf", "nan", "7 8", "7*"] {
            assert_eq!(query(text, Kind::Number), None, "{text}");
        }
    }

    #[test]
    fn values() {
        let value = Value { gp: 1, numbers: [1985.0, 1990.0, 0.0, 0.0] };
        let fits = |text| {
            let (relation, from, to) = query(text, Kind::Time).unwrap();
            value.fits(Kind::Time, relation, from, to)
        };
        for text in ["1985", "1990-12-31", "1980..1985", "<1986", "<=1985-01-01", ">1990-06", ">=1990"] {
            assert!(fits(text), "{text}");
        }
        for text in ["1984", "1991..", "<1985", ">1990", ">=1991", "<=1984"] {
            assert!(!fits(text), "{text}");
        }
    }

    #[test]
    fn areas() {
        let area = |north, south, west, east| Some(Rectangle { north, south, west, east });
        assert_eq!(read_area(b"RECT{50 40 -10 20", false), area(50.0, 40.0, -10.0, 20.0));
        assert_eq!(read_area(b"rect{50,40,-10,20}", false), area(50.0, 40.0, -10.0, 20.0));
        assert_eq!(read_area(b"50 -10 40 20", false), area(50.0, 40.0, -10.0, 20.0));
        // The field BOUNDING of FGDC has another order.
        assert_eq!(read_area(b"50 40 -10 20", true), area(50.0, 40.0, -10.0, 20.0));
        for text in ["RECT{40 50 -10 20}", "RECT{50 40 -10}", "RECT{50 40 -10 20 30}", "RECT{a b c d}", ""] {
            assert_eq!(read_area(text.as_bytes(), false), None, "{text}");
        }
        // West, north, east, south: from 170 across the line to -170.
        let pacific = Value { gp: 1, numbers: [170.0, 10.0, -170.0, -10.0] };
        let meets = |text: &str| pacific.meets(&read_area(text.as_bytes(), false).unwrap());
        assert!(meets("RECT{5 0 175 178}") && meets("RECT{5 0 -175 -172}") && meets("RECT{20 10 190 200}"));
        assert!(!meets("RECT{5 0 0 169}") && !meets("RECT{20 11 175 178}"));
    }
}
