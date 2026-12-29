#!/usr/bin/env python3
"""Side-by-side timing of several search programs on one index.

Usage:
  sidebyside.py DB QUERYFILE OUT.json --prog NAME=PROGRAM[,EXTRA_ARG...] ...
                [--runs N] [--cold --source FILE ...] [--cpu N]

Every program gets the same index, the same queries and the same arguments
(-d DB -q -json -enddoc 10, then any per-program EXTRA_ARGs, then the
query), and must report the same total_matches; a mismatch is recorded and
printed. To keep other variables out:

  * Programs alternate within each round, and the order rotates every
    round, so drift in disk or VM speed is shared out evenly.
  * With --cpu N every run is pinned to that CPU (taskset).
  * warm: one untimed run of each program first, then N timed rounds.
    cold (--cold): the index files and the --source files are evicted from
    the page cache (posix_fadvise DONTNEED, no root needed) before every
    run, so each run reads from disk.
  * For each run: wall time, user and system CPU, peak memory and bytes
    read from disk (from wait4), so time can be split into CPU and waiting.

Reports min, median and max per query and program.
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
    wall = (time.perf_counter() - t) * 1000.0
    start = out.find(b'{"database"')
    total = None
    if start >= 0:
        try:
            total = json.loads(out[start:].decode("latin-1"))["total_matches"]
        except ValueError:
            total = "bad-json"
    return {"wall_ms": wall, "user_ms": ru.ru_utime * 1000.0, "sys_ms": ru.ru_stime * 1000.0,
            "rss_kb": ru.ru_maxrss, "read_bytes": ru.ru_inblock * 512, "matches": total}


def stats(runs, key):
    v = [r[key] for r in runs]
    return {"min": round(min(v), 2), "median": round(statistics.median(v), 2), "max": round(max(v), 2)}


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("db")
    ap.add_argument("queries")
    ap.add_argument("out")
    ap.add_argument("--prog", action="append", required=True)
    ap.add_argument("--runs", type=int, default=5)
    ap.add_argument("--cold", action="store_true")
    ap.add_argument("--source", nargs="*", default=[])
    ap.add_argument("--cpu", type=int)
    a = ap.parse_args()

    progs = []
    for spec in a.prog:
        name, _, rest = spec.partition("=")
        parts = rest.split(",")
        progs.append((name, parts[0], parts[1:]))
    names = [p[0] for p in progs]

    cache_files = [f for f in glob.glob(a.db + ".*") if not f.endswith(("-wal", "-shm"))] + a.source
    queries = [l.rstrip("\n") for l in open(a.queries, encoding="latin-1")
               if l.strip() and not l.startswith("#")]
    pin = ["taskset", "-c", str(a.cpu)] if a.cpu is not None else []

    results = []
    for q in queries:
        words = shlex.split(q)
        flags = []
        while words and words[0] in ("-and", "-rpn"):
            flags.append(words.pop(0))
        argv = {n: pin + [p, "-d", a.db, "-q", "-json", "-enddoc", "10"] + extra + flags + words
                for n, p, extra in progs}
        got = {n: [] for n in names}
        if not a.cold:
            for n in names:
                run_once(argv[n])
        for r in range(a.runs):
            order = names[r % len(names):] + names[:r % len(names)]
            for n in order:
                if a.cold:
                    evict(cache_files)
                got[n].append(run_once(argv[n]))
        row = {"query": q}
        for n in names:
            runs = got[n]
            row[n] = {"wall_ms": stats(runs, "wall_ms"), "user_ms": stats(runs, "user_ms"),
                      "sys_ms": stats(runs, "sys_ms"),
                      "max_rss_kb": max(x["rss_kb"] for x in runs),
                      "read_mb": round(statistics.median(x["read_bytes"] for x in runs) / 1e6, 2),
                      "matches": sorted({str(x["matches"]) for x in runs})}
        m = {n: row[n]["matches"] for n in names}
        row["same_matches"] = len({tuple(v) for v in m.values()}) == 1 and all(len(v) == 1 for v in m.values())
        line = f"{q[:38]:38}"
        for n in names:
            line += f"  {n} {row[n]['wall_ms']['median']:9.1f}"
        line += f"  matches {m[names[0]][0]}" + ("" if row["same_matches"] else f"  MISMATCH {m}")
        print(line, flush=True)
        results.append(row)

    summary = {"db": a.db, "mode": "cold" if a.cold else "warm", "runs": a.runs,
               "queries": len(results), "cpu": a.cpu,
               "programs": {n: {"path": p, "extra_args": e} for n, p, e in progs},
               "all_same_matches": all(r["same_matches"] for r in results),
               "load_avg_end": os.getloadavg()}
    for n in names:
        summary[n + "_total_ms"] = round(sum(r[n]["wall_ms"]["median"] for r in results), 1)
    base = names[0]
    for n in names[1:]:
        summary[f"geomean_{base}_over_{n}"] = round(statistics.geometric_mean(
            [r[base]["wall_ms"]["median"] / r[n]["wall_ms"]["median"] for r in results]), 2)
    json.dump({"summary": summary, "results": results}, open(a.out, "w"), indent=1)
    print(json.dumps(summary))


main()
