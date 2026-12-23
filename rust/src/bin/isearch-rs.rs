//! isearch-rs: command-line search, with the same options and output as
//! the C++ Isearch for the parts that are ported. Results have no brief
//! (record display needs the doctypes, which are not ported).

use isearch_rs::db::Database;
use std::io::Write;
use std::path::PathBuf;
use std::process::ExitCode;
use std::time::Instant;

const USAGE: &str = "Usage: isearch-rs -d database [options] term...
  -d db          database to search (path and file stem, as for Isearch)
  -and           AND the terms instead of ORing them
  -rpn           read the query as postfix (OR, AND, ANDNOT)
  -q             no prompt (always the case here)
  -t             terse output: score | path+file | key |
  -json          JSON output, as Isearch -json (brief is always empty)
  -byterange     show each record's byte range
  -startdoc n    first result to show
  -enddoc n      last result to show
  -count         print only the number of matches
  -stats         print timings and probe counts to stderr
  -repeat n      run the query n times and report timings (for benchmarks)";

fn json_escaped(out: &mut Vec<u8>, s: &[u8]) {
    out.push(b'"');
    for &c in s {
        match c {
            b'"' => out.extend_from_slice(b"\\\""),
            b'\\' => out.extend_from_slice(b"\\\\"),
            8 => out.extend_from_slice(b"\\b"),
            12 => out.extend_from_slice(b"\\f"),
            b'\n' => out.extend_from_slice(b"\\n"),
            b'\r' => out.extend_from_slice(b"\\r"),
            b'\t' => out.extend_from_slice(b"\\t"),
            c if c < 0x20 => out.extend_from_slice(format!("\\u{:04x}", c).as_bytes()),
            c => out.push(c),
        }
    }
    out.push(b'"');
}

fn main() -> ExitCode {
    let args: Vec<String> = std::env::args().skip(1).collect();
    let mut db_name: Option<String> = None;
    let (mut terse, mut json, mut rpn, mut all_and, mut byterange) = (false, false, false, false, false);
    let (mut count_only, mut stats) = (false, false);
    let (mut start_doc, mut end_doc, mut repeat) = (0i64, 0i64, 0u32);
    let mut words: Vec<String> = Vec::new();
    let mut i = 0;
    while i < args.len() {
        let a = args[i].as_str();
        let mut value = || {
            i += 1;
            args.get(i).cloned()
        };
        match a {
            "-d" => db_name = value(),
            "-startdoc" => start_doc = value().and_then(|v| v.parse().ok()).unwrap_or(0),
            "-enddoc" => end_doc = value().and_then(|v| v.parse().ok()).unwrap_or(0),
            "-repeat" => repeat = value().and_then(|v| v.parse().ok()).unwrap_or(1),
            "-t" => terse = true,
            "-json" => json = true,
            "-rpn" => rpn = true,
            "-and" => all_and = true,
            "-byterange" => byterange = true,
            "-q" => {}
            "-count" => count_only = true,
            "-stats" => stats = true,
            "-h" | "--help" => {
                println!("{USAGE}");
                return ExitCode::SUCCESS;
            }
            "-infix" | "-syn" | "-o" | "-p" | "-f" | "-prefix" | "-suffix" => {
                eprintln!("isearch-rs: {a} is not supported");
                return ExitCode::FAILURE;
            }
            _ => words.push(args[i].clone()),
        }
        i += 1;
    }
    let Some(db_name) = db_name else {
        eprintln!("{USAGE}");
        return ExitCode::FAILURE;
    };
    if words.is_empty() {
        eprintln!("{USAGE}");
        return ExitCode::FAILURE;
    }
    let query = words.join(" ");

    let t0 = Instant::now();
    let db = match Database::open(&PathBuf::from(&db_name)) {
        Ok(db) => db,
        Err(e) => {
            eprintln!("{e}");
            return ExitCode::FAILURE;
        }
    };
    let t_open = t0.elapsed();

    if repeat > 0 {
        let mut times = Vec::new();
        let mut n = 0;
        for _ in 0..repeat {
            let t = Instant::now();
            match isearch_rs::run_query(&db, &query, rpn, all_and) {
                Ok(set) => n = set.len(),
                Err(e) => {
                    eprintln!("{e}");
                    return ExitCode::FAILURE;
                }
            }
            times.push(t.elapsed().as_secs_f64() * 1000.0);
        }
        times.sort_by(|a, b| a.partial_cmp(b).unwrap());
        println!(
            "open_ms={:.3} matches={} runs={} min_ms={:.3} median_ms={:.3} max_ms={:.3}",
            t_open.as_secs_f64() * 1000.0,
            n,
            repeat,
            times[0],
            times[times.len() / 2],
            times[times.len() - 1]
        );
        return ExitCode::SUCCESS;
    }

    let t1 = Instant::now();
    let searcher = isearch_rs::search::Searcher::new(&db);
    let ops = {
        let mut ops = if rpn {
            isearch_rs::query::parse_rpn(query.as_bytes())
        } else {
            isearch_rs::query::parse_default(query.as_bytes())
        };
        if all_and {
            isearch_rs::query::all_and(&mut ops);
        }
        ops
    };
    let mut set = match searcher.search(&ops) {
        Ok(s) => s,
        Err(e) => {
            eprintln!("{e}");
            return ExitCode::FAILURE;
        }
    };
    set.sort_by_score();
    let t_search = t1.elapsed();
    if stats {
        eprintln!(
            "open_ms={:.3} search_ms={:.3} probes={} matches={} docs={} min_score={:e} max_score={:e} top_score={:e}",
            t_open.as_secs_f64() * 1000.0,
            t_search.as_secs_f64() * 1000.0,
            searcher.probes.get(),
            set.len(),
            db.total_docs(),
            set.min_score,
            set.max_score,
            set.table.first().map_or(0.0, |r| r.score)
        );
    }

    let n = set.len() as i64;
    if count_only {
        println!("{n}");
        return ExitCode::SUCCESS;
    }

    // -startdoc / -enddoc, as in Isearch.
    let x1 = start_doc.max(1);
    let x2 = end_doc;
    let (from, to) = if x1 != 1 || x2 != 0 {
        let to = if x2 == 0 { n } else { x2.min(n) };
        ((x1 - 1).min(to.max(0)), to.max(0))
    } else {
        (0, n)
    };
    let shown = &set.table[from as usize..to as usize];

    let mut out: Vec<u8> = Vec::new();
    if json {
        out.extend_from_slice(b"{\"database\":");
        json_escaped(&mut out, db_name.as_bytes());
        out.extend_from_slice(b",\"query\":");
        json_escaped(&mut out, query.as_bytes());
        let end = if x2 == 0 { shown.len() as i64 } else { x2 };
        out.extend_from_slice(
            format!(
                ",\"total_matches\":{n},\"displayed\":{},\"start_doc\":{x1},\"end_doc\":{end},\"results\":[",
                shown.len()
            )
            .as_bytes(),
        );
        for (k, r) in shown.iter().enumerate() {
            let info = db.doc_info(r.mdt);
            if k > 0 {
                out.push(b',');
            }
            out.extend_from_slice(
                format!("{{\"rank\":{},\"score\":{},\"path\":", k + 1, set.scaled_score(r.score, 100)).as_bytes(),
            );
            json_escaped(&mut out, info.path.as_bytes());
            out.extend_from_slice(b",\"file\":");
            json_escaped(&mut out, info.filename.as_bytes());
            out.extend_from_slice(b",\"key\":");
            json_escaped(&mut out, info.key.as_bytes());
            out.extend_from_slice(
                format!(",\"brief\":\"\",\"record_start\":{},\"record_end\":{}}}", info.lrs, info.lre).as_bytes(),
            );
        }
        out.extend_from_slice(b"]}\n");
    } else {
        if !terse {
            out.extend_from_slice(format!("Searching database {db_name}:\nQuery String = {query}\n").as_bytes());
            out.extend_from_slice(
                format!("\n{n} document(s) matched your query, {} document(s) displayed.\n\n", shown.len()).as_bytes(),
            );
            if !shown.is_empty() {
                out.extend_from_slice(b"      Score   File\n");
            }
        }
        for (k, r) in shown.iter().enumerate() {
            let info = db.doc_info(r.mdt);
            let score = set.scaled_score(r.score, 100);
            if terse {
                out.extend_from_slice(format!("{score} | {}{} | {} | ", info.path, info.filename, info.key).as_bytes());
            } else {
                out.extend_from_slice(format!("{:4}.{:6}   {}{}\n", k + 1, score, info.path, info.filename).as_bytes());
            }
            if byterange {
                out.extend_from_slice(format!("              [ {} - {} ]\n", info.lrs, info.lre).as_bytes());
                if terse {
                    out.extend_from_slice(b" | ");
                }
            }
            out.push(b'\n');
        }
    }
    let _ = std::io::stdout().write_all(&out);
    ExitCode::SUCCESS
}
