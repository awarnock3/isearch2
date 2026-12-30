#!/usr/bin/env python3
"""Run the same queries through Isearch and isearch-rs and compare results.

Usage: compare.py ISEARCH ISEARCH_RS DB QUERYFILE

Each line of QUERYFILE is a query; a line may start with "-and ", "-infix ",
"-rpn " or "-syn " to pass that flag. Both programs are run with -q -json; the
results (rank, score, path, file, key, record range) must match exactly, and
so must the message when a query is refused. The brief is ignored:
isearch-rs does not display records. random_queries.py makes query files.
"""
import json, shlex, subprocess, sys

def run(prog, db, flags, words):
    p = subprocess.run([prog, "-d", db, "-q", "-json"] + flags + words,
                       capture_output=True, stdin=subprocess.DEVNULL)
    out = p.stdout.decode("utf-8")
    start = out.find('{"database"')
    if start < 0:
        return None, p.stderr.decode("utf-8", "replace").strip()
    j = json.loads(out[start:])
    for r in j["results"]:
        r.pop("brief", None)
    # Such as "Field X not present in this index."
    j["message"] = p.stderr.decode("utf-8", "replace").strip()
    return j, None

def main():
    isearch, rs, db, qfile = sys.argv[1:5]
    bad = 0
    n = 0
    for line in open(qfile, encoding="utf-8", errors="surrogateescape"):
        line = line.rstrip("\n")
        if not line.strip() or line.startswith("#"):
            continue
        n += 1
        words = shlex.split(line)
        flags = []
        while words and words[0] in ("-and", "-rpn", "-infix", "-syn"):
            flags.append(words.pop(0))
        a, ea = run(isearch, db, flags, words)
        b, eb = run(rs, db, flags, words)
        if a is None or b is None:
            if ea != eb:
                bad += 1
                print(f"DIFF {line!r}: C++ error={ea!r} Rust error={eb!r}")
            else:
                print(f"ok   {line!r}: {ea}")
            continue
        if a["query"] != b["query"] or a["total_matches"] != b["total_matches"] or a["results"] != b["results"] or a["message"] != b["message"]:
            bad += 1
            print(f"DIFF {line!r}: C++ {a['total_matches']} matches, Rust {b['total_matches']}")
            for x, y in zip(a["results"], b["results"]):
                if x != y:
                    print("   C++ ", x)
                    print("   Rust", y)
                    break
        else:
            print(f"ok   {line!r}: {a['total_matches']} matches")
    print(f"{n - bad}/{n} queries identical")
    sys.exit(1 if bad else 0)

main()
