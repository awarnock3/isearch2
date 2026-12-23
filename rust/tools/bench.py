#!/usr/bin/env python3
"""Time the same queries with Isearch (C++) and isearch-rs.

Usage: bench.py ISEARCH ISEARCH_RS DB QUERYFILE OUT.json [--runs N] [--cold]
                [--source FILE ...]

Each query runs as a separate process, the way a user or a script calls
Isearch, with -q -json -enddoc 10 (both programs then rank every match and
format the top 10). For each query and program:

  warm: one untimed run, then N timed runs; the median is reported.
  cold (--cold): before each of N runs, the index files and the source
        files named with --source are evicted from the page cache with
        posix_fadvise(DONTNEED) (no root needed), so the run reads from disk.

Bytes read from disk are ru_inblock. Peak memory is the child's maximum resident set size (from wait4).
"""
import argparse, glob, json, os, shlex, statistics, subprocess, sys, time


def evict(paths):
    for p in paths:
        try:
            fd = os.open(p, os.O_RDONLY)
        except OSError:
            continue
        try:
            os.posix_fadvise(fd, 0, 0, os.POSIX_FADV_DONTNEED)
        finally:
            os.close(fd)


def run_once(argv):
    t = time.perf_counter()
    p = subprocess.Popen(argv, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL,
                         stdin=subprocess.DEVNULL)
    out = p.stdout.read()
    _, status, ru = os.wait4(p.pid, 0)
    ms = (time.perf_counter() - t) * 1000.0
    start = out.find(b'{"database"')
    total = json.loads(out[start:].decode("latin-1"))["total_matches"] if start >= 0 else None
    return ms, ru.ru_maxrss, total, ru.ru_inblock * 512


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("isearch")
    ap.add_argument("isearch_rs")
    ap.add_argument("db")
    ap.add_argument("queries")
    ap.add_argument("out")
    ap.add_argument("--runs", type=int, default=5)
    ap.add_argument("--cold", action="store_true")
    ap.add_argument("--source", nargs="*", default=[])
    a = ap.parse_args()

    index_files = glob.glob(a.db + ".*")
    cache_files = index_files + a.source
    queries = []
    for line in open(a.queries, encoding="latin-1"):
        line = line.rstrip("\n")
        if line.strip() and not line.startswith("#"):
            queries.append(line)

    progs = {"cpp": a.isearch, "rust": a.isearch_rs}
    results = []
    for q in queries:
        words = shlex.split(q)
        flags = []
        while words and words[0] in ("-and", "-rpn"):
            flags.append(words.pop(0))
        row = {"query": q}
        argvs = {n: [p, "-d", a.db, "-q", "-json", "-enddoc", "10"] + flags + words
                 for n, p in progs.items()}
        got = {n: [] for n in progs}
        if not a.cold:
            for n in progs:
                run_once(argvs[n])
        # The programs alternate so that drift in disk speed hits both.
        for _ in range(a.runs):
            for n in progs:
                if a.cold:
                    evict(cache_files)
                got[n].append(run_once(argvs[n]))
        for n, runs in got.items():
            times = [x[0] for x in runs]
            row[n] = {"median_ms": round(statistics.median(times), 2),
                      "min_ms": round(min(times), 2),
                      "max_ms": round(max(times), 2),
                      "max_rss_kb": max(x[1] for x in runs),
                      "read_bytes": int(statistics.median(x[3] for x in runs)),
                      "matches": runs[-1][2]}
        c, r = row["cpp"]["median_ms"], row["rust"]["median_ms"]
        row["speedup"] = round(c / r, 2) if r else None
        same = row["cpp"]["matches"] == row["rust"]["matches"]
        print(f"{q[:40]:40}  C++ {c:9.1f} ms  Rust {r:8.1f} ms  x{row['speedup']:<7}"
              f" read {row['cpp']['read_bytes'] / 1e6:7.1f}/{row['rust']['read_bytes'] / 1e6:.1f} MB"
              f" matches {row['cpp']['matches']}{'' if same else ' MISMATCH ' + str(row['rust']['matches'])}",
              flush=True)
        results.append(row)

    cs = [x["cpp"]["median_ms"] for x in results]
    rs = [x["rust"]["median_ms"] for x in results]
    summary = {
        "db": a.db, "mode": "cold" if a.cold else "warm", "runs": a.runs,
        "queries": len(results),
        "cpp_total_ms": round(sum(cs), 1), "rust_total_ms": round(sum(rs), 1),
        "geomean_speedup": round(statistics.geometric_mean([c / r for c, r in zip(cs, rs)]), 2),
    }
    json.dump({"summary": summary, "results": results}, open(a.out, "w"), indent=1)
    print(json.dumps(summary))


main()
