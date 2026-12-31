#!/bin/bash
#
# integration_tests.sh
#
# Integration test suite for the Isearch2 toolset.
#
# Exercises the four CLI binaries (Iindex, Isearch, Iget, Iutil) against
# freshly-built indexes of the SGML, HTML, and Markdown documents under
# testdocs/, and exercises the HTTP JSON API (Isearch-cgi/isrch_api) with
# curl by running it as a CGI script under a small Python CGI HTTP
# server.
#
# Usage:
#   ./integration_tests.sh
#
# Requires: bin/Iindex, bin/Isearch, bin/Iget, bin/Iutil, and
# Isearch-cgi/isrch_api to already be built (run `./configure && make`,
# then `cd Isearch-cgi && make` first if they are missing).
# Requires python3 (for the disposable CGI HTTP server) and curl.

set -u

ROOT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
BIN_DIR="$ROOT_DIR/bin"
CGI_DIR="$ROOT_DIR/Isearch-cgi"
TESTDOCS_DIR="$ROOT_DIR/testdocs"

IINDEX="$BIN_DIR/Iindex"
ISEARCH="$BIN_DIR/Isearch"
IGET="$BIN_DIR/Iget"
IUTIL="$BIN_DIR/Iutil"
ISRCH_API="$CGI_DIR/isrch_api"

WORK_DIR=$(mktemp -d /tmp/isearch_integration.XXXXXX)
CGI_ROOT="$WORK_DIR/cgi-root"
CGI_BIN="$CGI_ROOT/cgi-bin"
DB_DIR="$WORK_DIR/db"
API_PORT=8123
API_PID=""

PASS_COUNT=0
FAIL_COUNT=0
CURL_TIMEOUT=${CURL_TIMEOUT:-10}

curl_api() {
  curl --connect-timeout 5 --max-time "$CURL_TIMEOUT" "$@"
}

# ---------------------------------------------------------------------------
# Helpers
# ---------------------------------------------------------------------------

pass() {
  PASS_COUNT=$((PASS_COUNT + 1))
  echo "  PASS: $1"
}

fail() {
  FAIL_COUNT=$((FAIL_COUNT + 1))
  echo "  FAIL: $1"
}

section() {
  echo
  echo "=== $1 ==="
}

# assert_contains OUTPUT NEEDLE LABEL
# Passes if NEEDLE is found somewhere in OUTPUT.
assert_contains() {
  local output="$1" needle="$2" label="$3"
  if printf '%s' "$output" | grep -qF -- "$needle"; then
    pass "$label"
  else
    fail "$label (expected to find: $needle)"
  fi
}

# assert_exit_zero STATUS LABEL
assert_exit_zero() {
  local status="$1" label="$2"
  if [ "$status" -eq 0 ]; then
    pass "$label"
  else
    fail "$label (exit status $status)"
  fi
}

cleanup() {
  if [ -n "$API_PID" ] && kill -0 "$API_PID" 2>/dev/null; then
    kill "$API_PID" 2>/dev/null
    wait "$API_PID" 2>/dev/null
  fi
  rm -rf "$WORK_DIR"
}
trap cleanup EXIT

# ---------------------------------------------------------------------------
# Pre-flight checks
# ---------------------------------------------------------------------------

section "Pre-flight checks"

for exe in "$IINDEX" "$ISEARCH" "$IGET" "$IUTIL" "$ISRCH_API"; do
  if [ -x "$exe" ]; then
    pass "$exe is present and executable"
  else
    fail "$exe is missing or not executable"
  fi
done

if ! command -v curl >/dev/null 2>&1; then
  echo "curl is required for API tests but was not found; aborting." >&2
  exit 1
fi
if ! command -v python3 >/dev/null 2>&1; then
  echo "python3 is required to host the CGI API for curl tests; aborting." >&2
  exit 1
fi

mkdir -p "$DB_DIR" "$CGI_BIN"

# ---------------------------------------------------------------------------
# Iindex: build one database per doctype from testdocs/
# ---------------------------------------------------------------------------

section "Iindex: indexing testdocs/ by doctype"

# HTML doctype
HTML_DB="$DB_DIR/HTMLtest"
out=$("$IINDEX" -d "$HTML_DB" -t HTML "$TESTDOCS_DIR"/html/*.html 2>&1)
status=$?
assert_exit_zero "$status" "Iindex -d -t HTML (build HTML index)"
assert_contains "$out" "Database files saved to disk." "Iindex HTML: reports success"

# Markdown doctype
MD_DB="$DB_DIR/MDtest"
out=$("$IINDEX" -d "$MD_DB" -t MARKDOWN "$TESTDOCS_DIR"/Markdown/*.md 2>&1)
status=$?
assert_exit_zero "$status" "Iindex -d -t MARKDOWN (build Markdown index)"
assert_contains "$out" "Database files saved to disk." "Iindex Markdown: reports success"

# SGML doctype (SGMLTAG parses generic SGML/XML-ish tagged text)
SGML_DB="$DB_DIR/SGMLtest"
out=$("$IINDEX" -d "$SGML_DB" -t SGMLTAG "$TESTDOCS_DIR"/sgml/*.sgml 2>&1)
status=$?
assert_exit_zero "$status" "Iindex -d -t SGMLTAG (build SGML index)"
assert_contains "$out" "Database files saved to disk." "Iindex SGML: reports success"

# -f: index from a file list instead of argv
FILELIST="$WORK_DIR/html_filelist.txt"
printf '%s\n' "$TESTDOCS_DIR"/html/*.html > "$FILELIST"
FROMFILE_DB="$DB_DIR/HTMLfromfile"
out=$("$IINDEX" -d "$FROMFILE_DB" -t HTML -f "$FILELIST" 2>&1)
status=$?
assert_exit_zero "$status" "Iindex -f (index from file list)"
assert_contains "$out" "Database files saved to disk." "Iindex -f: reports success"

# -m: megabytes-per-load-batch tuning (should not change results, just exercised)
MTUNE_DB="$DB_DIR/HTMLmtune"
out=$("$IINDEX" -d "$MTUNE_DB" -t HTML -m 4 "$TESTDOCS_DIR"/html/*.html 2>&1)
status=$?
assert_exit_zero "$status" "Iindex -m (load batch size in MB)"

# A record larger than the -m value (here 1 MB), with a small file on
# either side: Iindex has to enlarge its buffer and carry on.
BIG_DIR="$WORK_DIR/bigrecord"
mkdir -p "$BIG_DIR"
echo "alphabefore" > "$BIG_DIR/a.txt"
{ echo "alphabigstart"; yes "filler words here" | head -n 150000; echo "alphabigend"; } > "$BIG_DIR/b.txt"
echo "alphaafter" > "$BIG_DIR/c.txt"
BIG_DB="$DB_DIR/BIGRECORD"
out=$("$IINDEX" -d "$BIG_DB" -m 1 "$BIG_DIR"/a.txt "$BIG_DIR"/b.txt "$BIG_DIR"/c.txt 2>&1)
status=$?
assert_exit_zero "$status" "Iindex: record larger than the -m value"
out=$(for w in alphabefore alphabigstart alphabigend alphaafter; do
        "$ISEARCH" -d "$BIG_DB" -q -json "$w" 2>&1 | grep -ao '"total_matches":1,'
      done | wc -l)
assert_contains "$out" "4" "Isearch: finds the large record and both its neighbours"

# -r: recursive descent.
RECURSE_DB="$DB_DIR/Recursetest"
out=$("$IINDEX" -d "$RECURSE_DB" -t HTML -r "$TESTDOCS_DIR/html" 2>&1)
status=$?
assert_exit_zero "$status" "Iindex -r (recursive descent)"
out=$("$ISEARCH" -d "$RECURSE_DB" -t -q tutorial 2>&1)
assert_contains "$out" "IsearchTutorial.html" "Isearch finds a document indexed with -r"

TREE_DIR="$WORK_DIR/a tree"
mkdir -p "$TREE_DIR/sub"
echo "treeword" > "$TREE_DIR/top.txt"
echo "treeword" > "$TREE_DIR/sub/below.txt"
echo "treeword" > "$TREE_DIR/sub/below.log"
ln -s .. "$TREE_DIR/sub/loop"
(cd "$TREE_DIR" && "$IINDEX" -d ../tree -r . >/dev/null 2>&1)
out=$("$ISEARCH" -d "$WORK_DIR/tree" -t treeword 2>&1 | wc -l)
assert_contains "$out" "3" "Iindex -r: every file once, with a space in a name and a link back"
(cd "$TREE_DIR" && "$IINDEX" -d ../tree 'sub/*.txt' >/dev/null 2>&1)
out=$("$ISEARCH" -d "$WORK_DIR/tree" -t treeword 2>&1)
assert_contains "$out" "below.txt" "Iindex with a quoted pattern"

# ---------------------------------------------------------------------------
# Isearch: run searches, formats, boolean modes, and pagination flags
# ---------------------------------------------------------------------------

section "Isearch: querying the HTML index"

out=$("$ISEARCH" -d "$HTML_DB" -t -q tutorial 2>&1)
assert_contains "$out" "IsearchTutorial.html" "Isearch: simple term search finds expected doc"

out=$("$ISEARCH" -d "$HTML_DB" -p B -f TEXT -t -q tutorial 2>&1)
assert_contains "$out" "IsearchTutorial.html" "Isearch -p B -f TEXT (brief element set, TEXT syntax)"

out=$("$ISEARCH" -d "$HTML_DB" -f HTML -t -q tutorial 2>&1)
assert_exit_zero "$?" "Isearch -f HTML (HTML record syntax)"

out=$("$ISEARCH" -d "$HTML_DB" -json -q tutorial 2>&1)
assert_contains "$out" '"database"' "Isearch -json (JSON output)"

out=$("$ISEARCH" -d "$HTML_DB" -rpn -t -q tutorial quickstart or 2>&1)
assert_contains "$out" "IsearchTutorial.html" "Isearch -rpn (reverse-Polish boolean query)"

out=$("$ISEARCH" -d "$HTML_DB" -infix -t -q 'tutorial or guide' 2>&1)
assert_contains "$out" "QuickStart.html" "Isearch -infix (infix boolean query)"

out=$("$ISEARCH" -d "$HTML_DB" -and -t -q isearch tutorial 2>&1)
assert_contains "$out" "IsearchTutorial.html" "Isearch -and (AND combination of terms)"

# Words that are too common to be indexed are ignored, and only those.
expected=$("$ISEARCH" -d "$HTML_DB" -t -q tutorial 2>&1)
if [ -n "$expected" ] &&
   [ "$("$ISEARCH" -d "$HTML_DB" -and -t -q the tutorial 2>&1)" = "$expected" ] &&
   [ "$("$ISEARCH" -d "$HTML_DB" -and -t -q tutorial of the 2>&1)" = "$expected" ] &&
   [ "$("$ISEARCH" -d "$HTML_DB" -infix -t -q '(the or a) and tutorial' 2>&1)" = "$expected" ] &&
   [ "$("$ISEARCH" -d "$HTML_DB" -infix -t -q 'tutorial and "of the"' 2>&1)" = "$expected" ]; then
  pass "Isearch: common words are ignored in a search for all words"
else
  fail "Isearch: common words are ignored in a search for all words"
fi
if [ -z "$("$ISEARCH" -d "$HTML_DB" -t -q the 2>/dev/null)" ] &&
   [ -z "$("$ISEARCH" -d "$HTML_DB" -and -t -q zzznosuchword tutorial 2>/dev/null)" ]; then
  pass "Isearch: a common word alone, or a word that is in no document, finds nothing"
else
  fail "Isearch: a common word alone, or a word that is in no document, finds nothing"
fi

out=$("$ISEARCH" -d "$HTML_DB" -syn "$WORK_DIR/nonexistent_syn.txt" -t -q tutorial 2>&1)
# Synonym file is optional/absent here; just confirm the flag is accepted
# without the process crashing outright.
assert_contains "$out" "IsearchTutorial" "Isearch -syn (synonym file flag accepted)"

out=$("$ISEARCH" -d "$HTML_DB" -prefix '>>>' -suffix '<<<' -t -q tutorial 2>&1)
assert_exit_zero "$?" "Isearch -prefix/-suffix (term highlighting markers)"

out=$("$ISEARCH" -d "$HTML_DB" -byterange -t -q tutorial 2>&1)
assert_contains "$out" "[ 0 -" "Isearch -byterange (byte offsets reported)"

out=$("$ISEARCH" -d "$HTML_DB" -startdoc 1 -enddoc 1 -t -q tutorial 2>&1)
assert_contains "$out" "IsearchTutorial.html" "Isearch -startdoc/-enddoc (result window)"

out=$("$ISEARCH" -d "$HTML_DB" -t -infix 'tutorial near isearch' 2>&1)
status=$?
if [ "$status" -ne 0 ] && printf '%s' "$out" | grep -q "has no NEAR"; then
  pass "Isearch -infix with NEAR: refused, not an empty list"
else
  fail "Isearch -infix with NEAR: exit $status, $out"
fi

out=$("$ISEARCH" -d "$HTML_DB" -t -infix '(tutorial and isearch) andnot zzznosuchword' 2>&1 | head -1)
assert_contains "$out" "100 | " "Isearch: the best result scores 100 after ANDNOT"

for q in 'tutorial and' 'tutorial isearch' 'and tutorial isearch'; do
  # shellcheck disable=SC2086
  if out=$("$ISEARCH" -d "$HTML_DB" -t -rpn $q 2>&1); then
    fail "Isearch -rpn: refused with a message: $q ($out)"
  else
    assert_contains "$out" "ERROR: " "Isearch -rpn: refused with a message: $q"
  fi
done
out=$("$ISEARCH" -d "$HTML_DB" -t -infix 'tutorial (isearch or' 2>&1)
assert_contains "$out" 'INFIX QUERY ERROR: There must be a word after "or".' "Isearch -infix: says what is wrong"

# A database in the current directory: its synonyms used to go to "/".
mkdir -p "$WORK_DIR/here"
echo "manual = tutorial + guidebook" > "$WORK_DIR/here/words"
(cd "$WORK_DIR/here" && "$IINDEX" -d SYN -t HTML -syn words "$ROOT_DIR"/testdocs/html/*.html >/dev/null 2>&1)
out=$(cd "$WORK_DIR/here" && "$ISEARCH" -d SYN -t -syn guidebook 2>&1)
assert_contains "$out" "IsearchTutorial.html" "Isearch -syn (synonyms of a database in the current directory)"

# More than 100 synonyms used to crash the search.
{ for i in $(seq 1 400); do echo "none$i=nil$i+nought$i"; done; echo "tutorial=guidebook+primer"; } >"$WORK_DIR/here/many"
(cd "$WORK_DIR/here" && "$IINDEX" -d MANY -t HTML -syn many "$ROOT_DIR"/testdocs/html/*.html >/dev/null 2>&1)
out=$(cd "$WORK_DIR/here" && "$ISEARCH" -d MANY -t -syn guidebook 2>&1)
assert_contains "$out" "IsearchTutorial.html" "Isearch -syn (more than 100 synonyms)"

# -syn used to make a plain list of words out of the query.
out=$(cd "$WORK_DIR/here" && "$ISEARCH" -d SYN -t -syn -infix 'isearch andnot guidebook' 2>&1)
assert_contains "$(echo "$out" | grep -c 'IsearchTutorial.html')" "0" "Isearch -syn keeps the operators"
out=$(cd "$WORK_DIR/here" && "$ISEARCH" -d SYN -t -syn -and guidebook isearch 2>&1)
assert_contains "$out" "IsearchTutorial.html" "Isearch -syn -and wants only one of the synonyms"
out=$(cd "$WORK_DIR/here" && "$ISEARCH" -d SYN -t -syn manual 2>&1)
assert_contains "$out" "IsearchTutorial.html" "Isearch -syn finds the synonyms of the word on the left"

# Synonyms with accents used to be found only as they are in the file.
echo "Une belle école." >"$WORK_DIR/here/e1.txt"
echo "Un vieux lycée." >"$WORK_DIR/here/e2.txt"
echo "École = lycée" >"$WORK_DIR/here/ecoles"
for engine in isearch fts5; do
  (cd "$WORK_DIR/here" && "$IINDEX" -d ECOLE-$engine -engine $engine -syn ecoles e1.txt e2.txt >/dev/null 2>&1)
  for word in école ECOLE LYCÉE lycee; do
    out=$(cd "$WORK_DIR/here" && "$ISEARCH" -d ECOLE-$engine -t -syn $word 2>&1)
    assert_contains "$(echo "$out" | grep -c 'e[12].txt')" "2" "Isearch -syn $word, with or without accents ($engine)"
  done
done

# Iindex -update: new, changed and missing files.
U="$WORK_DIR/update"
for engine in isearch fts5; do
  rm -rf "$U"; mkdir -p "$U/docs/sub"
  update() { "$IINDEX" -d "$U/DB" -engine $engine -t HTML -update -r "$U/docs" 2>&1; }
  found() { "$ISEARCH" -d "$U/DB" -t "$1" 2>/dev/null | grep -c ' | '; }
  for word in apple pear plum; do
    echo "<html><head><title>One $word</title></head><body>fruit</body></html>" >"$U/docs/$word.html"
  done
  update >/dev/null
  assert_contains "$(found fruit)" "3" "Iindex -update makes a database ($engine)"
  assert_contains "$(update)" "0 file(s) new, 0 changed, 0 gone." "Iindex -update: nothing has changed ($engine)"
  echo "<html><head><title>One lemon</title></head><body>fruit, yellow</body></html>" >"$U/docs/apple.html"
  echo "<html><head><title>One fig</title></head><body>fruit</body></html>" >"$U/docs/sub/fig.html"
  rm "$U/docs/pear.html"
  assert_contains "$(update)" "1 file(s) new, 1 changed, 1 gone." "Iindex -update sees what has changed ($engine)"
  out="$(found fruit) $(found title/lemon) $(found title/fig) $(found title/plum) $(found title/apple) $(found title/pear)."
  assert_contains "$out" "3 1 1 1 0 0." "Iindex -update: the documents are right ($engine)"
  mv "$U/docs" "$U/away"
  out=$(update)
  assert_contains "$out" "Nothing was changed." "Iindex -update when all files are missing ($engine)"
  mv "$U/away" "$U/docs"
  assert_contains "$(update) $(found fruit)." "The database is up to date. 3." "Iindex -update when they are back ($engine)"
done

# FGDC files that have changed stop all searches, until -update has run.
mkdir "$U/maps"
map() { echo "<metadata><idinfo><title>$2</title><bounding><westbc>$3</westbc><eastbc>-70</eastbc><northbc>40</northbc><southbc>30</southbc></bounding></idinfo></metadata>" >"$U/maps/$1.xml"; }
maps() { "$ISEARCH" -d "$U/MAPS" "$1" 2>&1 </dev/null | grep -o '^[0-9]* document(s) matched\|with Iindex -update'; }
for engine in isearch fts5; do
  rm -f "$U"/maps/*; map a Alpha -80; map b Beta -90; map c Gamma -100
  "$IINDEX" -d "$U/MAPS" -engine $engine -t FGDC "$U"/maps/*.xml >/dev/null 2>&1
  assert_contains "$(maps 'westbc/<-85')" "2 document(s)" "FGDC: a search for numbers ($engine)"
  map a 'Oil &amp; gas' -80
  "$IINDEX" -d "$U/MAPS" -update "$U"/maps/*.xml >/dev/null 2>&1
  assert_contains "$("$ISEARCH" -d "$U/MAPS" -q -p B oil 2>&1 </dev/null)" "Oil & gas" "FGDC: the title without codes of XML ($engine)"
  map a Longer -120; rm "$U/maps/b.xml"; map d Delta -110
  assert_contains "$(maps title/gamma)" "with Iindex -update" "FGDC: a changed file stops the search ($engine)"
  "$IINDEX" -d "$U/MAPS" -update "$U"/maps/*.xml >/dev/null 2>&1
  out="$(maps 'westbc/<-85') $(maps title/longer) $(maps 'title/alpha or title/beta') $(maps 'bounding/RECT{35 34 -130 -115}')"
  assert_contains "$out" "3 document(s) matched 1 document(s) matched 0 document(s) matched 1 document(s) matched" "FGDC: Iindex -update brings it up to date ($engine)"
done

# Files of several types in one run: each type reads its own numbers and areas.
for engine in isearch fts5; do
  for other in a z; do
    rm -f "$U"/maps/* "$U"/MAPS.*; map m Alpha -80; echo "plain words" >"$U/maps/$other.txt"
    "$IINDEX" -d "$U/MAPS" -engine $engine -t FGDC "$U/maps/m.xml" >/dev/null 2>&1
    "$IINDEX" -d "$U/MAPS" -a -t SIMPLE "$U/maps/$other.txt" >/dev/null 2>&1
    map m Longer -90; echo "more plain words" >"$U/maps/$other.txt"
    "$IINDEX" -d "$U/MAPS" -update "$U"/maps/* >/dev/null 2>&1
    assert_contains "$(maps 'bounding/RECT{35 34 -95 -85}') $(maps 'westbc/-90')" "1 document(s) matched 1 document(s) matched" "Iindex -update with FGDC and $other.txt of type SIMPLE ($engine)"
  done
done

# A file with many FGDC records. It was read again for each of them.
{ echo "<all>"; for n in $(seq 1000); do echo "<metadata><idinfo><title>map number$n</title><bounding><westbc>-$((n % 90 + 80))</westbc><eastbc>-70</eastbc><northbc>40</northbc><southbc>30</southbc></bounding></idinfo></metadata>"; done; echo "</all>"; } >"$U/many.xml"
"$IINDEX" -d "$U/MANY" -t FGDC "$U/many.xml" >/dev/null 2>&1
out=$("$ISEARCH" -d "$U/MANY" title/number777 2>&1 </dev/null; "$ISEARCH" -d "$U/MANY" 'westbc/-137' 2>&1 </dev/null)
assert_contains "$(echo "$out" | grep -o '^[0-9]* document(s) matched' | tr '\n' ' ')" "1 document(s) matched 11 document(s) matched" "FGDC: many records in one file"

# A search in a damaged database fails. It must not look as if nothing was found.
G="$U/damage"
for engine in isearch fts5; do
  rm -rf "$G"; mkdir "$G"; rm -f "$U"/maps/*; map a Alpha -80; map b Beta -90
  "$IINDEX" -d "$G/OK" -engine $engine -t FGDC "$U"/maps/*.xml >/dev/null 2>&1
  words=inx; [ $engine = fts5 ] && words=fts
  numbers=$(awk 'prev ~ /^[0-9]+$/ && /^2$/ { number = prev } /^WESTBC$/ { printf "%03d", number } { prev = $0 }' "$G/OK.dfd")
  for damage in gone short; do
    result=""
    for pair in "$words title/alpha" "mdb title/alpha" "dfd title/alpha" "$numbers westbc/-80"; do
      set -- $pair
      rm -f "$G"/BAD.*; for f in "$G"/OK.*; do cp -p "$f" "$G/BAD.${f##*.}"; done
      if [ $damage = gone ]; then rm "$G/BAD.$1"; else truncate -s -3 "$G/BAD.$1"; fi
      [ $damage$1 = shortmdb ] && continue	# SQLite reads it
      out=$("$ISEARCH" -d "$G/BAD" "$2" 2>&1 </dev/null); status=$?
      result="$result$1:$status:$(echo "$out" | grep -c 'ERROR: The database is damaged'):$(echo "$out" | grep -c matched) "
    done
    expected="$words:1:1:0 mdb:1:1:0 dfd:1:1:0 $numbers:1:1:0 "
    [ $damage = short ] && expected="$words:1:1:0 dfd:1:1:0 $numbers:1:1:0 "
    assert_contains "=$result=" "=$expected=" "Isearch: a file of the database is $damage ($engine)"
  done
  # Iutil -c made an empty file of it.
  before=$(cksum <"$G/BAD.$numbers")
  "$IUTIL" -d "$G/BAD" -del 1 >/dev/null 2>&1
  "$IUTIL" -d "$G/BAD" -c >/dev/null 2>&1; status=$?
  assert_contains "$status $(cksum <"$G/BAD.$numbers")" "1 $before" "Iutil -c leaves a damaged database as it is ($engine)"
done
"$ISEARCH" -d "$G/none" word >/dev/null 2>&1 </dev/null
assert_contains "$?" "1" "Isearch: no such database"

# Searches go on while Iindex works: it changes a copy of the database.
L="$WORK_DIR/live"; mkdir -p "$L/docs" "$L/books"
for n in $(seq 300); do echo "zebra number$n" >"$L/docs/$n.txt"; done
for engine in isearch fts5; do
  D="$L/$engine"
  zebras() { "$ISEARCH" -d "$D" -q -enddoc 1 "${1:-zebra}" 2>&1 </dev/null | grep -o '^[0-9]* document(s) matched'; }
  build() { "$IINDEX" -d "$D" -engine $engine "$@" "$L"/docs/*.txt 2>&1; }
  build >/dev/null
  ( for i in 1 2 3 4 5; do build >/dev/null; echo "zebra more" >"$L/docs/more$i.txt"; rm "$L/docs/more$i.txt"; done; touch "$L/end" ) &
  good=0; bad=0
  while [ ! -e "$L/end" ]; do
    if [ "$(zebras)" = "300 document(s) matched" ]; then good=$((good+1)); else bad=$((bad+1)); fi
  done
  wait $!; rm "$L/end"
  assert_contains "$([ $good -gt 0 ] && echo some) $bad" "some 0" "Searches find everything while Iindex makes the database again ($engine)"

  # A run without a result, or one that was killed, leaves the old database.
  out=$("$IINDEX" -d "$D" -t XMLNORM "$ROOT_DIR/README.md" 2>&1); code=$?
  assert_contains "$code $(zebras)" "1 300 document(s) matched" "Iindex leaves the old database if no file is valid ($engine)"
  mkdir "$D.updating"; echo half >"$D.updating/$engine.dbi"
  echo "zebra late" >"$L/docs/late.txt"
  build -update >/dev/null
  assert_contains "$(zebras) $(zebras late) $(ls -d "$D".updating 2>&1 | grep -c 'No such')" "301 document(s) matched 1 document(s) matched 1" "Iindex -update after a run that was killed ($engine)"
  rm "$L/docs/late.txt"
  build -update -inplace >/dev/null
  assert_contains "$(zebras)" "300 document(s) matched" "Iindex -update -inplace ($engine)"
  build -a >/dev/null
  key=$("$IUTIL" -d "$D" -v 2>&1 | grep '/5.txt' | head -1 | grep -o '\[[0-9]*\]' | tr -d '[]')
  "$IUTIL" -d "$D" -del "$key" >/dev/null 2>&1
  "$IUTIL" -d "$D" -c -optimize >/dev/null 2>&1
  assert_contains "$(zebras) $(ls "$L" | grep -c "^$engine.inx\.\|updating")" "599 document(s) matched 0" "Iutil -c -optimize ($engine)"
  "$IINDEX" -d "$D" -engine $engine -gils "$L"/docs/*.txt >/dev/null 2>&1
  assert_contains "$(grep -o '<Title>.*</Title>' "$D.gils")" "/live/$engine</Title>" "Iindex -gils writes the name of the database ($engine)"

  # The unpacked text of a book that has changed, and of one that has not.
  cp "$ROOT_DIR/data/EPUB/lighthouse.epub" "$L/books/one.epub"
  cp "$ROOT_DIR/data/DOCX/harbour-report.docx" "$L/books/two.docx"
  B="$L/books-$engine"
  "$IINDEX" -d "$B" -engine $engine -t EPUB "$L/books/one.epub" >/dev/null 2>&1
  "$IINDEX" -d "$B" -a -t DOCX "$L/books/two.docx" >/dev/null 2>&1
  texts=$(find "$B.unpacked" -type f | sort)
  before=$("$ISEARCH" -d "$B" -q harbour lighthouse 2>&1 </dev/null | grep -c '\.')
  touch "$L/books/two.docx"
  "$IINDEX" -d "$B" -update "$L"/books/* >/dev/null 2>&1
  after=$("$ISEARCH" -d "$B" -q harbour lighthouse 2>&1 </dev/null | grep -c '\.')
  assert_contains "$([ "$before" -gt 2 ] && [ "$before" = "$after" ] && [ "$texts" = "$(find "$B.unpacked" -type f | sort)" ] && echo same)" "same" "Iindex -update keeps the unpacked text of books ($engine)"
done

# A list of files that is not there used to delete the database.
"$IINDEX" -d "$U/DB" -f "$U/nolist" >/dev/null 2>&1
assert_contains "$? $(found fruit)." "1 3." "Iindex -f without a list leaves the database alone"

# Two programs that changed a database at the same time spoiled it.
if command -v flock >/dev/null 2>&1; then
  out=$(flock "$U/DB.lck" "$IINDEX" -d "$U/DB" -a "$U/docs/kiwi.html" 2>&1; echo "status $?")
  assert_contains "$out $(found fruit)." "at the moment. Nothing was changed." "Iindex waits for no one"
  assert_contains "$out $(found fruit)." "status 1 3." "Iindex does not touch a database that is being changed"
  assert_contains "$(flock "$U/DB.lck" "$IUTIL" -d "$U/DB" -erase 2>&1) $(found fruit)." "3." "Iutil -erase neither"
  assert_contains "$(flock "$U/DB.lck" "$IUTIL" -d "$U/DB" -vi 2>&1)" "Total number of documents: 3" "Iutil -vi needs no lock"
fi

# Names in the list can be long, and lines can be empty.
part=$(printf 'x%.0s' $(seq 190))
long="$U/$part/$part/$part/$part/$part/$part"
mkdir -p "$long"
echo "a melon" >"$long/melon.txt"
printf '\n%s\n\n' "$long/melon.txt" >"$U/list"
out=$("$IINDEX" -d "$U/LONG" -f "$U/list" 2>&1)
assert_contains "$("$ISEARCH" -d "$U/LONG" melon </dev/null 2>&1)" "1 document(s) matched" "Iindex -f with a long name"
assert_contains "$(echo "$out" | grep -c "too large")." "0." "Iindex -f with empty lines"

# What an interrupted run had left was indexed by the next one.
printf '#\n' >"$U/DB.iq1"; printf '#\n' >"$U/DB.iq2"
echo "<html><head><title>One kiwi</title></head><body>fruit</body></html>" >"$U/docs/kiwi.html"
out=$("$IINDEX" -d "$U/DB" -a -t HTML "$U/docs/kiwi.html" 2>&1)
assert_contains "$(found fruit) $(echo "$out" | grep -c Skipping)." "4 0." "Iindex -a after an interrupted run"

# Isearch -V is supported and should print a banner and exit 0.
# We assert the actual runtime contract here rather than pinning a stale
# historical quirk that has since been corrected in the CLI.
out=$("$ISEARCH" -d "$HTML_DB" -V 2>&1)
status=$?
assert_exit_zero "$status" "Isearch -V (prints version banner and exits 0)"
assert_contains "$out" "Isearch v2.01.00" "Isearch -V output includes the version banner"

section "Isearch: querying the Markdown and SGML indexes"

out=$("$ISEARCH" -d "$MD_DB" -t -q tutorial 2>&1)
assert_contains "$out" "Tutorial.md" "Isearch: Markdown doctype search finds expected doc"

out=$("$ISEARCH" -d "$SGML_DB" -t -q isearch 2>&1)
assert_contains "$out" "Isearch.sgml" "Isearch: SGML doctype search finds expected doc"

# ---------------------------------------------------------------------------
# Iget: fetch full records and specific element sets
# ---------------------------------------------------------------------------

section "Iget: fetching records"

out=$("$ISEARCH" -d "$HTML_DB" -t -q tutorial 2>&1)
DOC_KEY=$(printf '%s\n' "$out" | awk -F'|' '{gsub(/ /,"",$3); print $3; exit}')

if [ -n "$DOC_KEY" ]; then
  out=$("$IGET" -d "$HTML_DB" -id "$DOC_KEY" -p F -f TEXT 2>&1)
  assert_contains "$out" "ISEARCH TUTORIAL" "Iget -id -p F -f TEXT (full-record fetch)"

  out=$("$IGET" -d "$HTML_DB" -id "$DOC_KEY" -p B -f TEXT 2>&1)
  assert_exit_zero "$?" "Iget -id -p B (brief element set fetch)"

  out=$("$IGET" -d "$HTML_DB" -id "nosuchkey,$DOC_KEY" -p F -f TEXT 2>&1)
  assert_contains "$out" "Record nosuchkey not found" "Iget: an unknown key is reported"
  assert_contains "$out" "ISEARCH TUTORIAL" "Iget: the keys after an unknown one are still fetched"
else
  fail "Iget: could not determine a document key from Isearch output to fetch"
fi

# ---------------------------------------------------------------------------
# Iutil: database introspection and maintenance
# ---------------------------------------------------------------------------

section "Iutil: database introspection"

out=$("$IUTIL" -d "$HTML_DB" -vi 2>&1)
assert_contains "$out" "Total number of documents: 4" "Iutil -vi (summary info)"

out=$("$IUTIL" -d "$HTML_DB" -vf 2>&1)
assert_contains "$out" "TITLE" "Iutil -vf (field list)"

out=$("$IUTIL" -d "$HTML_DB" -v 2>&1)
assert_contains "$out" "IsearchTutorial.html" "Iutil -v (document list)"

out=$("$IUTIL" -d "$HTML_DB" -state 2>&1)
assert_contains "$out" "ready" "Iutil -state (database state)"

out=$("$IUTIL" -d "$HTML_DB" -urn 2>&1)
assert_exit_zero "$?" "Iutil -urn (generate URN table)"

if [ -n "$DOC_KEY" ]; then
  out=$("$IUTIL" -d "$HTML_DB" -del "$DOC_KEY" 2>&1)
  assert_contains "$out" "1 document(s) marked as deleted" "Iutil -del (mark document deleted)"

  out=$("$IUTIL" -d "$HTML_DB" -undel "$DOC_KEY" 2>&1)
  assert_contains "$out" "Deletion mark removed for 1 document(s)" "Iutil -undel (unmark document deleted)"
fi

out=$("$IUTIL" -d "$HTML_DB" -c 2>&1)
assert_exit_zero "$?" "Iutil -c (cleanup database)"

out=$("$IUTIL" -d "$HTML_DB" -optimize 2>&1)
assert_exit_zero "$?" "Iutil -optimize (optimize indexes)"

out=$("$IUTIL" -d "$HTML_DB" -V 2>&1)
assert_contains "$out" "Iutil v2.01.00" "Iutil -V (version string)"

# Non-destructive -gt / -gt0 round trip against a disposable copy of the DB,
# so we don't perturb the doctype used by the rest of the suite.
GT_DB="$DB_DIR/HTMLgttest"
"$IINDEX" -d "$GT_DB" -t HTML "$TESTDOCS_DIR"/html/QuickStart.html >/dev/null 2>&1
out=$("$IUTIL" -d "$GT_DB" -gt HTML 2>&1)
assert_exit_zero "$?" "Iutil -gt (set global document type)"
out=$("$IUTIL" -d "$GT_DB" -gt0 2>&1)
assert_exit_zero "$?" "Iutil -gt0 (clear global document type)"

# ---------------------------------------------------------------------------
# Rebuilding and erasing a database, with each kind of document table
# ---------------------------------------------------------------------------

section "Iindex/Iutil: rebuilding a database"

for kind in sqlite flat; do
  RB_DIR="$WORK_DIR/rebuild-$kind"
  mkdir -p "$RB_DIR"
  echo "alphaword" > "$RB_DIR/a.txt"
  echo "betaword" > "$RB_DIR/b.txt"
  (
    cd "$RB_DIR" || exit 1
    export ISEARCH_MDT="$kind"
    "$IINDEX" -d T a.txt >/dev/null 2>&1
    "$IINDEX" -d T b.txt >/dev/null 2>&1
    "$IUTIL" -d T -vi > vi.out 2>&1
    "$IUTIL" -d T -v > v.out 2>&1
    # "*" matches the database's own files too; they must be skipped.
    "$IINDEX" -d T -a ./*.txt T.* > star.out 2>&1
    echo "alphaword = first" > words
    "$IINDEX" -d T -syn words a.txt >/dev/null 2>&1
    "$IUTIL" -d T -erase >/dev/null 2>&1
    find . -name 'T.*' | sort > left.out
  )
  assert_contains "$(cat "$RB_DIR/vi.out")" "Total number of documents: 1" \
    "Iindex over an existing database drops its old documents ($kind)"
  if grep -q "a.txt" "$RB_DIR/v.out"; then
    fail "Iindex over an existing database still lists an old file ($kind)"
  else
    pass "Iindex over an existing database lists only new files ($kind)"
  fi
  if grep -q "Parsing.*/T\." "$RB_DIR/star.out"; then
    fail "Iindex indexed its own database files ($kind)"
  else
    pass "Iindex skips its own database files ($kind)"
  fi
  if [ -s "$RB_DIR/left.out" ]; then
    fail "Iutil -erase left files behind ($kind): $(tr '\n' ' ' < "$RB_DIR/left.out")"
  else
    pass "Iutil -erase leaves no files behind ($kind)"
  fi
done

# ---------------------------------------------------------------------------
# Index parts: merging and collapsing them
# ---------------------------------------------------------------------------

section "Iindex/Iutil: index parts"

# hits DB QUERY: the number of matches, or nothing if the search fails.
hits() {
  "$ISEARCH" -d "$1" -q -json "$2" 2>&1 | grep -ao '"total_matches":[0-9]*' | cut -d: -f2
}

PARTS_DIR="$WORK_DIR/parts"
mkdir -p "$PARTS_DIR"
for w in one two three four; do
  echo "common word$w" > "$PARTS_DIR/$w.txt"
done
printf '!!! ???\n' > "$PARTS_DIR/nothing.txt"
for n in 2 3 4; do
  D="$PARTS_DIR/c$n"
  set -- one two three four
  "$IINDEX" -d "$D" "$PARTS_DIR/$1.txt" >/dev/null 2>&1
  for i in $(seq 2 "$n"); do
    shift
    "$IINDEX" -d "$D" -a "$PARTS_DIR/$1.txt" >/dev/null 2>&1
  done
  out=$("$IUTIL" -d "$D" -collapse 2>&1)
  assert_exit_zero "$?" "Iutil -collapse with $n parts"
  assert_contains "$(hits "$D" common) $(hits "$D" wordone) $(hits "$D" "word$1")" \
    "$n 1 1" "Isearch: finds everything after collapsing $n parts"
  "$IINDEX" -d "$D" -a "$PARTS_DIR/one.txt" >/dev/null 2>&1
  "$IUTIL" -d "$D" -optimize >/dev/null 2>&1
  assert_contains "$(hits "$D" common) $(hits "$D" wordone) $(hits "$D" "word$1")" \
    "$((n + 1)) 2 1" "Isearch: finds everything after adding a file and merging"
done
out=$("$IINDEX" -d "$PARTS_DIR/m1" -merge "$PARTS_DIR/one.txt" 2>&1)
assert_exit_zero "$?" "Iindex -merge with one part"
assert_contains "$(hits "$PARTS_DIR/m1" common)" "1" "Isearch: finds the document after that"
out=$("$IINDEX" -d "$PARTS_DIR/m0" -merge "$PARTS_DIR/nothing.txt" 2>&1)
assert_exit_zero "$?" "Iindex -merge without a single word"
yes "filler words here" | head -n 400000 > "$PARTS_DIR/big.txt"
awk '{ print (NR % 40000 == 0) ? "filler words here.\f" : $0 ". " NR }' "$PARTS_DIR/big.txt" > "$PARTS_DIR/big2.txt"
"$IINDEX" -d "$PARTS_DIR/many" -m 1 -s "$(printf '\f')" "$PARTS_DIR/big2.txt" >/dev/null 2>&1
"$IINDEX" -d "$PARTS_DIR/merged" -m 1 -merge -s "$(printf '\f')" "$PARTS_DIR/big2.txt" >/dev/null 2>&1
if [ -f "$PARTS_DIR/many.inx.2" ] && [ ! -f "$PARTS_DIR/merged.inx.1" ] &&
   [ "$(hits "$PARTS_DIR/many" filler)" -gt 2 ] &&
   [ "$(hits "$PARTS_DIR/many" filler)" = "$(hits "$PARTS_DIR/merged" filler)" ] &&
   [ "$(hits "$PARTS_DIR/merged" 123456)" = "1" ]; then
  pass "Isearch: the same matches with many parts and merged"
else
  fail "Isearch: the same matches with many parts and merged"
fi

# A merge gives the index that a single load would have given.
"$IINDEX" -d "$PARTS_DIR/single" -m 100 -s "$(printf '\f')" "$PARTS_DIR/big2.txt" >/dev/null 2>&1
if cmp -s "$PARTS_DIR/single.inx" "$PARTS_DIR/merged.inx"; then
  pass "Iindex -merge: the same index as from a single load"
else
  fail "Iindex -merge: the same index as from a single load"
fi

# Removing a document from an index in several parts.
doc_key() { "$IUTIL" -d "$1" -v 2>&1 | grep -a "$2" | sed 's/^[^[]*\[\([^]]*\)\].*/\1/' | sed -n "${3:-1}p"; }
mkdir -p "$PARTS_DIR/del"
echo "wordone is common" > "$PARTS_DIR/del/one.txt"
echo "a common example with wordtwo in it" > "$PARTS_DIR/del/two.txt"
echo "here wordthree and common" > "$PARTS_DIR/del/three.txt"
for n in one two three; do
  D="$PARTS_DIR/del$n"
  "$IINDEX" -d "$D" "$PARTS_DIR/del/one.txt" >/dev/null 2>&1
  "$IINDEX" -d "$D" -a "$PARTS_DIR/del/two.txt" >/dev/null 2>&1
  "$IINDEX" -d "$D" -a "$PARTS_DIR/del/three.txt" >/dev/null 2>&1
  "$IUTIL" -d "$D" -del "$(doc_key "$D" "$n.txt")" >/dev/null 2>&1
  "$IUTIL" -d "$D" -c >/dev/null 2>&1
  out="$(hits "$D" common)"
  for w in one two three; do
    [ "$w" = "$n" ] || out="$out $(hits "$D" "word$w")"
  done
  assert_contains "$out $(hits "$D" "word$n")" "2 1 1 0" "Iutil -c: removes only $n.txt from an index in 3 parts"
done

# After this, both files start at the same global position.
printf 'fox red one#fox two red' > "$PARTS_DIR/s1.txt"
printf 'one red fox and two red#the red cat' > "$PARTS_DIR/s2.txt"
D="$PARTS_DIR/start"
"$IINDEX" -d "$D" -s '#' "$PARTS_DIR/s1.txt" "$PARTS_DIR/s2.txt" >/dev/null 2>&1
"$IUTIL" -d "$D" -del "$(doc_key "$D" s2.txt)" >/dev/null 2>&1
"$IUTIL" -d "$D" -c >/dev/null 2>&1
out="$(hits "$D" cat) $(hits "$D" '"red cat"') $(hits "$D" '"the red cat"') $(hits "$D" red) $(hits "$D" '"fox two red"')"
assert_contains "$out" "1 1 1 3 1" "Iutil -c: two files with the same start position are kept apart"

# Phrases of the last words of a file, and of the first ones.
awk -v dir="$PARTS_DIR" 'BEGIN { split("red car dog sky", w, " "); x = 7
  for (f = 1; f <= 60; f++) {
    x = (x * 1103 + 12345) % 65536; n = 1 + int(x / 64) % 9; s = f % 5 ? "" : "the "
    for (i = 1; i <= n; i++) { x = (x * 1103 + 12345) % 65536; s = s (i > 1 ? " " : "") w[1 + int(x / 256) % 4] }
    printf "%s%s", s, (f % 3 ? "\n" : "") > (dir "/ph" f ".txt") } }'
"$IINDEX" -d "$PARTS_DIR/ph" "$PARTS_DIR"/ph*.txt >/dev/null 2>&1
wrong=""
for a in red car dog sky the; do
  for b in red car dog sky; do
    right=$(grep -lwF "$a $b" "$PARTS_DIR"/ph*.txt | wc -l)
    [ "$(hits "$PARTS_DIR/ph" "\"$a $b\"")" = "$right" ] || wrong="$wrong '$a $b'"
  done
done
if [ -z "$wrong" ]; then
  pass "Isearch: phrases are found up to the end of a file"
else
  fail "Isearch: phrases are found up to the end of a file (wrong:$wrong)"
fi

# A slash in a phrase is not a field.
echo 'The read/write memory, and/or a disk.' > "$PARTS_DIR/slash.txt"
"$IINDEX" -d "$PARTS_DIR/slash" "$PARTS_DIR/slash.txt" >/dev/null 2>&1
out=$("$ISEARCH" -d "$PARTS_DIR/slash" -q '"and/or"' 2>&1 </dev/null)
if [ "$(hits "$PARTS_DIR/slash" '"read/write memory"')" = 1 ] && ! echo "$out" | grep -aq "not present"; then
  pass "Isearch: a slash in a quoted phrase is part of the phrase"
else
  fail "Isearch: a slash in a quoted phrase is part of the phrase"
fi

# The end of a word is not a word.
echo 'An information service has layout and planning.' > "$PARTS_DIR/ends.txt"
"$IINDEX" -d "$PARTS_DIR/ends" "$PARTS_DIR/ends.txt" >/dev/null 2>&1
out="$(hits "$PARTS_DIR/ends" '"on service"') $(hits "$PARTS_DIR/ends" '"out and planning"')"
assert_contains "$out $(hits "$PARTS_DIR/ends" '"an information service"')" "0 0 1" \
  "Isearch: a phrase does not begin in the middle of a word"

# USMARC: the first word of a subfield, fields of several subfields, a record
# that is cut off, and records with more words than there is room for.
python3 - "$PARTS_DIR" <<'EOF'
import sys
def record(entries, data):
    base = 25 + 12 * len(entries)
    return (b'%05dnam  22%05d a 4500' % (base + len(data) + 1, base)
            + b''.join(b'%s%04d%05d' % e for e in entries) + b'\x1e' + data + b'\x1d')
title = b'14\x1faThe birds :\x1fbhouse and garden /\x1fcJane.\x1e'
author = b'1 \x1faDoe, Jane\x1e'
book = record([(b'100', len(author), 0), (b'245', len(title), len(author))], author + title)
open(sys.argv[1] + '/book.mrc', 'wb').write(book + book[:-8])
many = b'10\x1fa' + b' '.join(b'w%d' % i for i in range(1700)) + b' lastword\x1e'
fields = [(b'%d' % (500 + i), len(many), 0) for i in range(60)]
open(sys.argv[1] + '/many.mrc', 'wb').write(
    b''.join(record(fields, many.replace(b'lastword', b'lastwor%d' % i)) for i in range(8)))
EOF
for engine in isearch fts5; do
  "$IINDEX" -d "$PARTS_DIR/book" -engine $engine -t USMARC "$PARTS_DIR/book.mrc" >/dev/null 2>&1
  out=""
  for word in house bhouse title/garden author/doe '"the birds"' '"he birds"'; do
    out="$out $(hits "$PARTS_DIR/book" "$word")"
  done
  assert_contains "$out" " 2 0 2 2 2 0" "USMARC: words of all subfields ($engine)"
done
"$IINDEX" -d "$PARTS_DIR/many" -t USMARC -m 1 "$PARTS_DIR/many.mrc" >/dev/null 2>&1
assert_contains "$(hits "$PARTS_DIR/many" lastwor0) $(hits "$PARTS_DIR/many" lastwor7)" "1 1" \
  "Iindex: more words than there is room for"

# The same file twice in a row.
echo 'twice whale' > "$PARTS_DIR/twice.txt"
echo 'after dolphin' > "$PARTS_DIR/after.txt"
for engine in isearch fts5; do
  "$IINDEX" -d "$PARTS_DIR/twice" -engine $engine "$PARTS_DIR/twice.txt" "$PARTS_DIR/twice.txt" \
    "$PARTS_DIR/after.txt" >/dev/null 2>&1
  assert_contains "$(hits "$PARTS_DIR/twice" whale) $(hits "$PARTS_DIR/twice" dolphin)" "2 1" \
    "Iindex: a file named twice in a row ($engine)"
done

# Dashes, curly quotes and the like in UTF-8 are no part of a word.
printf '\xef\xbb\xbfZanzibar \xe2\x80\x9cwalrus\xe2\x80\x9d said l\xe2\x80\x99homme, war\xe2\x80\x94and peace: deep fried\xc2\xa0pork, caf\xc3\xa9\xe2\x80\xa6 (the \xe2\x80\x9cthe storm of war\xe2\x80\x9d)\n' > "$PARTS_DIR/marks.txt"
for engine in isearch fts5; do
  "$IINDEX" -d "$PARTS_DIR/marks" -engine $engine "$PARTS_DIR/marks.txt" >/dev/null 2>&1
  out=""
  for word in zanzibar walrus homme war peace fried pork 'caf\xc3\xa9' '\xe2\x80\x9cwalrus\xe2\x80\x9d' '"the storm"' 'hom*' caf; do
    out="$out$(hits "$PARTS_DIR/marks" "$(printf "$word")")"
  done
  assert_contains "$out." "111111111110." "words next to dashes and curly quotes ($engine)"
done
# A database from before that could not be in the same order: it stays as it is.
"$IINDEX" -d "$PARTS_DIR/marks" "$PARTS_DIR/marks.txt" >/dev/null 2>&1
assert_contains "$(tr -d '\n ' < "$PARTS_DIR/marks.dbi")" "+BlankMarks+1" "a new database says how its words were separated"

# Elements without an end, and names that begin alike.
printf '<doc><au>Melville <aux>helper</aux> Herman</au><br/><br/><b>bold</body><x>1</doc>' > "$PARTS_DIR/tags.sgml"
out=$("$IINDEX" -d "$PARTS_DIR/tags" -t SGMLNORM "$PARTS_DIR/tags.sgml" 2>&1)
assert_contains "$out" "2 tags without an end are no fields, the first one <b> at byte 58" "SGMLNORM: one message for all tags without an end"
assert_contains "$(hits "$PARTS_DIR/tags" au/herman)$(hits "$PARTS_DIR/tags" aux/helper)." "11." "SGMLNORM: <au> does not end at </aux>"

# Thousands of titles in one document.
python3 -c 'print("<doc>" + "".join("<title>Title %d of many</title>\n" % n for n in range(20000)) + "</doc>")' > "$PARTS_DIR/titles.sgml"
"$IINDEX" -d "$PARTS_DIR/titles" -t SGMLNORM "$PARTS_DIR/titles.sgml" >/dev/null 2>&1
out=$(timeout 20 "$ISEARCH" -d "$PARTS_DIR/titles" -t 19999 2>/dev/null)
assert_contains "$out" "Title 1 of many" "the brief record has the first titles"
assert_contains "$((${#out} < 1500))." "1." "the brief record is not longer than that"

# Tables that begin with other lines, and lists inside a JSON file.
printf -- '----\n| *Title* | *Date*\n|:---|:---\n"A "Hole" of it",10,2020\n"Two, three",11,2021\n' > "$PARTS_DIR/odd.csv"
out=$("$IINDEX" -d "$PARTS_DIR/odd" -t CSV "$PARTS_DIR/odd.csv" 2>&1)
assert_contains "$out" "the first line has the name of one column, but there is a row with 3" "CSV: says that the first line has no names"
for engine in isearch fts5; do
  "$IINDEX" -d "$PARTS_DIR/odd" -engine $engine -t CSV -o skip=3 -o columns=TITLE,ID,YEAR "$PARTS_DIR/odd.csv" >/dev/null 2>&1
  out=$("$ISEARCH" -d "$PARTS_DIR/odd" -t -p TITLE,YEAR title/hole 2>/dev/null)
  assert_contains "$out" 'A "Hole" of it | 2020' "CSV: -o skip= and columns= ($engine)"
  assert_contains "$(hits "$PARTS_DIR/odd" year/2021)." "1." "CSV: every row is a record then ($engine)"
done
# Without options, Iindex leaves out such lines and says what to do about the names.
{ printf -- '----\n| *Title* | *Date*\n|:---|:---\n'
  for n in 1 2 3 4 5 6 7; do echo "\"Report $n\",http://example.org/$n,202$n"; done; } > "$PARTS_DIR/odd2.csv"
for engine in isearch fts5; do
  out=$("$IINDEX" -d "$PARTS_DIR/odd2" -engine $engine -t CSV "$PARTS_DIR/odd2.csv" 2>&1)
  assert_contains "$out" "the first 3 lines are no part of the table" "CSV: lines before the table ($engine)"
  assert_contains "$out" "-o columns=NAME" "CSV: a table without names ($engine)"
  out="$(hits "$PARTS_DIR/odd2" column3/2021) $(hits "$PARTS_DIR/odd2" report) $(hits "$PARTS_DIR/odd2" title)"
  assert_contains "$out." "1 7 0." "CSV: its rows are records ($engine)"
done
python3 -c 'import json; print(json.dumps({"about": "x", "short": [1, 2], "big cats": [{"name": "cat%d" % n} for n in range(12)]}))' > "$PARTS_DIR/cats.json"
out=$("$IINDEX" -d "$PARTS_DIR/cats" -t JSON "$PARTS_DIR/cats.json" 2>&1)
assert_contains "$out" 'With -o "records=big cats", each of the 12 parts' "JSON: says how to make a document of each part"
out=$("$IINDEX" -d "$PARTS_DIR/cats" -t JSON -o "records=big cats" "$PARTS_DIR/cats.json" 2>&1)
assert_contains "$("$IUTIL" -d "$PARTS_DIR/cats" -v 2>/dev/null | grep -c "cats.json")." "12." "JSON: -o records= with a name of two words"

# Tables and JSON.
for engine in isearch fts5; do
  "$IINDEX" -d "$PARTS_DIR/lakes" -engine $engine -t CSV data/CSV/lakes.csv >/dev/null 2>&1
  "$IINDEX" -d "$PARTS_DIR/books" -engine $engine -t JSON -o records=books data/JSON/books.json >/dev/null 2>&1
  "$IINDEX" -d "$PARTS_DIR/events" -engine $engine -t JSONL data/JSON/events.jsonl >/dev/null 2>&1
  out=""
  for word in shared_with/germany name/germany '"the rhine flows"' depth/152 depth lac; do
    out="$out $(hits "$PARTS_DIR/lakes" "$word")"
  done
  assert_contains "$out" " 1 0 1 1 0 4" "CSV: rows and columns ($engine)"
  out=""
  for word in author.name/spyri author/hirzel title/hirzel tags/novel author count; do
    out="$out $(hits "$PARTS_DIR/books" "$word")"
  done
  assert_contains "$out" " 1 1 0 3 0 0" "JSON: a list inside a file, and nested names ($engine)"
  out="$(hits "$PARTS_DIR/events" level/error) $(hits "$PARTS_DIR/events" '"backup of mail"')"
  assert_contains "$out $(hits "$PARTS_DIR/events" host/beta) " "2 " "JSONL: lines ($engine)"
  out=$("$ISEARCH" -d "$PARTS_DIR/lakes" -q -p S rhine 2>&1)
  assert_contains "$out" 'NOTES: Called the "Swabian Sea";' "CSV: -p S shows the values with their names ($engine)"
done
out=$("$ISEARCH" -d "$PARTS_DIR/lakes" -q -p AREA,DEPTH rhine 2>&1)
assert_contains "$out" "536 | 251" "Isearch: -p with several fields"
out="$(hits "$PARTS_DIR/books" heloise) $(hits "$PARTS_DIR/books" 'title/héloïse')"
assert_contains "$out $(hits "$PARTS_DIR/books" durrenmatt)" "1 1 1" "JSON: letters written as codes (fts5)"
out=$("$ISEARCH" -d "$PARTS_DIR/books" -q durrenmatt 2>&1)
assert_contains "$out" "Der Richter und sein Henker" "JSON: the title is the brief record"

# Numbers and dates in tables, JSON, BibTeX and XML.
printf '%s\n' 'Item;Price;Sold' 'chair;1.234,50;22.12.2025' 'table;80 EUR;3 mars 2024' 'lamp;n/a;2024-07-01' > "$PARTS_DIR/shop.csv"
printf '%s\n' 'Item;Price;Sold' 'mirror;99,90;2023' > "$PARTS_DIR/shop2.csv"
printf '%s\n' 'item,sold,cm' 'cup,soon,?' 'pen,03/04/2025,"3,5"' > "$PARTS_DIR/slash.csv"
printf '%s\n' '<r><price cur="7">1,200</price><price>30</price><sold>2024-05-01</sold></r>' > "$PARTS_DIR/shop.xml"
for engine in isearch fts5; do
  DB="$PARTS_DIR/shop"
  out=$("$IINDEX" -d "$DB" -engine $engine -t CSV -o numbers=price -o dates=Sold -o decimal=comma "$PARTS_DIR/shop.csv" 2>&1)
  assert_contains "$out" '1 of 3 values of PRICE are no numbers, such as "n/a"' "CSV: says which values are no numbers ($engine)"
  out="$(hits "$DB" 'price/>1000') $(hits "$DB" price/80) $(hits "$DB" price/0) $(hits "$DB" 'sold/2024') $(hits "$DB" 'sold/>=2024-07') $(hits "$DB" n/a)"
  assert_contains "$out." "1 1 0 2 2 0." "CSV: fields with numbers and dates ($engine)"
  out=$("$ISEARCH" -d "$DB" -q -infix 'price/<100 and sold/2024' 2>&1; "$ISEARCH" -d "$DB" -q -p PRICE chair 2>&1)
  assert_contains "$out" "table" "CSV: a number and a date in one query ($engine)"
  assert_contains "$out" "1.234,50" "CSV: -p shows a number as it is in the file ($engine)"
  "$IINDEX" -d "$DB" -a -t CSV "$PARTS_DIR/shop2.csv" >/dev/null 2>&1
  out="$(hits "$DB" 'price/80..100') $(hits "$DB" 'sold/<2024') $(hits "$DB" 'price/>1000')"
  assert_contains "$out." "2 1 1." "CSV: numbers and dates after Iindex -a without the options ($engine)"
  "$IINDEX" -d "$PARTS_DIR/wlakes" -engine $engine -t CSV data/CSV/lakes.csv >/dev/null 2>&1
  out=$("$IINDEX" -d "$PARTS_DIR/wlakes" -a -t CSV -o numbers=AREA data/CSV/lakes.csv 2>&1)
  assert_contains "$out" "AREA is not searched for numbers in this database" "CSV: a field with words stays one ($engine)"
  assert_contains "$(hits "$PARTS_DIR/wlakes" area/536)." "2." "CSV: its words are still found ($engine)"
  out=$("$IINDEX" -d "$PARTS_DIR/slash" -engine $engine -t CSV -o dates=sold -o numbers=cost,cm "$PARTS_DIR/slash.csv" 2>&1)
  assert_contains "$out" "Use -o dateorder=dmy or mdy" "CSV: does not guess what 03/04/2025 is ($engine)"
  assert_contains "$out" "use -o decimal=comma" "CSV: asks about the comma in 3,5 ($engine)"
  assert_contains "$out" "no document has a field COST" "CSV: says that there is no such field ($engine)"
  "$IINDEX" -d "$PARTS_DIR/slash" -engine $engine -t CSV -o dates=sold -o dateorder=dmy "$PARTS_DIR/slash.csv" >/dev/null 2>&1
  assert_contains "$(hits "$PARTS_DIR/slash" sold/2025-04-03)." "1." "CSV: -o dateorder ($engine)"
  "$IINDEX" -d "$PARTS_DIR/mixed" -engine $engine -t CSV -o numbers=price "$PARTS_DIR/shop2.csv" >/dev/null 2>&1
  echo '{"price": "cheap"}' > "$PARTS_DIR/cheap.json"
  out=$("$IINDEX" -d "$PARTS_DIR/mixed" -a -t JSON "$PARTS_DIR/cheap.json" 2>&1)
  assert_contains "$out" 'are no numbers, such as "cheap"' "JSON: says so too in a database of tables ($engine)"
  "$IINDEX" -d "$PARTS_DIR/nbooks" -engine $engine -t JSON -o records=books -o numbers=year data/JSON/books.json >/dev/null 2>&1
  "$IINDEX" -d "$PARTS_DIR/nevents" -engine $engine -t JSONL -o dates=time data/JSON/events.jsonl >/dev/null 2>&1
  "$IINDEX" -d "$PARTS_DIR/nbib" -engine $engine -t BIBTEX -o numbers=year data/BIBTEX/lighthouses.bib >/dev/null 2>&1
  "$IINDEX" -d "$PARTS_DIR/nxml" -engine $engine -t XMLNORM -o numbers=price,price@cur -o dates=sold "$PARTS_DIR/shop.xml" >/dev/null 2>&1
  "$IINDEX" -d "$PARTS_DIR/ndocx" -engine $engine -t DOCX -o dates=date data/DOCX/harbour-report.docx >/dev/null 2>&1
  out="$(hits "$PARTS_DIR/nbooks" 'year/>=1880') $(hits "$PARTS_DIR/nevents" time/2026-12) $(hits "$PARTS_DIR/nbib" 'year/<=1987')"
  assert_contains "$out." "2 3 1." "JSON, JSONL and BIBTEX: numbers and dates ($engine)"
  out="$(hits "$PARTS_DIR/nxml" price/1200) $(hits "$PARTS_DIR/nxml" 'price/<50') $(hits "$PARTS_DIR/nxml" price@cur/7) $(hits "$PARTS_DIR/nxml" sold/2024-05) $(hits "$PARTS_DIR/ndocx" 'date/2026-12')"
  assert_contains "$out." "1 1 1 1 1." "XMLNORM and DOCX: numbers and dates ($engine)"
done

# Letters written as codes in web pages.
printf '%s\n' '<html><title>The caf&eacute; of &Eacute;t&#xE9;</title><body><a title="gar&ccedil;on">AT&amp;T</a> d&eacute;j&agrave;&nbsp;vu Stra&szlig;e M&#252;ller Donau&shy;dampf &unknown;</body></html>' > "$PARTS_DIR/codes.html"
for type in HTML HTMLTAG SGMLNORM SGMLTAG TAGLIST MARKDOWN; do
  "$IINDEX" -d "$PARTS_DIR/codes" -engine fts5 -t $type "$PARTS_DIR/codes.html" >/dev/null 2>&1
  out=""
  for word in cafe '"the cafe of ete"' garcon '"deja vu"' strasse muller donaudampf eacute nbsp; do
    out="$out$(hits "$PARTS_DIR/codes" "$word")"
  done
  if [ $type = TAGLIST ]; then want="110000000."; else want="111111100."; fi
  assert_contains "$out." "$want" "$type: letters written as codes (fts5)"
done
out=$("$IINDEX" -d "$PARTS_DIR/codes" -t HTML "$PARTS_DIR/codes.html" 2>&1)
assert_contains "$out" "accented letters that are written as codes" "HTML: says that the other engine does not read codes"
out="$(hits "$PARTS_DIR/codes" nbsp)$(hits "$PARTS_DIR/codes" vu)$(hits "$PARTS_DIR/codes" unknown)"
assert_contains "$out." "011." "HTML: the names of codes are no words (isearch)"

# Letters with a stroke.
printf 'Kowalski z \305\201odzi, \305\201\303\263d\305\272. S\303\270ren \303\230rsted, \303\236ingvellir.\n' > "$PARTS_DIR/stroke1.txt"
printf 'Lodz, Soren \330rsted in ISO 8859-1.\n' > "$PARTS_DIR/stroke2.txt"
for engine in isearch fts5; do
  DB="$PARTS_DIR/stroke"
  "$IINDEX" -d "$DB" -engine $engine "$PARTS_DIR/stroke1.txt" "$PARTS_DIR/stroke2.txt" >/dev/null 2>&1
  out=""
  for word in lodz Łódź ŁÓDŹ 'lodz*' 'łodz*' soren søren orsted '"soren orsted"' '"søren ørsted"' thingvellir; do
    out="$out$(hits "$DB" "$word")"
  done
  assert_contains "$out." "22222222221." "Letters with a stroke ($engine)"
  "$IINDEX" -d "$DB" -a "$PARTS_DIR/one.txt" >/dev/null 2>&1
  "$IUTIL" -d "$DB" -optimize >/dev/null 2>&1
  assert_contains "$(hits "$DB" lodz)$(hits "$DB" ørsted)." "22." "Letters with a stroke, in a database with several parts ($engine)"
  "$IINDEX" -d "$DB" -engine $engine -diacritics "$PARTS_DIR/stroke1.txt" >/dev/null 2>&1
  assert_contains "$(hits "$DB" soren)$(hits "$DB" søren)." "01." "Letters with a stroke, with -diacritics ($engine)"
done

# The help lists the document types in alphabetical order.
for program in "$ISEARCH" "$IINDEX"; do
  types=$("$program" 2>&1 </dev/null | sed -n 's/^Document Types Supported://p' | tr -s '\t ' '\n\n' | grep .)
  if [ "$types" = "$(echo "$types" | LC_ALL=C sort -f)" ]; then out=sorted; else out="$types"; fi
  assert_contains "$out $(echo "$types" | grep -c .)" "sorted 38" "$(basename "$program"): document types in alphabetical order"
done

# Generic XML.
printf '%s\n' '<r><alpha>sunflower</alpha><beta>moonlight</beta><title lang="en">Ligh&#116;house<br/>keeper</title></r>' > "$PARTS_DIR/generic.xml"
for engine in isearch fts5; do
  out=$("$IINDEX" -d "$PARTS_DIR/xml" -engine "$engine" -t XMLNORM "$PARTS_DIR/generic.xml" 2>&1)
  if echo "$out" | grep -qi 'warning\|not indexed'; then
    echo "$out"
    out="messages"
  else
    out="quiet"
  fi
  for word in alpha/sunflower beta/moonlight title/lighthouse title/keeper title@lang/en; do
    out="$out $(hits "$PARTS_DIR/xml" "$word")"
  done
  # Only FTS5 reads "&#116;" as a letter.
  want=1; [ "$engine" = isearch ] && want=0
  assert_contains "$out" "quiet 1 1 $want 1 1" "XMLNORM: fields, tags and codes ($engine)"
  out=$("$ISEARCH" -d "$PARTS_DIR/xml" -q -p title sunflower 2>&1)
  assert_contains "$out" 'Lighthouse keeper' "XMLNORM: -p title shows text without tags ($engine)"
  if [ -e "$PARTS_DIR/xml.unpacked" ]; then out="a copy"; else out="no copy"; fi
  assert_contains "$out" "no copy" "XMLNORM: the file is not copied ($engine)"
  out=$("$ISEARCH" -d "$PARTS_DIR/xml" -q -p F sunflower 2>&1)
  assert_contains "$out" 'Ligh&#116;house<br/>keeper' "XMLNORM: full original XML ($engine)"
done
printf '<r>\n<p>harbour<p>\n</r>\n' > "$PARTS_DIR/wrong.xml"
out=$("$IINDEX" -d "$PARTS_DIR/xml" -t XMLNORM "$PARTS_DIR/wrong.xml" "$PARTS_DIR/generic.xml" 2>&1)
assert_contains "$out" "wrong.xml': mismatched tag at line 3" "XMLNORM: says which file has an error"
assert_contains "$(hits "$PARTS_DIR/xml" harbour) $(hits "$PARTS_DIR/xml" sunflower)" "0 1" "XMLNORM: leaves out only that file"

# Common words count in attributes, such as the 3 of Number="3".
printf '%s\n' '<r><part n="3" what="the end">harbour</part></r>' > "$PARTS_DIR/attributes.xml"
printf '%s\n' '<R><PART N="3" WHAT="the end">harbour</PART></R>' > "$PARTS_DIR/attributes.sgml"
for engine in isearch fts5; do
  for type in xml sgml; do
    "$IINDEX" -d "$PARTS_DIR/att" -engine $engine -t ${type}norm "$PARTS_DIR/attributes.$type" >/dev/null 2>&1
    out=""
    for word in part@n/3 part@n/4 part@what/the 'part@what/"the end"' part@what/end 3 the "part@n/3 and harbour" "part@n/4 and harbour" "3 and harbour"; do
      out="$out $("$ISEARCH" -d "$PARTS_DIR/att" -infix -q "$word" 2>/dev/null | sed -n 's/^\([0-9]*\) document.*/\1/p')"
    done
    assert_contains "$out." " 1 0 1 1 1 0 0 1 0 1." "Common words count in the attributes of ${type}norm ($engine)"
  done
done

# Taxonomic Literature.
for engine in isearch fts5; do
  out=$("$IINDEX" -d "$PARTS_DIR/taxon" -engine $engine -t TAXON data/TAXON/volume.xml 2>&1)
  if echo "$out" | grep -qi 'warning\|not indexed\|cannot'; then echo "$out"; out="messages"; else out="quiet"; fi
  for word in @number/3 page@number/2 volume@number/2 @supplemental_volume/no @type/names @type/index_to_names name/department em/flora full_title/flora number/101 number/3 '"high alps"' author; do
    out="$out $(hits "$PARTS_DIR/taxon" "$word")"
  done
  assert_contains "$out." "quiet 4 1 0 4 1 1 1 1 1 1 0 2 1." "TAXON: elements and attributes ($engine)"
  out=$("$ISEARCH" -d "$PARTS_DIR/taxon" -q page@number/2 2>&1)
  assert_contains "$out" "Moosbrugger, Tobias (1799-1861), Swiss clergyman" "TAXON: the name is the brief record ($engine)"
  out=$("$ISEARCH" -d "$PARTS_DIR/taxon" -q @type/names 2>&1)
  assert_contains "$out" "Index To Names, volume 3" "TAXON: the brief record of an index ($engine)"
  out=$("$ISEARCH" -d "$PARTS_DIR/taxon" -q -p F page@number/2 2>&1)
  assert_contains "$out" "<Author>
<Name>Moosbrugger" "TAXON: -p F shows the XML of one author ($engine)"
  assert_contains "$(echo "$out" | grep -c Austrian)." "0." "TAXON: and not that of others ($engine)"
done
out=$(python3 doctype/xsd2table.py /dev/stdin <<'EOF'
<x:schema xmlns:x="http://www.w3.org/2001/XMLSchema"><x:element name="Book" type="BookType"/>
<x:complexType name="BookType"><x:sequence><x:element name="Text"><x:complexType mixed="true"><x:choice>
<x:element name="b" type="x:string"/><x:element name="br"><x:complexType/></x:element></x:choice></x:complexType></x:element>
</x:sequence><x:attribute name="lang"/><x:attributeGroup ref="All"/></x:complexType>
<x:attributeGroup name="All"><x:attribute name="id"/></x:attributeGroup></x:schema>
EOF
)
assert_contains "$(echo $out)" '// GROUP "Book", // TEXT "Text", // INLINE "b", // VALUE "", // EMPTY "br", // Attributes "*@id Book@lang" };' "xsd2table.py: the table of a schema"

# Geographic metadata.
for engine in isearch fts5; do
  out=$("$IINDEX" -d "$PARTS_DIR/iso" -engine $engine -t ISO19115 data/ISO19115/harbour.xml 2>&1)
  if echo "$out" | grep -qi 'warning\|not indexed\|cannot'; then echo "$out"; out="messages"; else out="quiet"; fi
  for word in title/harbour title/keywords citation.title/keywords thesaurusname.title/keywords keyword/tides contact.individualname/linden contact.role/originator '@codelistvalue/originator' distance@uom/m datestamp/2026-12-30 characterstring/tides storms gmxcodelists; do
    out="$out $(hits "$PARTS_DIR/iso" "$word")"
  done
  assert_contains "$out." "quiet 1 1 0 1 1 1 0 1 1 1 0 1 0." "ISO19115: elements and attributes ($engine)"
  out=$("$ISEARCH" -d "$PARTS_DIR/iso" -q tides 2>&1)
  assert_contains "$out" "Tide Gauge at Fernhill Harbour, 1985-2026" "ISO19115: the title of the data is the brief record ($engine)"
  out=$("$ISEARCH" -d "$PARTS_DIR/iso" -q -p S tides 2>&1)
  assert_contains "$out" "CONTACT.INDIVIDUALNAME: Ada Linden" "ISO19115: -p S shows the values with their names ($engine)"
  out=$(ls -d "$PARTS_DIR/iso.unpacked" 2>/dev/null)
  assert_contains "($out)" "()" "ISO19115: the files are not copied ($engine)"
done

# Numbers, dates and areas. The second and third document are added later.
# iso_file NAME DATE BEGIN END WEST EAST SOUTH NORTH
iso_file() {
  cat > "$PARTS_DIR/iso-$1.xml" <<EOF
<gmd:MD_Metadata xmlns:gmd="http://www.isotc211.org/2005/gmd" xmlns:gco="http://www.isotc211.org/2005/gco"
 xmlns:gml="http://www.opengis.net/gml/3.2">
<gmd:dateStamp><gco:Date>$2</gco:Date></gmd:dateStamp>
<gmd:identificationInfo><gmd:MD_DataIdentification>
<gmd:citation><gmd:CI_Citation><gmd:title><gco:CharacterString>Gauge $1</gco:CharacterString></gmd:title></gmd:CI_Citation></gmd:citation>
<gmd:extent><gmd:EX_Extent>
<gmd:geographicElement><gmd:EX_GeographicBoundingBox>
<gmd:westBoundLongitude><gco:Decimal>$5</gco:Decimal></gmd:westBoundLongitude>
<gmd:eastBoundLongitude><gco:Decimal>$6</gco:Decimal></gmd:eastBoundLongitude>
<gmd:southBoundLatitude><gco:Decimal>$7</gco:Decimal></gmd:southBoundLatitude>
<gmd:northBoundLatitude><gco:Decimal>$8</gco:Decimal></gmd:northBoundLatitude>
</gmd:EX_GeographicBoundingBox></gmd:geographicElement>
<gmd:temporalElement><gmd:EX_TemporalExtent><gmd:extent><gml:TimePeriod gml:id="t">
<gml:beginPosition>$3</gml:beginPosition><gml:endPosition>$4</gml:endPosition>
</gml:TimePeriod></gmd:extent></gmd:EX_TemporalExtent></gmd:temporalElement>
</gmd:EX_Extent></gmd:extent>
</gmd:MD_DataIdentification></gmd:identificationInfo>
</gmd:MD_Metadata>
EOF
}
iso_file one 2020-05-01 1985 1990-06 170 -170 -20 -10
iso_file two 2020-05-20 1995-03-02T12:00:00Z 2001 -10 30 35 60
iso_file three 2021 2005 2006 0 5.5 45 46
sed 's,</gmd:title>,</gmd:Title>,' "$PARTS_DIR/iso-one.xml" > "$PARTS_DIR/iso-wrong.xml"
for engine in isearch fts5; do
  DB="$PARTS_DIR/values-$engine"
  "$IINDEX" -d "$DB" -engine $engine -t ISO19115 "$PARTS_DIR/iso-one.xml" >/dev/null 2>&1
  # A field with one value was not found, and after -a nothing was.
  assert_contains "$(hits "$DB" datestamp/2020)." "1." "Numbers and dates: one value ($engine)"
  out=$("$IINDEX" -d "$DB" -a -t ISO19115 "$PARTS_DIR/iso-wrong.xml" "$PARTS_DIR/iso-two.xml" "$PARTS_DIR/iso-three.xml" 2>&1)
  assert_contains "$out" "iso-wrong.xml': mismatched tag at line 5" "ISO19115: a file with an error is left out with a message ($engine)"
  out="$(hits "$DB" gauge)"
  for query in datestamp/2020 'datestamp/>=2020-05-20' 'datestamp/<2020-05-20' 'datestamp/>2021' 'datestamp/2020-05-10..' \
      timeperiod/1990..1996 'extent.endposition/<=2001' 'northboundlatitude/<0' eastboundlongitude/5.5 eastboundlongitude/5..30 \
      'rect{50 40 0 10}' 'ex_geographicboundingbox/rect{0,-15,-175,-172}' 'rect{0 -15 175 175}' 'rect{0 -5 -180 180}'; do
    out="$out $(hits "$DB" "$query")"
  done
  assert_contains "$out." "3 2 2 1 0 2 2 2 1 1 2 2 1 1 0." "Numbers, dates and areas ($engine)"
  out=$("$ISEARCH" -d "$DB" -q -infix 'RECT{50 40 0 10} and datestamp/>=2021' 2>&1)
  assert_contains "$out" "Gauge three" "Areas: with \"and\" ($engine)"
  assert_contains "$(echo "$out" | grep -c Gauge)." "1." "Areas: with \"and\", only that one ($engine)"
  out=$("$ISEARCH" -d "$DB" -q datestamp/soon 2>&1)
  assert_contains "$out" 'Field DATESTAMP has dates, and "soon" is none' "Dates: a message if it is none ($engine)"
  out=$("$ISEARCH" -d "$DB" -q 'RECT{40 50 0 10}' 2>&1)
  assert_contains "$out" 'is no area' "Areas: a message if it is none ($engine)"
  if [ $engine = fts5 ]; then
    for query in 'RECT{50 40 0 10} near gauge' 'gauge near datestamp/2021'; do
      out=$("$ISEARCH" -d "$DB" -q -infix "$query" 2>&1)
      assert_contains "$out" 'NEAR is for words' "Isearch -infix '$query': refused"
    done
  fi
  "$IUTIL" -d "$DB" -del "$("$IUTIL" -d "$DB" -v | sed -n 's/.*\[\(.*\)\].*iso-one.*/\1/p')" >/dev/null 2>&1
  out="$(hits "$DB" datestamp/2020) $(hits "$DB" 'rect{0 -15 -175 -172}')"
  "$IUTIL" -d "$DB" -c >/dev/null 2>&1
  for query in datestamp/2020 'rect{0 -15 -175 -172}' eastboundlongitude/5.5 timeperiod/1999 datestamp/2021; do
    out="$out $(hits "$DB" "$query")"
  done
  assert_contains "$out." "1 0 1 0 1 1 1." "Numbers and dates: after Iutil -del and -c ($engine)"
  "$IUTIL" -d "$DB" -gilsindex >/dev/null 2>&1
  out=$(tr -d ' \n' < "$DB.gils")
  assert_contains "$out" '<fieldname="EASTBOUNDLONGITUDE"type="NUM"><maximum>30.00</maximum><minimum>5.50</minimum></field>' "Iutil -gilsindex: the values of a field ($engine)"
  assert_contains "$out" '<yearfreq="1">2001</year><yearfreq="1">2005</year>' "Iutil -gilsindex: the years ($engine)"
done

# Bibliographies.
for engine in isearch fts5; do
  out=$("$IINDEX" -d "$PARTS_DIR/bib" -engine $engine -t BIBTEX data/BIBTEX/lighthouses.bib 2>&1)
  coded=$(echo "$out" | grep -c "written as codes")
  if echo "$out" | grep -v "written as codes" | grep -q -i "cannot\|failed\|warning"; then echo "$out"; out="messages"; else out="quiet"; fi
  if [ $engine = isearch ]; then expected=1; else expected=0; fi
  assert_contains "$coded." "$expected." "BIBTEX: a warning about letters written in TeX only from the engine that cannot read them ($engine)"
  for word in title/storm author/anne booktitle/fog title/fog year/1987 entrytype/book citekey/example2001 found trial "title/lamp" journal/jl author; do
    out="$out $(hits "$PARTS_DIR/bib" "$word")"
  done
  assert_contains "$out." "quiet 1 1 1 0 1 1 1 0 1 1 1 0." "BIBTEX: entries and fields ($engine)"
  assert_contains "$(ls -d "$PARTS_DIR"/bib.unpacked 2>&1)" "No such file" "BIBTEX: makes no copy of the text ($engine)"
  out=$("$ISEARCH" -d "$PARTS_DIR/bib" -q storm 2>&1)
  assert_contains "$out" "Three Keepers and One Storm" "BIBTEX: the title is the brief record ($engine)"
  out=$("$ISEARCH" -d "$PARTS_DIR/bib" -q -p F storm 2>&1)
  assert_contains "$out" "Sample, {\\'E}mile},"  "BIBTEX: -p F shows the entry as it is in the file ($engine)"
done
# The FTS5 database is the last one.
out="$(hits "$PARTS_DIR/bib" author/Émile) $(hits "$PARTS_DIR/bib" emile) $(hits "$PARTS_DIR/bib" '"old bertha"')"
assert_contains "$out." "2 2 1." "BIBTEX: letters written in TeX (fts5)"

# US patents: a grant, a list of genes, an application, and a design of 2002.
for engine in isearch fts5; do
  DB="$PARTS_DIR/patents-$engine"
  out=$("$IINDEX" -d "$DB" -engine $engine -t USPTO data/USPTO/patents.xml 2>&1)
  if echo "$out" | grep -v "written as codes" | grep -q -i "cannot\|failed\|not indexed"; then echo "$out"; out="messages"; else out="quiet"; fi
  for word in ttl/lid in/rosa aanm/cups ic/portland is/or icn/us an/fernhill ref/9800002 oref/rowan clms/water \
      spec/water abst/spoon kd/a1 cpc/f25d isd/2026 'isd/<2003' apd/20240301.. acgtacgt handle or; do
    out="$out $(hits "$DB" "$word")"
  done
  assert_contains "$out." "quiet 1 1 1 1 2 1 1 1 1 1 0 1 1 0 2 1 1 0 2 0." "USPTO: patents and fields ($engine)"
  assert_contains "$(ls -d "$DB.unpacked" 2>&1)" "No such file" "USPTO: makes no copy of the text ($engine)"
  out=$("$ISEARCH" -d "$DB" -q ttl/lid 2>&1)
  assert_contains "$out" "(9,900,001) Cup with a lid of H2O gel" "USPTO: the number and the title are the brief record ($engine)"
  out=$("$ISEARCH" -d "$DB" -q -p F ttl/lid 2>&1)
  assert_contains "$out" "Inventors: Ada M. Linden (Fernhill, GB); Rosa García (Portland, OR)" "USPTO: -p F shows a page ($engine)"
  assert_contains "$out" "2 | H2O gel | 3.5" "USPTO: tables in it ($engine)"
  out=$("$ISEARCH" -d "$DB" -q -p F -f HTML ttl/lid 2>&1)
  assert_contains "$out" "<td>H<sub>2</sub>O gel</td>" "USPTO: and in HTML ($engine)"
done
# The FTS5 database is the last one.
out=""
for word in pn/9900001 pn/d990004 'in/"garcia rosa"' h2o co2 thermometer cpc/a47g 'cpc/"a47g 19/2288"' 'icl/"a47g 19/22"' 'ccl/"446/267"' α; do
  out="$out $(hits "$DB" "$word")"
done
assert_contains "$out." " 1 1 1 1 1 2 1 1 2 1 1." "USPTO: words with tags in them (fts5)"
# A patent with an error is left out, and not those around it.
sed 's,</abstract>,</abstrakt>,' data/USPTO/patents.xml > "$PARTS_DIR/patents-wrong.xml"
out=$("$IINDEX" -d "$PARTS_DIR/patents-wrong" -t USPTO "$PARTS_DIR/patents-wrong.xml" 2>&1)
assert_contains "$out" "Not indexed: the document at byte 0 of" "USPTO: a message about a patent with an error"
assert_contains "$(hits "$PARTS_DIR/patents-wrong" ttl/handle) $(hits "$PARTS_DIR/patents-wrong" ttl/lid)." "1 0." "USPTO: only that one is left out"

# The Green Book text of 1999 in the same database, and what can be shown of it.
for engine in isearch fts5; do
  DB="$PARTS_DIR/patents-all-$engine"
  "$IINDEX" -d "$DB" -engine $engine -t USPTO data/USPTO/patents1999.txt data/USPTO/patents.xml >/dev/null 2>&1
  out=""
  for word in ttl/teapot ic/osaka isd/1999 ref/9800007 clms/lid; do
    out="$out $(hits "$DB" "$word")"
  done
  assert_contains "$out." " 3 1 2 1 3." "USPTO: patents of 1999 and 2026 together ($engine)"
  show() { "$ISEARCH" -d "$DB" -q -p "$1" -f "$2" ttl/foam 2>&1; }
  assert_contains "$(show B TEXT)" "(5,900,006) Teapot with a layer of CO2 foam" "USPTO: Green Book, brief ($engine)"
  assert_contains "$(show F HTML)" "CO<sub>2</sub>" "USPTO: Green Book, a page ($engine)"
  assert_contains "$(show CLM TEXT)" "2. The teapot as claimed in claim 1, with a lid." "USPTO: -p CLM shows the claims ($engine)"
  out=$(show CLM TEXT)
  case "$out" in *Abstract*|*Osaka*) out="more" ;; *) out="only claims" ;; esac
  assert_contains "$out" "only claims" "USPTO: and nothing else ($engine)"
  assert_contains "$(show CIT TEXT)" "US 9,800,007, Birch, December 1978" "USPTO: -p CIT shows the cited documents ($engine)"
  assert_contains "$(show PN,TI TEXT)" "5900006 | Teapot with a layer of CO2 foam" "USPTO: old names of fields ($engine)"
  assert_contains "$(show SOURCE TEXT)" "TTL  Teapot with a layer of CO.sub.2 foam" "USPTO: -p SOURCE shows the text of the file ($engine)"
done
# The FTS5 database is the last one.
out=""
for word in pn/5900006 pn/d990008 apn/08900006 icn/jp 'ccl/"40/406"' 'ccl/"508/521.5"' co2 α; do
  out="$out $(hits "$DB" "$word")"
done
assert_contains "$out." " 1 1 1 1 2 1 2 2." "USPTO: numbers, countries and classes of 1999 (fts5)"
# CLASSIC is exactly the page of the document type USPAT, for which every file
# is one patent.
mkdir -p "$PARTS_DIR/classic"
awk -v to="$PARTS_DIR/classic/" '/^PATN/ {n++} n {print > (to n ".txt")}' data/USPTO/patents1999.txt
for type in USPAT USPTO; do
  "$IINDEX" -d "$PARTS_DIR/classic/$type" -t $type "$PARTS_DIR"/classic/[12].txt >/dev/null 2>&1
done
for syntax in TEXT HTML; do
  for word in foam ornamental; do
    "$ISEARCH" -d "$PARTS_DIR/classic/USPAT" -q -p F -f $syntax $word 2>/dev/null |
      sed 's/USPAT:$/USPTO:/' > "$PARTS_DIR/classic/old"
    "$ISEARCH" -d "$PARTS_DIR/classic/USPTO" -q -p CLASSIC -f $syntax $word > "$PARTS_DIR/classic/new" 2>/dev/null
    out="$(grep -a -c "Teapot" "$PARTS_DIR/classic/old") $(cmp "$PARTS_DIR/classic/old" "$PARTS_DIR/classic/new" 2>&1)"
    case "$out" in "0 "*) ;; *" ") out="the same" ;; esac
    assert_contains "$out" "the same" "USPTO: CLASSIC is the page of USPAT ($word, $syntax)"
  done
done

# Library records in MARC-8, with the accent before its letter.
python3 - "$PARTS_DIR/marc8.mrc" <<'EOF'
import sys
text = b"10\x1faBiblioth\xe1eque du Mus\xe2eon\x1e"
body = b"245%04d00000\x1e" % len(text) + text + b"\x1d"
base = 24 + 13
open(sys.argv[1], "wb").write(b"%05dnam  22%05d   4500" % (24 + len(body), base) + body)
EOF
"$IINDEX" -d "$PARTS_DIR/marc8" -engine fts5 -t USMARC "$PARTS_DIR/marc8.mrc" >/dev/null 2>&1
out="$(hits "$PARTS_DIR/marc8" bibliotheque) $(hits "$PARTS_DIR/marc8" title/bibliothèque) $(hits "$PARTS_DIR/marc8" museon)"
assert_contains "$out." "1 1 1." "USMARC: letters in MARC-8 (fts5)"

# Codes of subfields between the words, and subfields of a title in any order.
python3 - "$PARTS_DIR/order.mrc" "$PARTS_DIR/order.txt" <<'EOF'
import random, sys
random.seed(5)
words = "river rivera basin basins survey surveys paper papers".split()
records, text = [], []
for _ in range(400):
    parts = [(random.choice("abhipnc"), " ".join(random.choices(words, k=random.randint(1, 3))))
             for _ in range(random.randint(1, 5))]
    text.append(parts)
    field = b"10" + b"".join(b"\x1f" + c.encode() + t.encode() for c, t in parts) + b"\x1e"
    body = b"245%04d00000\x1e" % len(field) + field + b"\x1d"
    records.append(b"%05dnam  22%05d   4500" % (24 + len(body), 24 + 13) + body)
open(sys.argv[1], "wb").write(b"".join(records))
queries = [(p, w) for p in ("", "title/") for w in words] + \
          [(p, a + " " + b) for p in ("", "title/") for a in words[:4] for b in words[4:]]
with open(sys.argv[2], "w") as out:
    for prefix, query in queries:
        named = "abhi" if prefix else "abhipnc"
        n = sum(any(c in named and (" " + query + " ") in (" " + t + " ") for c, t in parts) for parts in text)
        # In FTS5, a phrase without a field goes on in the next subfield.
        across = n if prefix else sum((" " + query + " ") in (" " + " ".join(t for c, t in parts) + " ") for parts in text)
        out.write('%d %d %s"%s"\n' % (n, across, prefix, query))
EOF
for engine in isearch fts5; do
  "$IINDEX" -d "$PARTS_DIR/order" -engine $engine -t USMARC "$PARTS_DIR/order.mrc" >/dev/null 2>&1
  bad=""
  while read -r expected across query; do
    if [ $engine = fts5 ]; then expected=$across; fi
    got=$(hits "$PARTS_DIR/order" "$query")
    [ "$got" = "$expected" ] || bad="$bad $query: $got, not $expected;"
  done < "$PARTS_DIR/order.txt"
  if [ -z "$bad" ]; then pass "USMARC: words and phrases between subfields ($engine)"
  else fail "USMARC: words and phrases between subfields ($engine):$bad"; fi
done


# What went wrong is said.
echo "Downloads are limited to 100 a day." > "$PARTS_DIR/limit.docx"
out=$("$IINDEX" -d "$PARTS_DIR/limit" -t DOCX "$PARTS_DIR/limit.docx" 2>&1)
assert_contains "$out" 'a text that begins with "Downloads are limited' "DOCX: a message in place of a file"
out=$("$IINDEX" -d "$PARTS_DIR/no-such-place/db" "$PARTS_DIR/limit.docx" 2>&1)
assert_contains "$out" "no-such-place does not exist" "Iindex: a directory that is not there"

# Books and Word documents.
for engine in isearch fts5; do
  "$IINDEX" -d "$PARTS_DIR/book" -engine $engine -t EPUB data/EPUB/lighthouse.epub >/dev/null 2>&1
  "$IINDEX" -d "$PARTS_DIR/report" -engine $engine -t DOCX data/DOCX/harbour-report.docx >/dev/null 2>&1
  "$IINDEX" -d "$PARTS_DIR/odt" -engine $engine -t ODT data/ODT/harbour-report.odt >/dev/null 2>&1
  out=""
  for word in lighthouse storm chapter/storm author/example title chapter '"warm socks"'; do
    out="$out $(hits "$PARTS_DIR/book" "$word")"
  done
  assert_contains "$out" " 1 2 1 3 0 0 1" "EPUB: each chapter is a document ($engine)"
  out=""
  for word in '"two cranes"' heading/money herring sardines green keywords; do
    out="$out $(hits "$PARTS_DIR/report" "$word")"
  done
  assert_contains "$out" " 1 1 0 1 1 0" "DOCX: text, headings and notes ($engine)"
  out=""
  for word in '"two cranes"' heading/money herring sardines green keywords/cranes mackerel confidential yellow author/marie '"230 francs"' cost; do
    out="$out $(hits "$PARTS_DIR/odt" "$word")"
  done
  assert_contains "$out." " 1 1 0 1 1 1 0 0 0 0 1 1." "ODT: text, headings, notes and formulas ($engine)"
  # The place of the database may change.
  mkdir -p "$PARTS_DIR/moved"
  rm -rf "$PARTS_DIR/moved"/*
  mv "$PARTS_DIR"/book.* "$PARTS_DIR/moved"
  out=$("$ISEARCH" -d "$PARTS_DIR/moved/book" -q -p B,TEXT mackerel 2>&1)
  assert_contains "$out" "data/EPUB/lighthouse.epub" "EPUB: results have the name of the book ($engine)"
  assert_contains "$out" "The Keepers of the Light: The Storm | # The Storm" "EPUB: a database that was moved ($engine)"
done

# The unpacked text of removed documents, and of those that changed since.
# Deleting one chapter, or a book of two, may not touch the text still in use.
unpacked() { find "$PARTS_DIR/copies.unpacked" -name '*.txt' 2>/dev/null | wc -l; }
# The key of each record whose file name ends with $1.
keys_of() { "$IUTIL" -d "$PARTS_DIR/copies" -v 2>/dev/null | grep "$1\( \*\)*\$" | sed 's/^[^[]*\[\([^]]*\)\].*/\1/'; }
mkdir -p "$PARTS_DIR/originals"
for mdt in flat sqlite; do
  for engine in isearch fts5; do
    what="$engine, $mdt"
    cp data/EPUB/lighthouse.epub "$PARTS_DIR/originals/one.epub"
    cp data/EPUB/lighthouse.epub "$PARTS_DIR/originals/two.epub"
    ISEARCH_MDT=$mdt "$IINDEX" -d "$PARTS_DIR/copies" -engine $engine -t EPUB "$PARTS_DIR"/originals/*.epub >/dev/null 2>&1
    out="$(unpacked)"
    "$IUTIL" -d "$PARTS_DIR/copies" -del $(keys_of one.epub | head -1) >/dev/null 2>&1
    "$IUTIL" -d "$PARTS_DIR/copies" -c >/dev/null 2>&1
    out="$out $(unpacked) $(hits "$PARTS_DIR/copies" author/example)"
    "$IUTIL" -d "$PARTS_DIR/copies" -del $(keys_of one.epub) >/dev/null 2>&1
    out="$out $(unpacked)"
    "$IUTIL" -d "$PARTS_DIR/copies" -c >/dev/null 2>&1
    out="$out $(unpacked) $(hits "$PARTS_DIR/copies" author/example)"
    assert_contains "$out." "2 2 5 2 1 3." "Iutil -c: removes the text that no document uses ($what)"

    out=$("$ISEARCH" -d "$PARTS_DIR/copies" -q author/example 2>&1 | grep -c "Warning")
    assert_contains "$out." "0." "Isearch: no warning if nothing changed ($what)"
    touch -d "+1 hour" "$PARTS_DIR/originals/two.epub"
    out=$("$ISEARCH" -d "$PARTS_DIR/copies" -q author/example 2>&1 >/dev/null | grep -c "two.epub: The file has changed")
    assert_contains "$out." "1." "Isearch: one warning for a book that changed ($what)"
    rm "$PARTS_DIR/originals/two.epub"
    out=$("$ISEARCH" -d "$PARTS_DIR/copies" -json storm 2>/dev/null)
    assert_contains "$out" '"warning":"The file is not there any more' "Isearch -json: a book that is gone ($what)"
    out=$("$IGET" -d "$PARTS_DIR/copies" -id "$(keys_of two.epub | head -1)" 2>&1 >/dev/null)
    assert_contains "$out" "two.epub: The file is not there any more" "Iget: a book that is gone ($what)"
    "$IUTIL" -d "$PARTS_DIR/copies" -erase >/dev/null 2>&1
  done
done

"$IINDEX" -d "$PARTS_DIR/book" -t EPUB -o records=book data/EPUB/lighthouse.epub >/dev/null 2>&1
assert_contains "$(hits "$PARTS_DIR/book" author/example)." "1." "EPUB: the whole book as one document"
"$IUTIL" -d "$PARTS_DIR/book" -erase >/dev/null 2>&1
assert_contains "$(ls -d "$PARTS_DIR"/book.unpacked 2>&1)" "No such file" "Iutil -erase: removes unpacked text"
out=$("$IINDEX" -d "$PARTS_DIR/wrong" -t DOCX data/EPUB/lighthouse.epub 2>&1)
assert_contains "$out" "it is not a Word document" "DOCX: another ZIP file is not indexed"

out=$("$IINDEX" -d "$PARTS_DIR/wrong" -t ODT data/DOCX/harbour-report.docx 2>&1)
assert_contains "$out" "it is not an OpenDocument file" "ODT: another ZIP file is not indexed"

# Fields whose names have the same letters.
echo '<DOC><TRIAL>apple</TRIAL><TRAIL>banana</TRAIL></DOC>' > "$PARTS_DIR/names.sgml"
"$IINDEX" -d "$PARTS_DIR/names" -t SGMLTAG "$PARTS_DIR/names.sgml" >/dev/null 2>&1
out="$(hits "$PARTS_DIR/names" TRIAL/apple) $(hits "$PARTS_DIR/names" TRIAL/banana)"
out="$out $(hits "$PARTS_DIR/names" TRAIL/apple) $(hits "$PARTS_DIR/names" TRAIL/banana)"
assert_contains "$out" "1 0 0 1" "Isearch: fields TRIAL and TRAIL are kept apart"

# A page of results from two databases together.
for d in a b; do
  for i in 1 2; do
    echo "<HTML><HEAD><TITLE>$d title $i</TITLE></HEAD><BODY>pageword</BODY></HTML>" > "$PARTS_DIR/$d$i.html"
  done
  "$IINDEX" -d "$PARTS_DIR/v$d" -t HTML "$PARTS_DIR/$d"[12].html >/dev/null 2>&1
done
printf '%s\n' "$PARTS_DIR/va" "$PARTS_DIR/vb" > "$PARTS_DIR/both.vdb"
all=$("$ISEARCH" -d "$PARTS_DIR/both" -q -p title pageword 2>&1 </dev/null | grep -a " title ")
page=$("$ISEARCH" -d "$PARTS_DIR/both" -q -p title -startdoc 2 -enddoc 3 pageword 2>&1 </dev/null | grep -a " title ")
if [ "$(echo "$all" | wc -l)" = 4 ] && [ "$page" = "$(echo "$all" | sed -n 2,3p)" ]; then
  pass "Isearch: page 2-3 of two databases shows the right titles"
else
  fail "Isearch: page 2-3 of two databases shows the right titles (got: $page)"
fi

# ---------------------------------------------------------------------------
# The FTS5 search engine
# ---------------------------------------------------------------------------

section "Iindex -engine fts5"

"$IINDEX" -d "$DB_DIR/FTStest" -engine fts5 -t HTML "$ROOT_DIR"/testdocs/html/*.html >/dev/null 2>&1	# for the API
"$IINDEX" -d "$DB_DIR/STEMtest" -engine fts5 -stem -t HTML "$ROOT_DIR"/testdocs/html/*.html >/dev/null 2>&1
FTS_DIR="$WORK_DIR/fts"
mkdir -p "$FTS_DIR"
D="$FTS_DIR/new"
O="$FTS_DIR/old"
cat > "$FTS_DIR/1.sgml" <<'EOF'
<DOC><TITLE>The White Whale</TITLE><BODY>A captain hunts the whale. The patent office is far away.</BODY></DOC>
EOF
cat > "$FTS_DIR/2.sgml" <<'EOF'
<DOC><TITLE>Office rules</TITLE><BODY>A patent for one two three four five six seven eight nine ten eleven twelve thirteen office chairs.</BODY></DOC>
EOF
printf '<DOC><TITLE>Caf\303\251 M\303\266we</TITLE><BODY>patent of the main office, near a caf\303\251</BODY></DOC>\n' > "$FTS_DIR/3.sgml"
printf '<DOC><TITLE>Latin</TITLE><BODY>The caf\351 has na\357ve whales in the office</BODY><END>caf\351</END></DOC>\n' > "$FTS_DIR/4.sgml"
"$IINDEX" -d "$O" -t SGMLTAG "$FTS_DIR"/[1-4].sgml >/dev/null 2>&1
"$IINDEX" -d "$D" -engine fts5 -t SGMLTAG "$FTS_DIR"/[12].sgml >/dev/null 2>&1
assert_exit_zero "$?" "Iindex -engine fts5"
"$IINDEX" -d "$D" -a -t SGMLTAG "$FTS_DIR"/[34].sgml >/dev/null 2>&1
assert_exit_zero "$?" "Iindex -a with an FTS5 database"
assert_contains "$("$IUTIL" -d "$D" -vi 2>&1)" "Search engine: fts5" "Iutil -vi shows the engine"
assert_contains "$("$IUTIL" -d "$O" -vi 2>&1)" "Search engine: isearch" "Iutil -vi shows the default engine"
if [ -f "$D.fts" ] && [ ! -f "$D.inx" ] && [ ! -f "$O.fts" ]; then
  pass "Iindex: only one kind of index is made"
else
  fail "Iindex: only one kind of index is made"
fi
out=$("$IINDEX" -d "$D" -a -engine isearch "$FTS_DIR/1.sgml" 2>&1)
if [ "$?" -ne 0 ] && [ "$(hits "$D" patent)" = 3 ]; then
  pass "Iindex -a cannot change the engine"
else
  fail "Iindex -a cannot change the engine"
fi

# found DB QUERY: the numbers of the files that match.
found() {
  "$ISEARCH" -d "$1" -t -infix "$2" 2>&1 | sed -n 's/.*\/\([0-9]\)\.sgml.*/\1/p' | sort | tr '\n' ' '
}
check() {
  got=$(found "$D" "$1")
  if [ "$got" = "$2" ]; then pass "Isearch, FTS5: $1"; else fail "Isearch, FTS5: $1 (found: $got, not: $2)"; fi
}
for q in whale 'whal*' patent TITLE/whale TITLE/office TITLE/patent '"patent office"' \
         '"the patent office"' '"office patent"' 'BODY/"main office"' 'patent and office' \
         'whale or rules' 'office andnot patent' 'the and whale' the 'TITLE/"the white"' \
         'whale (rules or patent)' 'patent and not whale' 'patent, whale.' '"patent office,"' \
         '-patent' 'nosuchword:whale'; do
  a=$(found "$O" "$q"); b=$(found "$D" "$q")
  if [ "$a" = "$b" ]; then
    pass "Isearch: both engines find the same: $q"
  else
    fail "Isearch: both engines find the same: $q (isearch: $a, fts5: $b)"
  fi
done
for db in "$O" "$D"; do
  got="$(found "$db" 'office (whale or chairs)')/$(found "$db" 'office and (whale or chairs)')/$(found "$db" '(office and whale) or chairs')/$(found "$db" 'office,')/$(found "$db" office)"
  echo "$got" | awk -F/ '$1 != $2 || $1 == "" || $4 != $5 || $4 == "" {exit 1}' &&
    pass "Isearch: no operator before a parenthesis means and ($(basename "$db"))" ||
    fail "Isearch: no operator before a parenthesis means and ($(basename "$db"): $got)"
done
for db in "$O" "$D"; do
  out=$("$ISEARCH" -d "$db" -t nofield/nosuchword 2>&1)
  assert_contains "$out" "Field NOFIELD not present" "Isearch: says that a field is unknown ($(basename "$db"))"
done
check 'patent near office' '1 2 3 '
check 'body/patent near office' '1 3 '
check 'office near body/patent' '1 3 '
check 'body/patent near/3 office' '1 3 '
check 'body/patent near/2 office' '1 '
check 'patent near/0 office' '1 '
check 'body/patent near/20 office' '1 2 3 '
check 'title/white near whale' '1 '
check 'title/patent near office' ''
check '"main office" near patent' '3 '
check 'patent near main near office' '3 '
check '(patent near main) or (patent near chairs)' '3 '
check '(body/patent near office) andnot whale' '3 '
check 'cap* near hunts' '1 '
check 'cap* near hunt' ''
check 'cap* near hunt*' '1 '
check '(whale andnot the) and chairs' ''
check 'the near/3 white' '1 '
check 'patent and (the near/3 the)' '1 2 3 '
check 'patent and (the near the)' '1 2 3 '
check 'chairs and (whale andnot the)' ''
check 'cafe' '3 4 '
check "$(printf 'caf\303\251')" '3 4 '
check "$(printf 'title/m\303\266we')" '3 '
check 'end/cafe' '4 '
check 'title/cafe' '3 '
for q in 'patent near (office or whale)' 'title/patent near body/office'; do
  out=$("$ISEARCH" -d "$D" -t -infix "$q" 2>&1)
  if [ "$?" -ne 0 ] && printf '%s' "$out" | grep -q "ERROR.*NEAR"; then
    pass "Isearch, FTS5: refused with a message: $q"
  else
    fail "Isearch, FTS5: refused with a message: $q ($out)"
  fi
done

# Languages: 1-3 are UTF-8, 4 is Windows-1252
L="$FTS_DIR/lang"
mkdir -p "$L"
printf 'Le c\305\223ur de l\342\200\231h\303\264tel. Un lingot en or, un but, l\047\303\211t\303\251.\n' > "$L/1.sgml"
printf 'Die gro\303\237e STRA\341\272\236E nach M\303\274nchen, in Not.\n' > "$L/2.sgml"
printf 'La citt\303\240 dell\047arte. Tgi ha il dretg? un ete, un cafe.\n' > "$L/3.sgml"
printf 'Le c\234ur, le caf\351, la stra\337e.\n' > "$L/4.sgml"
"$IINDEX" -d "$L/fold" -engine fts5 -language de,fr,it,rm "$L"/[1-4].sgml >/dev/null 2>&1
"$IINDEX" -d "$L/exact" -engine fts5 -diacritics -language fr "$L"/[1-4].sgml >/dev/null 2>&1
"$IINDEX" -d "$L/english" -engine fts5 "$L"/[1-4].sgml >/dev/null 2>&1
"$IINDEX" -d "$L/old" -language fr "$L"/[1-4].sgml >/dev/null 2>&1
"$IINDEX" -d "$L/oldexact" -diacritics -language fr "$L"/[1-4].sgml >/dev/null 2>&1
lang() {
  got=$(found "$L/$1" "$2")
  if [ "$got" = "$3" ]; then pass "Isearch, languages ($1): $2"; else fail "Isearch, languages ($1): $2 (found: $got, not: $3)"; fi
}
lang fold coeur '1 4 '
lang fold "$(printf 'c\305\223ur')" '1 4 '
lang fold "$(printf 'C\305\222UR')" '1 4 '
lang fold strasse '2 4 '
lang fold 'grosse near strasse' '2 '
lang fold munchen '2 '
lang fold hotel '1 '
lang fold "$(printf '\303\211T\303\211')" '1 3 '
lang fold arte '3 '
lang fold cafe '3 4 '
lang fold '"or"' '1 '
lang fold 'lingot and "or"' '1 '
lang fold but '1 '
lang fold not '2 '
lang fold 'le and arte' '3 '
lang fold der ''
lang exact cafe '3 '
lang exact "$(printf 'caf\303\251')" '4 '
lang exact "$(printf 'CAF\303\211')" '4 '
lang exact coeur ''
lang exact "$(printf 'c\305\223ur')" '1 4 '
lang exact strasse ''
lang english but ''
# The original engine finds the same without the option, and with it the bytes
# of the query, so not the words of 4, which is not in UTF-8.
lang old but '1 '
lang old 'le and arte' '3 '
lang old coeur '1 4 '
lang old "$(printf 'C\305\222UR')" '1 4 '
lang old strasse '2 4 '
lang old "$(printf 'stra\303\237e')" '2 4 '
lang old 'stras*' '2 4 '
lang old munchen '2 '
lang old hotel '1 '
lang old "$(printf 'e\314\201te')" '1 3 '
lang old cafe '3 4 '
lang old '"or, un but"' '1 '
lang oldexact cafe '3 '
lang oldexact "$(printf 'c\305\223ur')" '1 '
lang oldexact coeur ''
lang oldexact strasse ''
out=$("$IUTIL" -d "$L/exact" -vi 2>&1)
assert_contains "$out" "Language: fr" "Iutil -vi shows the language"
assert_contains "$out" "Accented letters: different" "Iutil -vi shows -diacritics"
out=$("$IUTIL" -d "$L/oldexact" -vi 2>&1)
assert_contains "$out" "Accented letters: different" "Iutil -vi shows -diacritics, original engine"
out=$("$IUTIL" -d "$L/old" -vi 2>&1)
assert_contains "$out" "Accented letters: the same" "Iutil -vi shows that accents do not matter"
refused() {
  what=$1; shift
  if "$IINDEX" "$@" "$L/3.sgml" >/dev/null 2>&1; then fail "Iindex refuses $what"; else pass "Iindex refuses $what"; fi
}
refused "an unknown language" -d "$L/fold" -language de,xx
refused "-a with another language" -d "$L/fold" -a -language fr
refused "-a -diacritics when the database has none" -d "$L/fold" -a -diacritics
refused "-a -diacritics when the other engine has none" -d "$L/old" -a -diacritics
lang fold arte '3 '
"$IINDEX" -d "$L/exact" -a "$L/3.sgml" >/dev/null 2>&1
lang exact strasse ''
lang exact but '1 '
# Common words with and without their accents, at the start of a phrase, too.
printf 'Il est s\303\273r de Paul.\n' > "$L/5.sgml"
printf 'Sur la table, la m\303\252me chose.\n' > "$L/6.sgml"
printf 'M\312ME chose, \253 Zo\353\224' > "$L/7.sgml"
for engine in isearch fts5; do
  "$IINDEX" -d "$L/common$engine" -engine $engine -language fr "$L"/[5-6].sgml >/dev/null 2>&1
  "$IINDEX" -d "$L/common$engine" -a "$L"/7.sgml >/dev/null 2>&1
  lang common$engine '"meme chose"' '6 7 '
  lang common$engine "$(printf '"m\303\252me chose"')" '6 7 '
  lang common$engine '"sur de paul"' '5 '
  lang common$engine "$(printf '"s\303\273r de Paul"')" '5 '
  lang common$engine '"sur la table"' '6 '
  lang common$engine "$(printf '"s\303\273r la table"')" '6 '
  lang common$engine sur ''
  lang common$engine meme ''
  lang common$engine zoe '7 '
done
lang commonisearch "$(printf 's\303\273r')" '5 '
lang commonfts5 "$(printf 's\303\273r')" '5 6 '

# Databases of the original engine that were made before accents were ignored,
# and before there were several index files, stay as they were.
printf 'alpha bravo charlie delta echoes foxtrot golfing hotels caf\303\251\n' > "$L/8.sgml"
"$IINDEX" -d "$L/before" "$L/8.sgml" >/dev/null 2>&1
lang before cafe '8 '
awk '/^ [+]Diacritics/ {getline; next} {print}' "$L/before.dbi" > "$L/before.tmp"
mv "$L/before.tmp" "$L/before.dbi"
rm "$L/before.num"
truncate -s 4 "$L/before.sta"	# without the sizes of the files
lang before '"alpha bravo charlie delta echoes foxtrot golfing hotels"' '8 '
lang before cafe ''
lang before "$(printf 'caf\303\251')" '8 '
"$IINDEX" -d "$L/before" -a "$L/7.sgml" >/dev/null 2>&1
lang before cafe ''
lang before "$(printf 'caf\303\251')" '8 '

"$IINDEX" -d "$L/exact" -engine fts5 "$L"/[1-4].sgml >/dev/null 2>&1
lang exact strasse '2 4 '
lang exact but ''

# Other forms of a word (-stem)
printf '<DOC><T>La loi</T><B>Les lois, et les employes de la commune.</B></DOC>\n' > "$L/5.sgml"
printf '<DOC><T>Une petite maison</T><B>Un petit chat au caf\303\251.</B></DOC>\n' > "$L/6.sgml"
printf '<DOC><T>Le loyer</T><B>Une employ\303\251e communale. Les caf\303\251s. The acts.</B></DOC>\n' > "$L/7.sgml"
printf 'Die Gesetze der St\303\244dte, eine Stadt, ein Gesetz. He acted.\n' > "$L/8.sgml"
"$IINDEX" -d "$L/stem" -engine fts5 -stem -language fr -t SGMLTAG "$L"/[5-8].sgml >/dev/null 2>&1
"$IINDEX" -d "$L/both" -engine fts5 -stem -language de,fr,en,rm -t SGMLTAG "$L"/[5-8].sgml >/dev/null 2>&1
"$IINDEX" -d "$L/plain" -engine fts5 -language fr -t SGMLTAG "$L"/[5-8].sgml >/dev/null 2>&1
lang plain lois '5 '
lang plain employe ''
lang stem lois '5 '
lang stem loi '5 '
lang stem t/lois '5 '
lang stem b/loi '5 '
lang stem loyers '7 '
lang stem '"loi"' '5 '
lang stem 't/"lois"' ''
lang stem 'lo*' '5 7 '
lang stem 'emplo*' '5 7 '
lang stem employe '5 7 '
lang stem '"employe"' ''
lang stem cafe '6 7 '
lang stem '"cafes"' '7 '
lang stem petites '6 '
lang stem 'petites near/2 chats' '6 '
lang stem '"petites" near/2 chats' ''
lang stem 'b/petite near/2 b/chats' '6 '
lang stem 'lois and employee' '5 '
lang stem 'employe andnot loi' '7 '
lang stem les ''
lang stem act '7 '
lang stem gesetz '8 '
lang stem gesetzen ''
lang both gesetzen '8 '
lang both stadte '8 '
lang both "$(printf 'st\303\244dten')" '8 '
lang both act '7 8 '
lang both lois '5 '
out=$("$IUTIL" -d "$L/stem" -vi 2>&1)
assert_contains "$out" "Other forms of a word: found too" "Iutil -vi shows -stem"
out=$("$IUTIL" -d "$L/plain" -vi 2>&1)
assert_contains "$out" "Other forms of a word: not found" "Iutil -vi shows that there is no -stem"
refused "-stem with the other engine" -d "$L/old" -stem
refused "-stem for Romansh only" -d "$L/old" -engine fts5 -stem -language rm
refused "-a -stem when the database has none" -d "$L/plain" -a -stem
"$IINDEX" -d "$L/stem" -a -t SGMLTAG "$L/5.sgml" >/dev/null 2>&1
assert_contains "$(hits "$L/stem" loi)" "2" "Iindex -a keeps -stem"
"$IUTIL" -d "$L/stem" -optimize >/dev/null 2>&1
lang stem petites '6 '

printf '%s\n' "$D" "$O" > "$FTS_DIR/both.vdb"
assert_contains "$(hits "$FTS_DIR/both" patent)" "6" "Isearch: two databases with different engines together"

"$IUTIL" -d "$D" -del "$(doc_key "$D" 1.sgml)" >/dev/null 2>&1
check patent '2 3 '
"$IUTIL" -d "$D" -c >/dev/null 2>&1
check 'body/patent near office' '3 '
check title/office '2 '
"$IINDEX" -d "$D" -a -t SGMLTAG "$FTS_DIR/1.sgml" >/dev/null 2>&1
"$IUTIL" -d "$D" -optimize >/dev/null 2>&1
assert_exit_zero "$?" "Iutil -optimize with an FTS5 database"
check 'body/patent near office' '1 3 '
check title/whale '1 '
key=$("$ISEARCH" -d "$D" -t -infix title/latin 2>&1 | awk -F'|' '{gsub(/ /,"",$3); print $3; exit}')
assert_contains "$("$IGET" -d "$D" -id "$key" -p TITLE -f TEXT 2>&1)" "Latin" "Iget from an FTS5 database"
"$IUTIL" -d "$D" -erase >/dev/null 2>&1
if ls "$D".* >/dev/null 2>&1; then
  fail "Iutil -erase leaves nothing of an FTS5 database"
else
  pass "Iutil -erase leaves nothing of an FTS5 database"
fi

# ---------------------------------------------------------------------------
# The HTML documentation of the source (make docs), as a real set of pages
# ---------------------------------------------------------------------------

section "HTML doctype: doc/html"

DOC_HTML="$(dirname "$ISEARCH")/../doc/html"
D="$PARTS_DIR/dochtml"
"$IINDEX" -d "$D" -t HTML "$DOC_HTML"/*.html >/dev/null 2>&1
assert_exit_zero "$?" "Iindex: index the pages in doc/html"
pages=$(ls "$DOC_HTML"/*.html | wc -l)
assert_contains "$("$IUTIL" -d "$D" -vi 2>&1)" "Total number of documents: $pages" "Iutil: all $pages pages are there"
sed -n 's/.*<title>\(.*\)<\/title>.*/\1/p' "$DOC_HTML"/*.html | sort > "$PARTS_DIR/titles"
"$ISEARCH" -d "$D" -q -p B TITLE/isearch2 2>/dev/null </dev/null | grep -a '^Isearch2: ' | sort > "$PARTS_DIR/briefs"
if [ "$(wc -l < "$PARTS_DIR/briefs")" -gt 100 ] &&
   [ "$(grep -c '^Isearch2: ' "$PARTS_DIR/titles")" = "$(wc -l < "$PARTS_DIR/briefs")" ] &&
   grep '^Isearch2: ' "$PARTS_DIR/titles" | cmp -s - "$PARTS_DIR/briefs"; then
  pass "Isearch: a brief record shows the title of each page"
else
  fail "Isearch: a brief record shows the title of each page"
fi
out=$("$ISEARCH" -d "$D" -q -p B 'TITLE/"FILEMAP Class Reference"' 2>/dev/null </dev/null)
assert_contains "$out" "classFILEMAP.html" "Isearch: find a class by the title of its page"

# ---------------------------------------------------------------------------
# Searching a database one may not write to, and several searches at once
# ---------------------------------------------------------------------------

section "Isearch: read-only databases and simultaneous searches"

RO_DIR="$WORK_DIR/readonly"
mkdir -p "$RO_DIR/db"
echo "alphaword" > "$RO_DIR/a.txt"
"$IINDEX" -d "$RO_DIR/db/T" "$RO_DIR/a.txt" >/dev/null 2>&1
if [ "$(id -u)" -eq 0 ]; then
  echo "  SKIP: read-only database (running as root)"
else
  chmod 444 "$RO_DIR"/db/T.*
  chmod 555 "$RO_DIR/db"
  out=$("$ISEARCH" -d "$RO_DIR/db/T" -q alphaword 2>&1 </dev/null)
  chmod 755 "$RO_DIR/db"
  chmod 644 "$RO_DIR"/db/T.*
  assert_contains "$out" "1 document(s) matched" "Isearch searches a read-only database"
fi

for client in 1 2 3 4 5 6 7 8; do
  (
    for _ in $(seq 25); do
      "$ISEARCH" -d "$RO_DIR/db/T" -q alphaword 2>&1 </dev/null |
        grep -q "1 document(s) matched" || echo "failed"
    done > "$RO_DIR/client.$client"
  ) &
done
wait
failures=$(cat "$RO_DIR"/client.* | wc -l)
if [ "$failures" -eq 0 ]; then
  pass "200 searches by 8 clients at once all succeed"
else
  fail "200 searches by 8 clients at once: $failures failed"
fi

# ---------------------------------------------------------------------------
# The programs that make web pages
# ---------------------------------------------------------------------------

section "Web pages: isrch_srch, isrch_html, isrch_fetch, search_form"

while IFS= read -r line; do
  case "$line" in
    "  PASS: "*) pass "${line#  PASS: }" ;;
    "  FAIL: "*) fail "${line#  FAIL: }" ;;
    "0 failed") pages_done=yes ;;
    *) [ -z "$line" ] || echo "$line" ;;
  esac
done <<EOF
$(python3 "$CGI_DIR/test_pages.py" "$ROOT_DIR" 2>/dev/null)
EOF
[ "${pages_done:-no}" = yes ] || fail "test_pages.py did not end without a failure"

# ---------------------------------------------------------------------------
# Files and options that once gave a wrong result
# ---------------------------------------------------------------------------

section "Damaged and unusual files, wrong options"

while IFS= read -r line; do
  case "$line" in
    "  PASS: "*) pass "${line#  PASS: }" ;;
    "  FAIL: "*) fail "${line#  FAIL: }" ;;
    "0 failed") tools_done=yes ;;
    *) [ -z "$line" ] || echo "$line" ;;
  esac
done <<EOF
$(python3 "$ROOT_DIR/tests/test_tools.py" "$ROOT_DIR" 2>/dev/null)
EOF
[ "${tools_done:-no}" = yes ] || fail "test_tools.py did not end without a failure"

# ---------------------------------------------------------------------------
# HTTP API: start isrch_api under tests/Isearch-cgi/cgi_server.py and drive it
# with curl.
# ---------------------------------------------------------------------------

section "HTTP API: starting CGI test server"

cp "$ISRCH_API" "$CGI_BIN/isrch_api"
cat > "$CGI_BIN/isearch_api" <<EOF
#!/bin/sh
export ISEARCH_DB_PATH="$DB_DIR"
export ISEARCH_API_MAX_HITS=200
export ISEARCH_API_ALLOWLIST=HTMLtest,MDtest,SGMLtest,FTStest,STEMtest
exec "$CGI_BIN/isrch_api" "$DB_DIR"
EOF
chmod +x "$CGI_BIN/isrch_api" "$CGI_BIN/isearch_api"

python3 "$ROOT_DIR/tests/Isearch-cgi/cgi_server.py" "$API_PORT" "$CGI_BIN/isearch_api" \
  > "$WORK_DIR/api_server.log" 2>&1 &
API_PID=$!

API_BASE="http://127.0.0.1:$API_PORT/cgi-bin/isearch_api"

# Wait for the server to come up.
ready=0
for _ in 1 2 3 4 5 6 7 8 9 10; do
  if curl -sS -o /dev/null "$API_BASE/api/v1/health" 2>/dev/null; then
    ready=1
    break
  fi
  sleep 0.5
done

if [ "$ready" -eq 1 ]; then
  pass "CGI API server started on port $API_PORT"
else
  fail "CGI API server did not start in time"
fi

section "HTTP API: curl-driven endpoint tests"

out=$(curl_api -sS "$API_BASE/api/v1/health")
assert_contains "$out" '"status":"ok"' "GET /api/v1/health"

out=$(curl_api -sS "$API_BASE/api/v1/capabilities")
assert_contains "$out" '"api_version"' "GET /api/v1/capabilities"

out=$(curl_api -sS "$API_BASE/api/v1/databases")
assert_contains "$out" "HTMLtest" "GET /api/v1/databases"

out=$(curl_api -sS "$API_BASE/api/v1/search?database=HTMLtest&q=tutorial")
assert_contains "$out" "IsearchTutorial.html" "GET /api/v1/search (simple query)"

out=$(curl_api -sS "$API_BASE/api/v1/search?database=HTMLtest&q=tutorial&record_syntax=HTML")
assert_contains "$out" '"database":"HTMLtest"' "GET /api/v1/search (record_syntax=HTML)"

out=$(curl_api -sS "$API_BASE/api/v1/search?database=HTMLtest&q=tutorial&byte_range=true&max_hits=1")
assert_contains "$out" "record_start" "GET /api/v1/search (byte_range=true)"

out=$(curl_api -sS "$API_BASE/api/v1/search?database=HTMLtest&q=tutorial&start=1&max_hits=1")
assert_contains "$out" '"max_hits":1' "GET /api/v1/search (start/max_hits pagination)"

# Some CGI implementations accept GET requests but never return a response to
# POST bodies in a timely fashion; bound the request here so the suite does not
# block forever and the script still reports the endpoint status.
POST_JSON="{\"database\":\"HTMLtest\",\"q\":\"tutorial\"}"
out=$(curl_api -sS --max-time "$CURL_TIMEOUT" -X POST "$API_BASE/api/v1/search" \
  -H 'Content-Type: application/json' \
  -d "$POST_JSON" 2>&1)
if printf '%s' "$out" | grep -q 'IsearchTutorial.html'; then
  pass "POST /api/v1/search (JSON body)"
elif printf '%s' "$out" | grep -Eq 'timed out|Operation timed out|curl: \(28\)'; then
  fail "POST /api/v1/search (JSON body) timed out after ${CURL_TIMEOUT}s"
else
  fail "POST /api/v1/search (JSON body) did not return the expected record: $out"
fi

out=$(curl_api -sS "$API_BASE/api/v1/search?database=HTMLtest&search_type=boolean&operator=and&term=tutorial&term=zzznosuchword")
assert_contains "$out" '"matching_record_count":0' "GET /api/v1/search (every term= counts)"

both=$(curl_api -sS "$API_BASE/api/v1/search?database=HTMLtest&q=tutorial+isearch&operator=andnot")
assert_contains "$both" '"matching_record_count":0' "GET /api/v1/search (andnot in a simple search)"

out=$(curl_api -sS "$API_BASE/api/v1/search?database=HTMLtest&q=(tutorial&search_type=boolean")
assert_contains "$out" 'without a \")\"' "GET /api/v1/search (says what is wrong with a query)"

out=$(curl_api -sS "$API_BASE/api/v1/search?database=HTMLtest&term=tutorial&term=not&operator=and")
assert_contains "$out" 'IsearchTutorial.html' "GET /api/v1/search (an operator as a term= is a word)"

out=$(curl_api -sS "$API_BASE/api/v1/search?database=HTMLtest&q=tutorial+isearch&operator=near")
assert_contains "$out" "This database has no NEAR" "GET /api/v1/search (near is refused, not empty)"
near=$(curl_api -sS "$API_BASE/api/v1/search?database=FTStest&q=quick+guide&operator=near")
near3=$(curl_api -sS "$API_BASE/api/v1/search?database=FTStest&q=guide+near/3+quick&search_type=boolean")
if printf '%s' "$near" | grep -q "QuickStart.html" && printf '%s' "$near3" | grep -q "QuickStart.html"; then
  pass "GET /api/v1/search (near with an FTS5 database)"
else
  fail "GET /api/v1/search (near with an FTS5 database) $near $near3"
fi
out=$(curl_api -sS "$API_BASE/api/v1/databases" | sed 's/{"name"/\n&/g')
if printf '%s' "$out" | grep FTStest | grep -q '"near"' && ! printf '%s' "$out" | grep HTMLtest | grep -q '"near"'; then
  pass "GET /api/v1/databases says which database has near"
else
  fail "GET /api/v1/databases says which database has near ($out)"
fi

if printf '%s' "$out" | grep STEMtest | grep -q '"stemming":true' && printf '%s' "$out" | grep FTStest | grep -q '"stemming":false'; then
  pass "GET /api/v1/databases says which database has stemming"
else
  fail "GET /api/v1/databases says which database has stemming ($out)"
fi
count() {
  curl_api -sS "$API_BASE/api/v1/search?database=$1&q=$2" |
    python3 -c 'import json,sys; print(json.load(sys.stdin)["matching_record_count"])'
}
forms="$(count FTStest guides) $(count STEMtest guides) $(count STEMtest guide) $(count STEMtest %22guides%22)"
case "$forms" in
  "0 0 "*) fail "GET /api/v1/search finds other forms of a word ($forms)" ;;
  *) set -- $forms
     if [ "$1" -eq "$4" ] && [ "$2" -gt "$1" ] && [ "$2" -eq "$3" ]; then
       pass "GET /api/v1/search finds other forms of a word, unless it is in quotes"
     else
       fail "GET /api/v1/search finds other forms of a word, unless it is in quotes ($forms)"
     fi ;;
esac

# Follow the "next" link as it is: it must lead back to this server's API.
out=$(curl_api -sS "$API_BASE/api/v1/search?database=HTMLtest&q=isearch+tutorial&max_hits=1")
next=$(printf '%s' "$out" | python3 -c 'import json,sys; print(json.load(sys.stdin)["links"]["next"] or "")')
out=$(curl_api -sS "http://127.0.0.1:$API_PORT$next")
assert_contains "$out" '"match_number":2' "GET /api/v1/search (links.next leads to the next page)"

POST_MULTI="{\"database\":\"HTMLtest\",\"terms\":[{\"term\":\"tutorial\"},{\"term\":\"guide\"}],\"operator\":\"or\"}"
out=$(curl_api -sS --max-time "$CURL_TIMEOUT" -X POST "$API_BASE/api/v1/search" \
  -H 'Content-Type: application/json' \
  -d "$POST_MULTI" 2>&1)
if printf '%s' "$out" | grep -q 'IsearchTutorial.html'; then
  pass "POST /api/v1/search (terms[] + operator=or)"
elif printf '%s' "$out" | grep -Eq 'timed out|Operation timed out|curl: \(28\)'; then
  fail "POST /api/v1/search (terms[] + operator=or) timed out after ${CURL_TIMEOUT}s"
else
  fail "POST /api/v1/search (terms[] + operator=or) did not return an expected result: $out"
fi

# Malformed content-type should be rejected.
status=$(curl_api -sS -o /dev/null -w '%{http_code}' -X POST "$API_BASE/api/v1/search" \
  -H 'Content-Type: text/plain' \
  -d '{"database":"HTMLtest","q":"tutorial"}')
if [ "$status" = "415" ]; then
  pass "POST /api/v1/search rejects non-JSON Content-Type (415)"
else
  fail "POST /api/v1/search should return 415 for bad Content-Type, got $status"
fi

# Unknown database should 404.
status=$(curl_api -sS -o /dev/null -w '%{http_code}' "$API_BASE/api/v1/search?database=NoSuchDB&q=x")
if [ "$status" = "404" ]; then
  pass "GET /api/v1/search returns 404 for unknown database"
else
  fail "GET /api/v1/search should return 404 for unknown database, got $status"
fi

KEY=$("$IUTIL" -d "$HTML_DB" -v 2>/dev/null | sed -n 's/.*\[\([^]]*\)\].*IsearchTutorial.html.*/\1/p' | head -n 1)
out=$(curl_api -sS "$API_BASE/api/v1/HTMLtest/fetch?record_key=$KEY")
assert_contains "$out" 'IsearchTutorial.html' "GET /api/v1/{database}/fetch returns the record"

out=$(curl_api -sS -X POST "$API_BASE/api/v1/HTMLtest/fetch" \
  -H 'Content-Type: application/json' \
  -d "{\"record_key\":\"$KEY\"}" 2>&1)
assert_contains "$out" 'IsearchTutorial.html' "POST /api/v1/{database}/fetch returns the record"

# GT_DB is not on the allow list, so nothing may give access to it.
out=$(curl_api -sS "$API_BASE/api/v1/databases")
if printf '%s' "$out" | grep -q HTMLgttest; then
  fail "GET /api/v1/databases lists a database that is not on the allow list"
else
  pass "GET /api/v1/databases leaves out a database that is not on the allow list"
fi
for url in "search?database=HTMLgttest&q=isearch" "HTMLgttest/fetch?record_key=$KEY" \
           "search?database=../HTMLtest&q=tutorial"; do
  status=$(curl_api -sS -o /dev/null -w '%{http_code}' "$API_BASE/api/v1/$url")
  if [ "$status" = "404" ]; then
    pass "GET /api/v1/$url is refused (404)"
  else
    fail "GET /api/v1/$url should be refused with 404, got $status"
  fi
done

# ---------------------------------------------------------------------------
# Summary
# ---------------------------------------------------------------------------

section "Summary"
echo "Passed: $PASS_COUNT"
echo "Failed: $FAIL_COUNT"

# ---------------------------------------------------------------------------
# NOT covered by this script (documented for future extension):
#
# Iindex:
#   -meta (X)     # Custom XML metadata file for indexing (default meta.xml
#                  # not exercised against a real GILS/metadata scenario).
#   -gils         # GILS metadata generation during indexing.
#   -merge        # Merging of subindexes (requires multi-batch/-m-triggered
#                  # subindex state to exercise meaningfully).
#   -o (X)        # Document-type-specific options (doctype dependent; no
#                  # single value is universally valid across HTML/Markdown/
#                  # SGMLTAG).
#
# Isearch:
#   -RECT{North South West East}  # Geospatial rectangle search; none of the
#                  # testdocs/ documents carry geographic metadata.
#   -o (X)        # Document-type-specific search options (same caveat as
#                  # Iindex -o above).
#   -f with USMARC/SUTRS/XML/GRS-1 and the raw OID syntax strings (only
#                  # TEXT, HTML, and the default were exercised above).
#   -p with a custom comma-separated field list or doctype-specific element
#                  # sets other than B/F (e.g. A/S/C/R) were not exercised.
#
# Iget:
#   -f with formats other than TEXT (USMARC/SUTRS/HTML/SGML/XML/GRS-1).
#
# Iutil:
#   -erase        # Destructive; would require rebuilding indexes afterward
#                  # for the remainder of the suite to run, so intentionally
#                  # left untested here beyond code inspection.
#   -gilsdocs / -gilsindex / -meta (X)  # GILS metadata export; none of the
#                  # testdocs/ content is modeled with GILS elements.
#   -m (X) on -optimize  # Load-batch tuning was only exercised for Iindex,
#                  # not for the -optimize codepath.
#   -o (X)        # Document-type-specific options (same caveat as above).
#
# HTTP API:
#   Apache/nginx/fcgiwrap deployment paths themselves (README-API.md) are
#   not exercised; this script drives isrch_api directly as a CGI script
#   under Python's http.server for a fast, dependency-light smoke test.
#   ISEARCH_API_ALLOWLIST rejection behavior (querying a database excluded
#   from the allowlist) is not separately tested.
# ---------------------------------------------------------------------------

if [ "$FAIL_COUNT" -eq 0 ]; then
  exit 0
else
  exit 1
fi
