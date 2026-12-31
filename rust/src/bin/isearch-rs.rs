//! isearch-rs: command-line search, with the same options and output as
//! the C++ Isearch for the parts that are ported. Results have no brief
//! (record display needs the doctypes, which are not ported).

use isearch_rs::db::{Database, DocInfo};
use isearch_rs::query::atoi;
use isearch_rs::search::Searcher;
use isearch_rs::text::json_quoted;
use isearch_rs::thesaurus;
use isearch_rs::Syntax;
use std::ffi::OsString;
use std::io::Write;
use std::path::PathBuf;
use std::process::ExitCode;
use std::time::Instant;

const USAGE: &str = "Usage: isearch-rs -d database [options] term...
  -d db          database to search (path and file stem, as for Isearch)
  -and           AND the terms instead of ORing them
  -infix         read the query as: a and (b or c), with OR, AND, ANDNOT, NEAR
  -rpn           read the query as postfix: a b c or and
  -syn           also look for the synonyms of each word
  -q             no prompt (always the case here)
  -t             terse output: score | path+file | key |
  -json          JSON output, as Isearch -json (brief is always empty)
  -byterange     show each record's byte range
  -startdoc n    first result to show
  -enddoc n      last result to show
  -count         print only the number of matches
  -stats         print timings and probe counts to stderr
  -repeat n      run the query n times and report timings (for benchmarks)";

/// An argument as it was given: it need not be UTF-8.
fn bytes(arg: &OsString) -> Vec<u8> {
    #[cfg(unix)]
    return std::os::unix::ffi::OsStrExt::as_bytes(arg.as_os_str()).to_vec();
    #[cfg(not(unix))]
    return arg.to_string_lossy().into_owned().into_bytes();
}

fn main() -> ExitCode {
    let args: Vec<OsString> = std::env::args_os().skip(1).collect();
    let mut db_name: Option<OsString> = None;
    let (mut terse, mut json, mut all_and, mut byterange) = (false, false, false, false);
    let mut synonyms = false;
    let mut syntax = Syntax::Words;
    let (mut count_only, mut stats) = (false, false);
    let (mut start_doc, mut end_doc, mut repeat) = (0i64, 0i64, 0);
    let mut words: Vec<Vec<u8>> = Vec::new();
    let mut i = 0;
    while i < args.len() {
        let a = args[i].to_str().unwrap_or("");
        let mut number = || {
            i += 1;
            args.get(i).map_or(0, |v| atoi(&bytes(v)))
        };
        match a {
            "-d" => {
                i += 1;
                db_name = args.get(i).cloned();
            }
            "-startdoc" => start_doc = number() as i64,
            "-enddoc" => end_doc = number() as i64,
            "-repeat" => repeat = number().max(1),
            "-t" => terse = true,
            "-json" => json = true,
            "-rpn" if syntax == Syntax::Words => syntax = Syntax::Rpn,
            "-infix" if syntax == Syntax::Words => syntax = Syntax::Infix,
            "-rpn" | "-infix" => {
                eprintln!("isearch-rs: only one of -rpn and -infix");
                return ExitCode::FAILURE;
            }
            "-and" => all_and = true,
            "-byterange" => byterange = true,
            "-q" => {}
            "-count" => count_only = true,
            "-stats" => stats = true,
            "-h" | "--help" => {
                println!("{USAGE}");
                return ExitCode::SUCCESS;
            }
            "-syn" => synonyms = true,
            "-o" | "-p" | "-f" | "-prefix" | "-suffix" => {
                eprintln!("isearch-rs: {a} is not supported");
                return ExitCode::FAILURE;
            }
            _ => words.push(bytes(&args[i])),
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
    let query = words.join(&b' ');

    let t0 = Instant::now();
    let db = match Database::open(&PathBuf::from(&db_name)) {
        Ok(db) => db,
        Err(e) => {
            eprintln!("{e}");
            return ExitCode::FAILURE;
        }
    };
    let t_open = t0.elapsed();
    let (query, mut ops) = match isearch_rs::parse_query(&query, syntax, all_and) {
        Ok(q) => q,
        Err(e) => {
            eprintln!("{e}");
            return ExitCode::FAILURE;
        }
    };

    let mut expanded = None;
    if synonyms {
        ops = db.thesaurus().expand(ops);
        expanded = Some(thesaurus::words(&ops));
    }

    if repeat > 0 {
        let mut times = Vec::new();
        let mut n = 0;
        for _ in 0..repeat {
            let t = Instant::now();
            match isearch_rs::run_query(&Searcher::new(&db), ops.clone()) {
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
    let searcher = Searcher::new(&db);
    let set = match isearch_rs::run_query(&searcher, ops) {
        Ok(s) => s,
        Err(e) => {
            eprintln!("{e}");
            return ExitCode::FAILURE;
        }
    };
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

    // All of them before the first one is shown: the output is either whole or an error.
    let infos: Vec<DocInfo> = match shown.iter().map(|r| db.doc_info(r.mdt)).collect() {
        Ok(infos) => infos,
        Err(e) => {
            eprintln!("{e}");
            return ExitCode::FAILURE;
        }
    };
    let mut out: Vec<u8> = Vec::new();
    if json {
        out.extend_from_slice(b"{\"database\":");
        json_quoted(&mut out, &bytes(&db_name));
        out.extend_from_slice(b",\"query\":");
        json_quoted(&mut out, &query);
        let end = if x2 == 0 { n } else { x2 };
        out.extend_from_slice(
            format!(
                ",\"total_matches\":{n},\"displayed\":{},\"start_doc\":{x1},\"end_doc\":{end},\"results\":[",
                shown.len()
            )
            .as_bytes(),
        );
        for (k, (r, info)) in shown.iter().zip(&infos).enumerate() {
            if k > 0 {
                out.push(b',');
            }
            out.extend_from_slice(
                format!("{{\"rank\":{},\"score\":{},\"path\":", k + 1, set.scaled_score(r.score, 100)).as_bytes(),
            );
            json_quoted(&mut out, &info.path);
            out.extend_from_slice(b",\"file\":");
            json_quoted(&mut out, &info.filename);
            out.extend_from_slice(b",\"key\":");
            json_quoted(&mut out, &info.key);
            out.extend_from_slice(
                format!(",\"brief\":\"\",\"record_start\":{},\"record_end\":{}}}", info.lrs, info.lre).as_bytes(),
            );
        }
        out.extend_from_slice(b"]}\n");
    } else {
        if !terse {
            for part in [&b"Searching database "[..], &bytes(&db_name), b":\nQuery String = ", &query, b"\n"] {
                out.extend_from_slice(part);
            }
            if let Some(words) = &expanded {
                out.extend([b"Expanded Query String = ", words.as_slice(), b"\n"].concat());
            }
            out.extend_from_slice(
                format!("\n{n} document(s) matched your query, {} document(s) displayed.\n\n", shown.len()).as_bytes(),
            );
            if !shown.is_empty() {
                out.extend_from_slice(b"      Score   File\n");
            }
        }
        for (k, (r, info)) in shown.iter().zip(&infos).enumerate() {
            let score = set.scaled_score(r.score, 100);
            if terse {
                out.extend_from_slice(format!("{score} | ").as_bytes());
                for part in [&info.path[..], &info.filename, b" | ", &info.key, b" | "] {
                    out.extend_from_slice(part);
                }
            } else {
                out.extend_from_slice(format!("{:4}.{score:6}   ", k + 1).as_bytes());
                for part in [&info.path[..], &info.filename, b"\n"] {
                    out.extend_from_slice(part);
                }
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
    let mut stdout = std::io::stdout();
    if let Err(e) = stdout.write_all(&out).and_then(|()| stdout.flush()) {
        eprintln!("isearch-rs: cannot write the results: {e}");
        return ExitCode::FAILURE;
    }
    ExitCode::SUCCESS
}
