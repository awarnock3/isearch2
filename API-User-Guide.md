# Isearch HTTP API — User's Guide

This guide covers every endpoint of the Isearch v1 HTTP API.
No configuration or deployment knowledge is required; these are purely usage
instructions for anyone calling the API with `curl` or another HTTP client.

---

## Contents

1. [Base URL and Conventions](#1-base-url-and-conventions)
2. [Common Headers](#2-common-headers)
3. [Error Responses](#3-error-responses)
4. [Endpoint: Health Check — `GET /api/v1/health`](#4-endpoint-health-check)
5. [Endpoint: Capabilities — `GET /api/v1/capabilities`](#5-endpoint-capabilities)
6. [Endpoint: List Databases — `GET /api/v1/databases`](#6-endpoint-list-databases)
7. [Endpoint: Fetch Record — `GET /POST /api/v1/{database}/fetch`](#7-endpoint-fetch-record)
8. [Endpoint: Search (GET) — `GET /api/v1/search`](#8-endpoint-search-get)
9. [Endpoint: Search (POST) — `POST /api/v1/search`](#9-endpoint-search-post)
10. [Search Parameters Reference](#10-search-parameters-reference)
11. [Search Response Reference](#11-search-response-reference)
12. [Pagination](#12-pagination)
13. [HTTP Status Codes](#13-http-status-codes)

---

## 1. Base URL and Conventions

All endpoints are under the versioned base path:

```
/api/v1
```

Substitute your server's scheme, host, and (if applicable) port. Examples
throughout this guide use `http://localhost` as a placeholder:

```
http://localhost/api/v1/search
http://localhost/api/v1/health
```

`/v1/api` works as well as `/api/v1`. For a search, the database can also be
in the path: `/api/v1/XMLtest/search?q=dust` is the same as
`/api/v1/search?database=XMLtest&q=dust`. If a request names the database in both
places, the names have to be the same; otherwise the answer is `400`.

**Media types**

| Direction           | Content-Type                              |
| ------------------- | ----------------------------------------- |
| Success responses   | `application/json; charset=utf-8`         |
| Error responses     | `application/problem+json; charset=utf-8` |
| POST request bodies | `application/json` (required)             |

The API is read-only and requires no authentication.

---

## 2. Common Headers

### Request headers

| Header                           | When required      | Notes                                                    |
| -------------------------------- | ------------------ | -------------------------------------------------------- |
| `Content-Type: application/json` | POST requests only | Required; returns `415` if missing or wrong              |
| `Accept: application/json`       | Optional           | Omit or set to `*/*` to accept the default JSON response |

### Response headers

| Header          | Description                                                                       |
| --------------- | --------------------------------------------------------------------------------- |
| `X-Request-Id`  | Correlation identifier assigned to the request. Quote this when reporting issues. |
| `Cache-Control` | Cache policy (typically `no-store`).                                              |

---

## 3. Error Responses

All errors are returned as [RFC 9457 Problem Details](https://www.rfc-editor.org/rfc/rfc9457)
with `Content-Type: application/problem+json`.

**Error response structure**

```json
{
  "type":     "https://isearch.invalid/problems/invalid-request",
  "title":    "Invalid request parameters",
  "status":   400,
  "detail":   "Missing required parameter: database"
}
```

| Field      | Type         | Description                                         |
| ---------- | ------------ | --------------------------------------------------- |
| `type`     | string (URI) | Machine-readable error category                     |
| `title`    | string       | Short human-readable summary                        |
| `status`   | integer      | HTTP status code                                    |
| `detail`   | string       | (Optional) Specific explanation for this occurrence |

---

## 4. Endpoint: Health Check

```
GET /api/v1/health
```

Returns liveness information. Use this to confirm the service is running before
issuing search requests.

### Request

No parameters.

```bash
curl -s http://localhost/api/v1/health
```

### Response `200 OK`

```json
{
  "status": "ok",
  "version": "1"
}
```

| Field     | Type   | Description                               |
| --------- | ------ | ----------------------------------------- |
| `status`  | string | Always `"ok"` when the service is healthy |
| `version` | string | API service version string                |

---

## 5. Endpoint: Capabilities

```
GET /api/v1/capabilities
```

Returns the query modes, operators, element sets, record syntaxes, and
configured limits supported by this installation. Consult this endpoint before
building queries so you know the available options and the `max_hits` ceiling.

### Request

No parameters.

```bash
curl -s http://localhost/api/v1/capabilities
```

### Response `200 OK`

```json
{
  "api_version": "1",
  "search_types": ["simple", "advanced", "boolean"],
  "operators": ["or", "and", "andnot", "near"],
  "defaults": {
    "search_type": "simple",
    "operator": "or",
    "element_set": "B",
    "record_syntax": "HTML",
    "start": 1,
    "max_hits": 50,
    "score_scale": 100
  },
  "limits": {
    "max_hits_ceiling": 200
  },
  "element_sets": ["B", "F", "S"],
  "record_syntaxes": ["HTML", "SUTRS"]
}
```

| Field                     | Type    | Description                                     |
| ------------------------- | ------- | ----------------------------------------------- |
| `api_version`             | string  | Version of the API                              |
| `search_types`            | array   | Supported `search_type` values                  |
| `operators`               | array   | `operator` values; not every database has `near` |
| `defaults`                | object  | Default values used when parameters are omitted |
| `limits.max_hits_ceiling` | integer | Maximum value accepted for `max_hits`           |
| `element_sets`            | array   | Valid `element_set` codes                       |
| `record_syntaxes`         | array   | Valid `record_syntax` values                    |

---

## 6. Endpoint: List Databases

```
GET /api/v1/databases
```

Returns the database names that are available for searching.
Use these names as the `database` parameter in search requests.

### Request

No parameters.

```bash
curl -s http://localhost/api/v1/databases
```

### Response `200 OK`

```json
{
  "databases": [
    { "name": "FullCollection" },
    {
      "name": "XMLtest",
      "doctype": "SGMLNORM",
      "total_records": 5,
      "fields": ["HTML", "HEAD", "TITLE", "BODY", "H1", "A@HREF"],
      "field_types": {"HTML": "TEXT", "HEAD": "TEXT", "TITLE": "TEXT", "BODY": "TEXT", "H1": "TEXT", "A@HREF": "TEXT"},
      "operators": ["or", "and", "andnot"],
      "stemming": false
    }
  ]
}
```

| Field                       | Type             | Description                                                       |
| --------------------------- | ---------------- | ----------------------------------------------------------------- |
| `databases[].name`          | string           | Database name, for the `database` parameter                       |
| `databases[].doctype`       | string           | The database's global document type; left out if it has none      |
| `databases[].total_records` | integer          | Number of records                                                 |
| `databases[].fields`        | array of strings | Names of the fields that can be searched; empty if there are none |
| `databases[].field_types`   | object           | Field names mapped to indexed types, such as `TEXT`, `NUM`, `DATE`, `DATE-RANGE`, `GPOLY`, and `CODE` for words such as `US`, none of which is ignored. An unspecified type is reported as `TEXT`. |
| `databases[].operators`     | array of strings | The operators it has: `near` only if it was made with `Iindex -engine fts5` |
| `databases[].stemming`      | boolean          | `true` if a word also finds its other forms ("act" and "acts"), unless it is in quotes. The database was made with `Iindex -stem` |

A database that is empty or cannot be opened has only a `name`.

A virtual database is a `.vdb` file with the names of several databases. It is in
the list too, or only its `name` if one of its constituents is missing. Its
`fields` and `field_types` have the fields of all its constituents, each name
once. If a field has different types in them, the type is that of the first
constituent that has the field.

If the server sets `ISEARCH_API_ALLOWLIST`, only the databases on that list
are returned, and only those can be searched or fetched from.

---

## 7. Endpoint: Fetch Record

```
GET  /api/v1/{database}/fetch
POST /api/v1/{database}/fetch
```

Retrieves the full rendered content of a single indexed record using its
`record_key`, exactly as it appears in `SearchHit.record_key` in a search
response. Use this to display a complete document without needing to go back
to the source file system.

Some document types have more element sets than `F`, `B` and `S`, such as the claims of
a patent with `CLM`. `TUTORIAL.md` names them. The name of a field is an element set
too, and several can be given with commas: `TTL,ISD`.

### Parameters

| Parameter       | Required | Default | Description                                                                                                  |
| --------------- | -------- | ------- | ------------------------------------------------------------------------------------------------------------ |
| `record_key`    | **Yes**  | —       | Record key from a `SearchHit.record_key` field.                                                              |
| `element_set`   | No       | `F`     | Element set controlling which fields are rendered. `F` returns the full record; `B` returns a brief summary. |
| `record_syntax` | No       | `SUTRS` | Presentation format for the JSON `content` field: `HTML` or `SUTRS`.                                        |
| `request_id`    | No       | —       | (POST only) Caller-supplied correlation ID, returned as-is in the response.                                  |

### GET example

```bash
curl -s "http://localhost/api/v1/XMLtest/fetch?record_key=3160533"
```

With optional controls:

```bash
curl -s "http://localhost/api/v1/XMLtest/fetch?\
record_key=3160533\
&element_set=F\
&record_syntax=SUTRS"
```

### POST example

```bash
curl -s -X POST http://localhost/api/v1/XMLtest/fetch \
  -H "Content-Type: application/json" \
  -d '{
    "record_key": "3160533",
    "element_set": "F",
    "record_syntax": "SUTRS"
  }'
```

### Response `200 OK`

```json
{
  "record_key": "3160533",
  "database": "XMLtest",
  "filename": "dust.xml",
  "content": "Identification_Information:\n  Citation:\n    Citation_Information: ..."
}
```

| Field        | Type   | Description                                             |
| ------------ | ------ | ------------------------------------------------------- |
| `record_key` | string | The record key that was fetched.                        |
| `database`   | string | The database that was queried.                          |
| `filename`   | string | Source file name for the record.                        |
| `content`    | string | Full rendered content in the requested `record_syntax`. |
| `warning`    | string | Only there if the content is outdated: the book, Word document or BibTeX file has changed since it was indexed, or is gone. |

> **Tip:** Take the key from a search result as it is. In a GET request,
> URL-encode it.

---

## 8. Endpoint: Search (GET)

```
GET /api/v1/search
```

Executes a search using query-string parameters. This is the simplest form and
works well from a browser address bar, shell scripts, and quick `curl` tests.

### Minimal example

```bash
curl -s "http://localhost/api/v1/search?database=XMLtest&q=dust"
```

### Full example with all optional parameters

```bash
curl -s "http://localhost/api/v1/search?\
database=XMLtest\
&q=dust+storm\
&search_type=simple\
&operator=and\
&element_set=B\
&record_syntax=HTML\
&start=1\
&max_hits=10\
&include_url=true\
&include_headline=true\
&include_record_key=true\
&score_scale=100"
```

### Structured-term example (GET)

When you need per-term field targeting, weights, or phrase flags, supply
`term`, `field`, `weight`, and `phrase` as repeated parameters. The second
`field` belongs to the second `term`, and so on, so give an empty one
(`field=`) for a term without a field. Or number them from 1:
`TERM_1`, `FIELD_1`, `WEIGHT_1`, `PHRASE_1`, `TERM_2`, ...

```bash
# Two terms: "dust" in BODY (weight 3) AND "storm" as a phrase in TITLE (weight 2)
curl -s "http://localhost/api/v1/search?\
database=XMLtest\
&search_type=boolean\
&operator=and\
&term=dust&field=BODY&weight=3&phrase=false\
&term=storm&field=TITLE&weight=2&phrase=true"
```

---

## 9. Endpoint: Search (POST)

```
POST /api/v1/search
Content-Type: application/json
```

Accepts the same search parameters as the GET form but as a JSON request body.
Use POST when:

- The query string would be impractically long (many terms).
- You are passing structured `terms` arrays with field/weight/phrase per term.
- Your HTTP client or proxy imposes URL-length limits.

### Minimal example

```bash
curl -s -X POST http://localhost/api/v1/search \
  -H "Content-Type: application/json" \
  -d '{"database": "XMLtest", "q": "dust"}'
```

### Simple query with result controls

```bash
curl -s -X POST http://localhost/api/v1/search \
  -H "Content-Type: application/json" \
  -d '{
    "database": "XMLtest",
    "q": "dust",
    "search_type": "simple",
    "operator": "or",
    "start": 1,
    "max_hits": 5,
    "include_url": true,
    "include_headline": true,
    "include_record_key": true,
    "score_scale": 100
  }'
```

### Boolean query with structured terms array

```bash
curl -s -X POST http://localhost/api/v1/search \
  -H "Content-Type: application/json" \
  -d '{
    "database": "XMLtest",
    "search_type": "boolean",
    "operator": "and",
    "terms": [
      { "term": "dust",  "field": "BODY",  "weight": "3", "phrase": false },
      { "term": "storm", "field": "TITLE", "weight": "2", "phrase": true  }
    ],
    "element_set": "B",
    "start": 1,
    "max_hits": 10,
    "include_url": true,
    "include_headline": true,
    "include_record_key": true,
    "score_scale": 100
  }'
```

---

## 10. Search Parameters Reference

All parameters apply to both GET (query-string) and POST (JSON body) unless
noted otherwise.

### Required

| Parameter  | Type   | Description                                                                       |
| ---------- | ------ | --------------------------------------------------------------------------------- |
| `database` | string | Database root/stem to search. Use `GET /api/v1/databases` to see available names. |

### Query semantics

| Parameter     | Type   | Default  | Description                                                                   |
| ------------- | ------ | -------- | ----------------------------------------------------------------------------- |
| `q`           | string | —        | Free-text query string, interpreted according to `search_type`.               |
| `search_type` | enum   | `simple` | Query parser mode: `simple`, `advanced`, or `boolean`.                        |
| `operator`    | enum   | `or`     | How to combine several words or terms: `and`, `or`, `andnot` or `near`. |

#### `search_type` values

| Value      | Behavior                                                                       |
| ---------- | ------------------------------------------------------------------------------ |
| `simple`   | Default free-text ranking search. Terms are tokenized and ranked by relevance. |
| `advanced` | The same, but `and`, `or`, `andnot` and parentheses in `q` are operators.     |
| `boolean`  | Always read as a boolean query. Two words with nothing between them mean `and`. A query that is not complete gives status `422` with a message that says what is wrong. |

#### `operator` values

| Value    | Behavior                                                          |
| -------- | ----------------------------------------------------------------- |
| `or`     | Match records containing any of the terms (broadest).             |
| `and`    | Match records containing all of the terms.                        |
| `andnot` | Match records containing the first term but not subsequent terms. |
| `near`   | Match records with the terms at most 10 words apart, in any order. Only for databases that were made with `Iindex -engine fts5`; with others the answer is status `422`. |

`operator` is put between the entries of `terms`, and between the words of
`q` that have no operator of their own. In all three types `q` can have
fields (`TITLE/dust`), phrases (`"dust storm"`), a `*` at the end of a word,
and weights (`dust:3`), as in [TUTORIAL.md](TUTORIAL.md#searching). In an
`advanced` or `boolean` search `near/3` asks for at most 3 words between the
two.

### Structured terms (for targeted field searches)

Use these when you need per-term field, weight, or phrase-match control.
In a GET request, supply each as a repeated parameter; in a POST body, use the
`terms` array.

**GET form** (repeated, aligned by position)

| Parameter | Type               | Description                                                                                |
| --------- | ------------------ | ------------------------------------------------------------------------------------------ |
| `term`    | string (repeated)  | A single search term.                                                                      |
| `field`   | string (repeated)  | Field to search for the aligned `term` (e.g., `BODY`, `TITLE`). Omit to search all fields. |
| `weight`  | string (repeated)  | Numeric weight/boost for the aligned `term`.                                               |
| `phrase`  | boolean (repeated) | `true` to treat the aligned `term` as a phrase; `false` for a word. Default `false`.       |

**POST form** (`terms` array — each element is a `SearchTerm` object)

| Field    | Type    | Required | Description                               |
| -------- | ------- | -------- | ----------------------------------------- |
| `term`   | string  | **Yes**  | The search term text.                     |
| `field`  | string  | No       | Field to search (e.g., `BODY`, `TITLE`).  |
| `weight` | string  | No       | Numeric weight/boost.                     |
| `phrase` | boolean | No       | `true` for phrase match. Default `false`. |

> **Note:** Give either `q` or `terms`. If a request has both, `terms` is ignored.

### Result controls

| Parameter            | Type    | Default | Min | Max            | Description                                                                                                                              |
| -------------------- | ------- | ------- | --- | -------------- | ---------------------------------------------------------------------------------------------------------------------------------------- |
| `start`              | integer | `1`     | `1` | —              | First result to return (1-based). Used for pagination.                                                                                   |
| `max_hits`           | integer | `50`    | `1` | server ceiling | Maximum number of results to return. The server-enforced ceiling is reported by `GET /api/v1/capabilities` as `limits.max_hits_ceiling`. |
| `element_set`        | string  | `B`     | —   | —              | Record presentation element set code. Available values listed in capabilities.                                                           |
| `record_syntax`      | enum    | `HTML`  | —   | —              | Format of `headline`. With `HTML`, characters such as `<` in plain text are codes (`&lt;`), and it can go into a web page; ask for `TEXT` to get them as they are. The API also accepts `TEXT`, `USMARC`, `SGML`, `XML` and `GRS-1`, as far as the document type has them.            |
| `include_url`        | boolean | `true`  | —   | —              | Fill in `url` in each result hit.                                                                                                        |
| `include_headline`   | boolean | `true`  | —   | —              | Fill in `headline` in each result hit.                                                                                                   |
| `include_record_key` | boolean | `true`  | —   | —              | Fill in `record_key` in each result hit.                                                                                                 |
| `score_scale`        | integer | `100`   | `1` | —              | Scale factor for relevance scores. The top-ranked result scores `score_scale`; all others are scaled proportionally.                     |

### Other options

| Parameter               | Type    | Description                                                                                          |
| ----------------------- | ------- | ---------------------------------------------------------------------------------------------------- |
| `infix`                 | boolean | Read `q` as a query with operators and parentheses, whatever the `search_type`.                      |
| `rpn`                   | boolean | Read `q` with each operator after its operands: `dust storm and`.                                    |
| `and_mode`              | boolean | All words must be in a record. For `simple` searches; the same as `operator=and`.                    |
| `synonyms`              | boolean | Also look for the synonyms given when the database was indexed.                                      |
| `byte_range`            | boolean | Add `record_start` and `record_end`, the place of the record in its file, to each hit.               |
| `start_doc`, `end_doc`  | integer | First and last result to return. Used instead of `start`; both `links` are then `null`.              |
| `doc_type_option`       | string  | Option for the document type; can be repeated. In a POST body, an array `doc_type_options`.          |
| `rect`                  | four numbers | Geographic overlap filter, ANDed with the query. GET: `rect=north,south,west,east`; POST: `"rect":[north,south,west,east]`. |

Only one of `infix`, `rpn` and `and_mode` can be true.

`rect` uses degrees: latitudes must be between -90 and 90, longitudes between
-180 and 180, and north must be at least south. West greater than east denotes
an area crossing the antimeridian. Invalid rectangles return `400`; a query
(`q` or `terms`) is still required. `rect` searches all area fields and returns
records whose area overlaps it. Before this change, `rect` was accepted but
ignored.

Use `/databases` to discover field types before constructing typed queries.
Examples of `q` values include FGDC `westbc/<-75`, ISO19115 `dateStamp/2020`,
and `bounding/RECT{50 40 -80 -70}` for an FGDC area. `NUM` fields accept
comparisons and ranges such as `>=7.5` and `7..10`; `DATE` and `DATE-RANGE`
fields accept dates and ranges such as `2020-05` and `1985..1990`. `GPOLY`
fields accept `RECT{north south west east}`. URL-encode these expressions in
GET requests. See [Numbers, dates and areas](TUTORIAL.md#numbers-dates-and-areas)
for the complete syntax.

```bash
curl -G 'http://localhost/api/v1/MAPS/search' \
  --data-urlencode 'q=westbc/<-75' --data-urlencode 'rect=50,40,-80,-70'
curl -X POST 'http://localhost/api/v1/GEO/search' \
  -H 'Content-Type: application/json' \
  -d '{"q":"dateStamp/2020","rect":[50,40,-80,-70]}'
```

### Optional correlation

| Parameter    | Type   | Description                                                                                         |
| ------------ | ------ | --------------------------------------------------------------------------------------------------- |
| `request_id` | string | Caller-supplied correlation ID.                  Returned as-is in the response `request_id` field. |

---

## 11. Search Response Reference

A successful `200 OK` search response has the following structure:

```json
{
  "request_id": "req-1798045083-1",
  "database": "XMLtest",
  "search_type": "simple",
  "matching_record_count": 3,
  "total_retrieved": 3,
  "interpreted_query": "dust",
  "total_database_records": 5,
  "query_time_seconds": 0,
  "start": 1,
  "max_hits": 5,
  "results": [
    {
      "match_number": 1,
      "score": 100,
      "filename": "dust.xml",
      "headline": "Dust storm updates for the region",
      "record_key": "3160533",
      "url": "/data/dust.xml"
    },
    {
      "match_number": 2,
      "score": 84,
      "filename": "goes_9_conus.xml",
      "headline": "Weather satellite imagery and dust transport",
      "record_key": "5292685",
      "url": null
    }
  ],
  "links": {
    "next": null,
    "prev": null
  }
}
```

### Top-level fields

| Field                    | Type    | Description                                                   |
| ------------------------ | ------- | ------------------------------------------------------------- |
| `request_id`             | string  | Correlation ID (server-generated unless you supplied one).    |
| `database`               | string  | Database that was searched.                                   |
| `search_type`            | string  | Effective `search_type` used.                                 |
| `matching_record_count`  | integer | Total records in the database that matched the query.         |
| `total_retrieved`        | integer | Number of records returned in this response page.             |
| `interpreted_query`      | string  | The query as understood by the engine (useful for debugging). |
| `total_database_records` | integer | Total records in the database (matched or not).               |
| `query_time_seconds`     | number  | Time the engine spent executing the query, in whole seconds.  |
| `start`                  | integer | First result position returned (1-based).                     |
| `max_hits`               | integer | Effective `max_hits` used.                                    |
| `warnings`               | array   | Only there if something is wrong with the query: see below.   |
| `results`                | array   | Array of `SearchHit` objects (see below).                     |
| `links`                  | object  | Pagination links (see [Pagination](#12-pagination)).          |

### Warnings about the query

`warnings` has one or more texts for the user, in English. They tell why a query
finds nothing, or less than expected:

| Query | Text |
| ----- | ---- |
| `titel/dust` | `Field TITEL not present in this index.` |
| `price/cheap` | `Field PRICE has numbers, and "cheap" is none. Examples: 7.5, >=7.5, 7..10` |
| `RECT{1 2 3}` | `"RECT{1 2 3}" is no area. It has to be RECT{north south west east}, in degrees.` |
| `the` | `The query has only very common words, or single letters or digits. They are not searched for.` |

There can be results as well, as for `dust titel/storm`. In a virtual database, a
text is there only if it is true for all of its databases. If a word is simply in
no record, there is no warning.

### SearchHit fields

| Field          | Type         | Description                                                                                    |
| -------------- | ------------ | ---------------------------------------------------------------------------------------------- |
| `match_number` | integer      | Rank position (1 = best match).                                                                |
| `score`        | integer      | Relevance score, scaled to `score_scale`.                                                      |
| `filename`     | string       | Source file name for this record.                                                              |
| `headline`     | string       | The brief record: the title, or else the file name. Empty if `include_headline=false`.         |
| `record_key`   | string       | Key of the record, for `fetch`. It can change when the database is indexed again. In a virtual database, a number and a colon can be in front, as in `1:249`: send all of it to `fetch`. Empty if `include_record_key=false`. |
| `url`          | string (URI) | Path of the document on this web server, or `null` if it is not below the document root or `include_url=false`. |
| `warning`      | string       | Only there if the text is outdated, as for [fetch](#7-endpoint-fetch-record). |

---

## 12. Pagination

Large result sets can be paged using `start` and `max_hits`.

- `start` is **1-based**: the first result is `start=1`.
- `max_hits` controls the page size.
- The response `links.next` and `links.prev` fields contain ready-made URLs you
  can follow directly, or `null` when there is no further page in that direction.

### Example: page through results 10 at a time

**Page 1**

```bash
curl -s "http://localhost/api/v1/search?database=XMLtest&q=dust&start=1&max_hits=10"
```

**Page 2** (if `matching_record_count > 10`)

```bash
curl -s "http://localhost/api/v1/search?database=XMLtest&q=dust&start=11&max_hits=10"
```

Or follow the `links.next` URL directly:

```bash
NEXT=$(curl -s "http://localhost/api/v1/search?database=XMLtest&q=dust&start=1&max_hits=10" \
       | python3 -c "import sys,json; print(json.load(sys.stdin)['links']['next'] or '')")
[ -n "$NEXT" ] && curl -s "http://localhost${NEXT}"
```

---

## 13. HTTP Status Codes

| Status                       | Meaning                | Likely cause                                                                               |
| ---------------------------- | ---------------------- | ------------------------------------------------------------------------------------------ |
| `200 OK`                     | Success                | Request was valid and search completed.                                                    |
| `400 Bad Request`            | Invalid parameters     | Missing `database`, or two different ones; parameter value out of range; or an **unknown parameter name** (e.g. `max_hist` instead of `max_hits`). |
| `404 Not Found`              | Unknown resource       | The `database` name does not exist or is not accessible; an unrecognized endpoint path; or, for `fetch`, a record that is not there or whose file was deleted. |
| `406 Not Acceptable`         | Accept header mismatch | Your `Accept` header asks for `application/problem+json` and not for `application/json`.   |
| `413 Content Too Large`      | Request too large      | The body of the POST request has more than 1 MB, or than the limit that the server sets.   |
| `415 Unsupported Media Type` | Wrong content type     | POST body sent without `Content-Type: application/json`.                                   |
| `422 Unprocessable Entity`   | Query parse failure    | The query could not be read, or uses `near` and the database does not have it.             |
| `500 Internal Server Error`  | Engine failure         | A file of the database is missing or damaged (`detail` says so), or another error inside the search engine. |

All error responses include a `Problem` document (see [Error Responses](#3-error-responses)).
