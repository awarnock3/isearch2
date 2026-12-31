#!/bin/sh
set -eu

ROOT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
CGI_DIR="$ROOT_DIR/Isearch-cgi"
DB_PATH=$(mktemp -d)
trap 'rm -rf "$DB_PATH"' EXIT
API_BINARY="$CGI_DIR/isrch_api"

fail() {
  echo "FAIL: $1" >&2
  exit 1
}

assert_status() {
  expected="$1"
  actual="$2"
  label="$3"
  [ "$actual" = "$expected" ] || fail "$label expected HTTP status $expected, got $actual"
}

parse_status() {
  printf '%s\n' "$1" | sed -n '1s/^Status: \([0-9][0-9][0-9]\).*/\1/p'
}

parse_body() {
  printf '%s\n' "$1" | awk 'seen { print } /^$/{ seen=1 }'
}

run_get() {
  path_info="$1"
  query="$2"
  output=$(ISEARCH_DB_PATH="$DB_PATH" REQUEST_METHOD=GET QUERY_STRING="$query" PATH_INFO="$path_info" "$API_BINARY" "$DB_PATH")
  RESPONSE_STATUS=$(parse_status "$output")
  RESPONSE_BODY=$(parse_body "$output")
}

run_post() {
  path_info="$1"
  body="$2"
  output=$(printf '%s' "$body" | ISEARCH_DB_PATH="$DB_PATH" REQUEST_METHOD=POST CONTENT_TYPE="application/json" PATH_INFO="$path_info" "$API_BINARY" "$DB_PATH")
  RESPONSE_STATUS=$(parse_status "$output")
  RESPONSE_BODY=$(parse_body "$output")
}

run_get_env() {
  path_info="$1"
  query="$2"
  max_hits="$3"
  allowlist="$4"
  output=$(ISEARCH_DB_PATH="$DB_PATH" ISEARCH_API_MAX_HITS="$max_hits" ISEARCH_API_ALLOWLIST="$allowlist" REQUEST_METHOD=GET QUERY_STRING="$query" PATH_INFO="$path_info" "$API_BINARY" "$DB_PATH")
  RESPONSE_STATUS=$(parse_status "$output")
  RESPONSE_BODY=$(parse_body "$output")
}

cd "$CGI_DIR"

[ -x "$API_BINARY" ] || make isrch_api
"$ROOT_DIR/bin/Iindex" -d "$DB_PATH/XMLtest" -t SGMLNORM "$ROOT_DIR"/data/HTML/*.html >/dev/null
"$ROOT_DIR/bin/Iindex" -d "$DB_PATH/MDtest" -t MARKDOWN "$ROOT_DIR"/testdocs/Markdown/*.md >/dev/null
printf '%s\n' '<metadata><idinfo><citation><citeinfo><title>ocean pacific</title></citeinfo></citation><spdom><bounding><westbc>170</westbc><eastbc>-170</eastbc><northbc>20</northbc><southbc>-20</southbc></bounding></spdom></idinfo></metadata>' > "$DB_PATH/east.xml"
printf '%s\n' '<metadata><idinfo><citation><citeinfo><title>ocean atlantic</title></citeinfo></citation><spdom><bounding><westbc>-80</westbc><eastbc>-70</eastbc><northbc>50</northbc><southbc>40</southbc></bounding></spdom></idinfo></metadata>' > "$DB_PATH/west.xml"
"$ROOT_DIR/bin/Iindex" -d "$DB_PATH/GEOtest" -t FGDC "$DB_PATH/east.xml" "$DB_PATH/west.xml" >/dev/null
printf '%s\n' '<g:MD_Metadata xmlns:g="http://www.isotc211.org/2005/gmd" xmlns:c="http://www.isotc211.org/2005/gco"><g:dateStamp><c:Date>2020-05-01</c:Date></g:dateStamp><g:identificationInfo><g:MD_DataIdentification><g:citation><g:CI_Citation><g:title><c:CharacterString>ocean arctic</c:CharacterString></g:title></g:CI_Citation></g:citation><g:extent><g:EX_Extent><g:geographicElement><g:EX_GeographicBoundingBox><g:westBoundLongitude><c:Decimal>-80</c:Decimal></g:westBoundLongitude><g:eastBoundLongitude><c:Decimal>-70</c:Decimal></g:eastBoundLongitude><g:southBoundLatitude><c:Decimal>40</c:Decimal></g:southBoundLatitude><g:northBoundLatitude><c:Decimal>50</c:Decimal></g:northBoundLatitude></g:EX_GeographicBoundingBox></g:geographicElement></g:EX_Extent></g:extent></g:MD_DataIdentification></g:identificationInfo></g:MD_Metadata>' > "$DB_PATH/iso.xml"
"$ROOT_DIR/bin/Iindex" -d "$DB_PATH/ISOtest" -engine fts5 -t ISO19115 "$DB_PATH/iso.xml" >/dev/null
printf '%s\n' GEOtest ISOtest > "$DB_PATH/VIRTUAL.vdb"
: > "$DB_PATH/VIRTUAL.mdb"

# 1) GET /v1/api/health -> status == "ok"
run_get "/v1/api/health" ""
assert_status "200" "$RESPONSE_STATUS" "health endpoint"
printf '%s' "$RESPONSE_BODY" | python3 -c '
import json, sys
d = json.load(sys.stdin)
assert d.get("status") == "ok", d
'

# 2) GET /v1/api/capabilities -> valid JSON
run_get "/v1/api/capabilities" ""
assert_status "200" "$RESPONSE_STATUS" "capabilities endpoint"
printf '%s' "$RESPONSE_BODY" | python3 -c 'import json, sys; json.load(sys.stdin)'

# 2b) GET /v1/api/databases -> each entry has "name", XMLtest also has "doctype"
run_get "/v1/api/databases" ""
assert_status "200" "$RESPONSE_STATUS" "databases endpoint"
printf '%s' "$RESPONSE_BODY" | python3 -c '
import json, sys
d = json.load(sys.stdin)
dbs = d["databases"]
assert isinstance(dbs, list) and len(dbs) > 0, d
names = []
for entry in dbs:
    assert isinstance(entry, dict), entry
    assert "name" in entry and isinstance(entry["name"], str) and entry["name"], entry
    names.append(entry["name"])
    if "doctype" in entry:
        assert isinstance(entry["doctype"], str) and entry["doctype"], entry
        if entry["name"] == "XMLtest":
            # Regression check for VIDB::GetGlobalDocType() (BUGFIX #4,
            # docs/BUG_CATALOG.md#srcvidbhxx): it used to unconditionally
            # return the literal "VIRTUAL" no matter what the databases
            # real configured doctype was.
            assert entry["doctype"] != "VIRTUAL", entry
            assert entry["stemming"] is False, entry
assert "XMLtest" in names, names
'

# Field types reflect the indexed definitions, including ordinary text.
printf '%s' "$RESPONSE_BODY" | python3 -c '
import json, sys
db = next(db for db in json.load(sys.stdin)["databases"] if db["name"] == "GEOtest")
assert db["field_types"]["WESTBC"] == "NUM", db
assert db["field_types"]["BOUNDING"] == "GPOLY", db
assert db["field_types"]["TITLE"] == "TEXT", db
assert set(db["fields"]) == set(db["field_types"]), db
'
printf '%s' "$RESPONSE_BODY" | python3 -c '
import json, sys
dbs = {db["name"]: db for db in json.load(sys.stdin)["databases"]}
iso = dbs["ISOtest"]["field_types"]
assert iso["DATESTAMP"] == "DATE", iso
assert iso["EX_GEOGRAPHICBOUNDINGBOX"] == "GPOLY", iso
# A virtual database has the fields of all its databases. The first one that has a
# field decides its type.
both = dbs["VIRTUAL"]
assert both["field_types"] == {**iso, **dbs["GEOtest"]["field_types"]}, both
assert len(both["fields"]) == len(set(both["fields"])), both
assert set(both["fields"]) == set(both["field_types"]), both
'

# A rectangle filters the query, rather than being silently ignored.
run_get "/v1/api/GEOtest/search" "q=ocean&rect=10,-10,175,179"
assert_status "200" "$RESPONSE_STATUS" "GET rectangle filter"
printf '%s' "$RESPONSE_BODY" | python3 -c '
import json, sys
d = json.load(sys.stdin)
assert d["matching_record_count"] == 1, d
assert d["results"][0]["filename"] == "east.xml", d
'
run_post "/v1/api/GEOtest/search" '{"q":"ocean","rect":[10,-10,175,179]}'
assert_status "200" "$RESPONSE_STATUS" "POST rectangle filter"
printf '%s' "$RESPONSE_BODY" | python3 -c '
import json, sys
d = json.load(sys.stdin)
assert d["matching_record_count"] == 1 and d["results"][0]["filename"] == "east.xml", d
'
run_get "/v1/api/ISOtest/search" "q=ocean&rect=50,40,-80,-70"
assert_status "200" "$RESPONSE_STATUS" "ISO rectangle filter"
printf '%s' "$RESPONSE_BODY" | python3 -c '
import json, sys
assert json.load(sys.stdin)["matching_record_count"] == 1
'
run_get "/v1/api/ISOtest/search" "q=dateStamp%2F2020"
assert_status "200" "$RESPONSE_STATUS" "ISO date field"
printf '%s' "$RESPONSE_BODY" | python3 -c '
import json, sys
assert json.load(sys.stdin)["matching_record_count"] == 1
'
run_post "/v1/api/ISOtest/search" '{"q":"dateStamp/2020","rect":[50,40,-80,-70]}'
assert_status "200" "$RESPONSE_STATUS" "ISO date and rectangle"
printf '%s' "$RESPONSE_BODY" | python3 -c '
import json, sys
assert json.load(sys.stdin)["matching_record_count"] == 1
'
run_get "/v1/api/GEOtest/search" "q=westbc%2F%3C-75"
assert_status "200" "$RESPONSE_STATUS" "FGDC numeric field"
printf '%s' "$RESPONSE_BODY" | python3 -c '
import json, sys
assert json.load(sys.stdin)["matching_record_count"] == 1
'
run_get "/v1/api/GEOtest/search" "q=bounding%2FRECT%7B50%2040%20-80%20-70%7D"
assert_status "200" "$RESPONSE_STATUS" "FGDC area field"
printf '%s' "$RESPONSE_BODY" | python3 -c '
import json, sys
assert json.load(sys.stdin)["matching_record_count"] == 1
'
run_get "/v1/api/VIRTUAL/search" "q=ocean&rect=50,40,-80,-70"
assert_status "200" "$RESPONSE_STATUS" "virtual rectangle filter"
printf '%s' "$RESPONSE_BODY" | python3 -c '
import json, sys
assert json.load(sys.stdin)["matching_record_count"] == 2
'
run_get "/v1/api/GEOtest/search" "q=ocean&rect=10,-10,-179,-175"
assert_status "200" "$RESPONSE_STATUS" "rectangle across date line"
printf '%s' "$RESPONSE_BODY" | python3 -c '
import json, sys
d = json.load(sys.stdin)
assert d["matching_record_count"] == 1 and d["results"][0]["filename"] == "east.xml", d
'
run_get "/v1/api/GEOtest/search" "q=pacific%20or%20atlantic&infix=true&rect=10,-10,175,-175"
assert_status "200" "$RESPONSE_STATUS" "rectangle preserves boolean grouping"
printf '%s' "$RESPONSE_BODY" | python3 -c '
import json, sys
d = json.load(sys.stdin)
assert d["matching_record_count"] == 1 and d["results"][0]["filename"] == "east.xml", d
assert d["interpreted_query"].startswith("(pacific or atlantic) AND RECT{"), d
'
run_post "/v1/api/GEOtest/search" '{"q":"pacific atlantic OR","rpn":true,"rect":[10,-10,175,-175]}'
assert_status "200" "$RESPONSE_STATUS" "rectangle preserves RPN"
printf '%s' "$RESPONSE_BODY" | python3 -c '
import json, sys
d = json.load(sys.stdin)
assert d["matching_record_count"] == 1 and d["results"][0]["filename"] == "east.xml", d
'
run_get "/v1/api/GEOtest/search" "q=ocean%20atlantic&and_mode=true&rect=10,-10,175,-175"
assert_status "200" "$RESPONSE_STATUS" "rectangle preserves AND mode"
printf '%s' "$RESPONSE_BODY" | python3 -c '
import json, sys
assert json.load(sys.stdin)["matching_record_count"] == 0
'
run_get "/v1/api/GEOtest/search" "q=ocean"
assert_status "200" "$RESPONSE_STATUS" "unfiltered query"
printf '%s' "$RESPONSE_BODY" | python3 -c '
import json, sys
assert json.load(sys.stdin)["matching_record_count"] == 2
'
for rect in "" "nan,0,0,1" "91,0,0,1" "0,-91,0,1" "0,1,0,1" "1,0,-181,1" "1,0,0,181" "1,,0,1" "1,,0,0,1"; do
  run_get "/v1/api/GEOtest/search" "q=ocean&rect=$rect"
  assert_status "400" "$RESPONSE_STATUS" "invalid rectangle $rect"
done
run_post "/v1/api/GEOtest/search" '{"q":"ocean","rect":[91,0,0,1]}'
assert_status "400" "$RESPONSE_STATUS" "POST invalid rectangle"

run_get "/v1/api/GEOtest/search" "q=ocean&rect=80,-80,-179.123456789,179.987654321&max_hits=1"
assert_status "200" "$RESPONSE_STATUS" "rectangle pagination"
printf '%s' "$RESPONSE_BODY" | python3 -c '
import json, sys
from urllib.parse import parse_qs, urlsplit
d = json.load(sys.stdin)
assert d["matching_record_count"] == 2, d
params = parse_qs(urlsplit(d["links"]["next"]).query)
assert [float(v) for v in params["rect"][0].split(",")] == [80, -80, -179.123456789, 179.987654321], params
'

# A damaged index is an error, and not an empty list.
for file in "$DB_PATH"/GEOtest.*; do cp "$file" "$DB_PATH/BADtest.${file##*.}"; done
rm "$DB_PATH"/BADtest.0*
printf '%s\n' GEOtest BADtest > "$DB_PATH/HALF.vdb"
: > "$DB_PATH/HALF.mdb"
for database in BADtest HALF; do
  run_get "/v1/api/$database/search" "q=ocean&rect=10,-10,175,179"
  assert_status "500" "$RESPONSE_STATUS" "damaged index $database"
  printf '%s' "$RESPONSE_BODY" | grep -q "The database is damaged" || fail "damaged index $database: $RESPONSE_BODY"
done

# The database in the path and the one in the request.
for endpoint in search fetch; do
  run_get "/v1/api/none/$endpoint" "database=GEOtest&q=ocean"
  [ $endpoint = search ] || run_get "/v1/api/none/$endpoint" "database=GEOtest&record_key=0"
  assert_status "400" "$RESPONSE_STATUS" "GET $endpoint with two databases"
  body='{"database":"GEOtest","q":"ocean"}'
  [ $endpoint = search ] || body='{"database":"GEOtest","record_key":"0"}'
  run_post "/v1/api/none/$endpoint" "$body"
  assert_status "400" "$RESPONSE_STATUS" "POST $endpoint with two databases"
done
run_post "/v1/api/GEOtest/search" '{"database":"GEOtest","q":"ocean"}'
assert_status "200" "$RESPONSE_STATUS" "POST search with the same database twice"

# The largest start
for start in 2147483647 2147483600; do
  run_get "/v1/api/GEOtest/search" "q=ocean&start=$start"
  assert_status "200" "$RESPONSE_STATUS" "GET /search start=$start"
  printf '%s' "$RESPONSE_BODY" | python3 -c '
import json, sys
assert json.load(sys.stdin)["links"]["next"] is None
'
done

# Bodies that are too large
big=$(python3 -c 'print("{\"q\":\"" + "a" * 2000000 + "\"}")')
for endpoint in search fetch; do
  run_post "/v1/api/GEOtest/$endpoint" "$big"
  assert_status "413" "$RESPONSE_STATUS" "POST $endpoint, 2 MB"
done

# 3) GET /v1/api/XMLtest/search?q=dust -> matching_record_count > 0
run_get "/v1/api/XMLtest/search" "q=dust"
assert_status "200" "$RESPONSE_STATUS" "GET /search dust"
GET_DUST_COUNT=$(printf '%s' "$RESPONSE_BODY" | python3 -c '
import json, sys
d = json.load(sys.stdin)
print(int(d["matching_record_count"]))
')
[ "$GET_DUST_COUNT" -gt 0 ] || fail "GET /search dust expected matching_record_count > 0"
printf '%s' "$RESPONSE_BODY" | python3 -c '
import json, sys
d = json.load(sys.stdin)
assert d.get("request_id"), d
assert "links" in d and set(d["links"]).issuperset({"next", "prev"}), d
'

# 4) POST /v1/api/XMLtest/search {"q":"dust","request_id":"smoke-post"} -> same count as GET
run_post "/v1/api/XMLtest/search" '{"q":"dust","request_id":"smoke-post","include_url":false,"score_scale":10}'
assert_status "200" "$RESPONSE_STATUS" "POST /search dust"
POST_DUST_COUNT=$(printf '%s' "$RESPONSE_BODY" | python3 -c '
import json, sys
d = json.load(sys.stdin)
print(int(d["matching_record_count"]))
')
[ "$POST_DUST_COUNT" -eq "$GET_DUST_COUNT" ] || fail "POST/GET dust count mismatch ($POST_DUST_COUNT != $GET_DUST_COUNT)"
printf '%s' "$RESPONSE_BODY" | python3 -c '
import json, sys
d = json.load(sys.stdin)
assert d.get("request_id") == "smoke-post", d
assert int(d["max_hits"]) == 50, d
'

# 5) GET /v1/api/XMLtest/search?q=data&start=2&max_hits=1 -> results length 1, start 2
run_get "/v1/api/XMLtest/search" "q=data&start=2&max_hits=1"
assert_status "200" "$RESPONSE_STATUS" "GET /search pagination"
printf '%s' "$RESPONSE_BODY" | python3 -c '
import json, sys
d = json.load(sys.stdin)
assert int(d["start"]) == 2, d
assert len(d["results"]) == 1, d
assert d["links"]["prev"], d
'

# 6) GET /v1/api/search (no database) -> 400
run_get "/v1/api/search" "q=dust"
assert_status "400" "$RESPONSE_STATUS" "GET /search without a database"
printf '%s' "$RESPONSE_BODY" | python3 -c '
import json, sys
d = json.load(sys.stdin)
assert isinstance(d.get("type"), str) and d["type"], d
assert isinstance(d.get("title"), str) and d["title"], d
'

# 7) GET /v1/api/no_such_db/search?q=dust -> 404 problem object
run_get "/v1/api/no_such_db/search" "q=dust"
assert_status "404" "$RESPONSE_STATUS" "GET /search missing database root"
printf '%s' "$RESPONSE_BODY" | python3 -c '
import json, sys
d = json.load(sys.stdin)
assert isinstance(d.get("type"), str) and d["type"], d
assert isinstance(d.get("title"), str) and d["title"], d
'

# 8) GET /v1/api/XMLtest/search with invalid start -> 400 problem
run_get "/v1/api/XMLtest/search" "q=dust&start=0"
assert_status "400" "$RESPONSE_STATUS" "GET /search invalid start"

# 9) GET/POST parity with option flags + byte range fields
run_get "/v1/api/XMLtest/search" "q=data&search_type=advanced&operator=or&rpn=false&infix=true&and_mode=false&synonyms=false&element_set=B&record_syntax=HTML&byte_range=true&start=1&max_hits=1&score_scale=100&include_url=false&include_record_key=false"
assert_status "200" "$RESPONSE_STATUS" "GET /search options parity"
GET_PARITY_COUNT=$(printf '%s' "$RESPONSE_BODY" | python3 -c '
import json, sys
d = json.load(sys.stdin)
assert len(d["results"]) == 1, d
h = d["results"][0]
assert "record_start" in h and "record_end" in h, h
assert "headline" in h, h
print(int(d["matching_record_count"]))
')

run_post "/v1/api/XMLtest/search" '{"q":"data","search_type":"advanced","operator":"or","rpn":false,"infix":true,"and_mode":false,"synonyms":false,"element_set":"B","record_syntax":"HTML","byte_range":true,"start":1,"max_hits":1,"score_scale":100,"include_url":false,"include_record_key":false}'
assert_status "200" "$RESPONSE_STATUS" "POST /search options parity"
POST_PARITY_COUNT=$(printf '%s' "$RESPONSE_BODY" | python3 -c '
import json, sys
d = json.load(sys.stdin)
assert len(d["results"]) == 1, d
h = d["results"][0]
assert "record_start" in h and "record_end" in h, h
assert "headline" in h, h
print(int(d["matching_record_count"]))
')
[ "$POST_PARITY_COUNT" -eq "$GET_PARITY_COUNT" ] || fail "GET/POST parity count mismatch ($GET_PARITY_COUNT != $POST_PARITY_COUNT)"

# 10) Ceiling enforcement from ISEARCH_API_MAX_HITS
run_get_env "/v1/api/XMLtest/search" "q=dust&max_hits=3" "2" ""
assert_status "400" "$RESPONSE_STATUS" "GET /search max_hits ceiling"

# 11) Allowlist enforcement from ISEARCH_API_ALLOWLIST
run_get_env "/v1/api/XMLtest/search" "q=dust" "50" "OtherDb"
assert_status "404" "$RESPONSE_STATUS" "GET /search allowlist denied"

# 12) start_doc/end_doc range honored with pagination metadata
run_get "/v1/api/XMLtest/search" "q=data&start_doc=2&end_doc=2&max_hits=5"
assert_status "200" "$RESPONSE_STATUS" "GET /search start_doc end_doc"
printf '%s' "$RESPONSE_BODY" | python3 -c '
import json, sys
d = json.load(sys.stdin)
assert len(d["results"]) <= 1, d
if d["results"]:
    assert int(d["results"][0]["match_number"]) == 2, d
'

# 13) A book that has changed since it was indexed: "warning"
cp "$ROOT_DIR/data/EPUB/lighthouse.epub" "$DB_PATH/book.epub"
"$ROOT_DIR/bin/Iindex" -d "$DB_PATH/BOOKtest" -t EPUB "$DB_PATH/book.epub" >/dev/null
for changed in no yes; do
  [ "$changed" = no ] || touch -d "+1 hour" "$DB_PATH/book.epub"
  run_get "/v1/api/BOOKtest/search" "q=mackerel"
  assert_status "200" "$RESPONSE_STATUS" "GET /search changed book"
  key=$(printf '%s' "$RESPONSE_BODY" | python3 -c '
import json, sys
hit = json.load(sys.stdin)["results"][0]
assert ("has changed" in hit.get("warning", "")) == (sys.argv[1] == "yes"), hit
print(hit["record_key"])
' "$changed")
  run_get "/v1/api/BOOKtest/fetch" "record_key=$key"
  assert_status "200" "$RESPONSE_STATUS" "GET /fetch changed book"
  printf '%s' "$RESPONSE_BODY" | python3 -c '
import json, sys
d = json.load(sys.stdin)
assert ("has changed" in d.get("warning", "")) == (sys.argv[1] == "yes"), d
' "$changed"
done

echo "PASS: API smoke tests completed successfully."
