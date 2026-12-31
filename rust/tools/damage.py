#!/usr/bin/env python3
"""Damages the files of a small database, one after the other, and checks that
isearch-rs says so instead of giving a part of the results.

    damage.py FOLDER_WITH_IINDEX ISEARCH_RS
"""

import json
import os
import subprocess
import sys
import tempfile
import threading
import time

TOOLS, SEARCH = (os.path.abspath(p) for p in sys.argv[1:3])
failed = 0


def check(what, ok, more=""):
    global failed
    print("PASS" if ok else "FAIL", what, "" if ok else more)
    failed += not ok


def write(name, data):
    with open(name, "wb") as f:
        f.write(data)


def run(*args):
    r = subprocess.run(args, stdin=subprocess.DEVNULL, capture_output=True, timeout=60)
    return r.returncode, r.stdout, r.stderr.decode("utf-8", "replace")


def index(*args):
    code, out, err = run(TOOLS + "/Iindex", *args)
    if code:
        sys.exit(f"Iindex {args}: {out.decode(errors='replace')}{err}")


def search(db, *query):
    """The exit code, the number of results (None without JSON) and the messages."""
    code, out, err = run(SEARCH, "-d", db, "-q", "-json", *query)
    return code, json.loads(out)["total_matches"] if out else None, err


def refused(what, result, message="The database is damaged"):
    check(what, result[0] == 1 and result[1] is None and message in result[2], result)


def damaged_files(engine):
    rows = b"".join(b"walnut tree %d,red,%d\n" % (n, n) for n in range(3000))
    write("trees.csv", b"title,colour,size\n" + rows)
    index("-d", engine, "-engine", engine, "-t", "CSV", "trees.csv")
    check(f"{engine}: whole database", search(engine, "walnut") == (0, 3000, ""))
    words = "inx" if engine == "isearch" else "fts"
    for ending in ("mdb", "dfd", words):
        name = f"{engine}.{ending}"
        with open(name, "rb") as f:
            whole = f.read()
        ways = [("missing", None), ("cut off", whole[:-3]), ("half", whole[: len(whole) // 2 + 1])]
        if ending == "mdb":  # For SQLite, such a file is a database without tables.
            ways += [("empty", b""), ("of one byte", whole[:1])]
        for how, data in ways:
            os.remove(name)
            if data is not None:
                write(name, data)
            refused(f"{engine}: .{ending} {how}", search(engine, "walnut", "colour/red"), "")
            write(name, whole)
    # One bad page in the middle of the list of documents.
    name = f"{engine}.mdb"
    with open(name, "rb") as f:
        whole = f.read()
    page = len(whole) // 4096 // 2 * 4096
    write(name, whole[:page] + b"\xff" * 4096 + whole[page + 4096 :])
    result = search(engine, "walnut")
    check(f"{engine}: .mdb with a bad page", result[:2] == (1, None) or result == (0, 3000, ""), result)
    write(name, whole)
    if engine == "isearch":
        for n in range(1, 4):
            name = f"{engine}.{n:03}"
            with open(name, "rb") as f:
                whole = f.read()
            write(name, whole[:-3])
        refused("isearch: places of a field cut off", search(engine, "colour/red"))


def names_in_latin1(engine):
    for n, (field, word) in enumerate(((b"Gr\xf6\xdfe", b"walnut"), (b"Gr\xe4\xdfe", b"maple"))):
        write(f"latin{n}.txt", field + b": " + word + b"\n")
    db = "latin" + engine
    index("-d", db, "-engine", engine, "-t", "COLONDOC", "latin0.txt", "latin1.txt")
    for query, expected in ((b"Gr\xf6\xdfe/walnut", 1), (b"Gr\xe4\xdfe/walnut", 0), (b"Gr\xe4\xdfe/maple", 1)):
        result = search(db, query)
        check(f"{engine}: field name in Latin-1, {query!r}", result == (0, expected, ""), result)


def shorter_document():
    """A document that gets shorter while the search reads it."""
    text = b"".join(b"walnut %06d\n" % n for n in range(200000))
    write("big.txt", text)
    index("-d", "big", "-engine", "isearch", "big.txt")
    codes, end = set(), time.time() + 5
    while time.time() < end and codes <= {0, 1}:
        write("big.txt", text)
        shorter = threading.Timer(0.002 * (len(codes) + int(time.time() * 1000) % 10), write, ("big.txt", b""))
        shorter.start()
        codes.add(search("big", '"walnut 1*"', "walnut 100000")[0])
        shorter.join()
    check("a document gets shorter during the search", codes <= {0, 1}, codes)


def fgdc():
    text = b"<metadata><idinfo><citation><citeinfo><title>Ocean</title></citeinfo></citation></idinfo></metadata>\n"
    write("ocean.xml", text)
    index("-d", "fgdc", "-t", "FGDC", "ocean.xml")
    result = search("fgdc", "ocean")
    check("FGDC", result == (0, 1, ""), result)
    write("ocean.xml", text + b"\n")
    refused("FGDC file changed", search("fgdc", "ocean"), "FGDC source has changed")
    os.remove("ocean.xml")
    refused("FGDC file deleted", search("fgdc", "ocean"), "FGDC source has changed")


def main():
    with tempfile.TemporaryDirectory(prefix="isearch-rs-") as folder:
        os.chdir(folder)
        for engine in ("isearch", "fts5"):
            damaged_files(engine)
            names_in_latin1(engine)
        shorter_document()
        fgdc()
        write("list.vdb", b"isearch\nfts5\n")
        refused("list of databases", search("list", "walnut"), "one database at a time")
        os.chdir("/")
    sys.exit(f"{failed} failed" if failed else 0)


main()
