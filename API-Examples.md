# Isearch API Examples

The guide is [API-User-Guide.md](API-User-Guide.md). These use a database
`XMLtest`; the first one shows what your server has.

## The server

```bash
curl -sS http://localhost/api/v1/databases
curl -sS http://localhost/api/v1/capabilities
curl -sS http://localhost/api/v1/health
```

## Search (GET)

```bash
curl -sS 'http://localhost/api/v1/XMLtest/search?q=dust'
curl -sS 'http://localhost/api/v1/XMLtest/search?q=dust+wind&operator=and'
curl -sS 'http://localhost/api/v1/XMLtest/search?q=%22satellite+images%22'
curl -sS 'http://localhost/api/v1/XMLtest/search?q=TITLE/dust&element_set=TITLE'
curl -sS 'http://localhost/api/v1/XMLtest/search?q=(dust+or+wind)+andnot+ice&search_type=boolean'
curl -sS 'http://localhost/api/v1/XMLtest/search?q=data&start=3&max_hits=2'
```

## Search (POST)

```bash
curl -sS -X POST http://localhost/api/v1/XMLtest/search \
  -H 'Content-Type: application/json' -d '{"q": "dust"}' | jq
curl -sS -X POST http://localhost/api/v1/XMLtest/search \
  -H 'Content-Type: application/json' \
  -d '{"operator": "and", "terms": [{"term": "dust"}, {"term": "California", "field": "TITLE"}]}' | jq
```

## Fetch

Use a `record_key` from a search.

```bash
curl -sS 'http://localhost/api/v1/XMLtest/fetch?record_key=10'
curl -sS -X POST http://localhost/api/v1/XMLtest/fetch \
  -H 'Content-Type: application/json' -d '{"record_key": "10", "element_set": "B"}' | jq
```
