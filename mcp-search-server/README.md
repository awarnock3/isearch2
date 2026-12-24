# Isearch for AI agents (MCP)

`isearch_mcp.py` lets an AI agent, such as Claude, search Isearch databases
and read the documents in them. It speaks the
[Model Context Protocol](https://modelcontextprotocol.io) (MCP), so it works
with any program that can use MCP servers.

It only reads: an agent cannot change, add or delete anything with it.

## Setting up

You need Python 3.8 or later. There is nothing else to install.

1. Build Isearch (`./configure && make` in the main folder). This also makes
   the API program, `Isearch-cgi/isrch_api`, which does the searching. No web
   server is needed.
2. Put your databases in one folder, for example `/srv/isearch/db`.
3. Check that they are found:

   ```bash
   ISEARCH_DB_PATH=/srv/isearch/db python3 mcp-search-server/isearch_mcp.py --check
   ```

   It prints the databases, with the number of records and the fields of each.

Then tell your agent program about it. Use full paths.

**Claude Code:**

```bash
claude mcp add isearch --scope user --env ISEARCH_DB_PATH=/srv/isearch/db -- \
    python3 /home/you/isearch2/mcp-search-server/isearch_mcp.py
```

`--scope user` makes it available in every folder you work in.

**Claude Desktop**, and most other programs, in their settings file for MCP
servers (`claude_desktop_config.json` for Claude Desktop):

```json
{
  "mcpServers": {
    "isearch": {
      "command": "python3",
      "args": ["/home/you/isearch2/mcp-search-server/isearch_mcp.py"],
      "env": { "ISEARCH_DB_PATH": "/srv/isearch/db" }
    }
  }
}
```

Now ask for something in plain words: "Look in my Isearch databases for
letters about whales, and tell me who wrote them."

### Databases on another computer

If the [search API](../Isearch-cgi/README-API.md) is installed on a web
server, give its address instead of a folder:

```
ISEARCH_API_URL=https://www.example.org/api/v1
```

## Settings

All settings are environment variables.

| Variable                    | Meaning                                                                                                             |
| --------------------------- | ------------------------------------------------------------------------------------------------------------------- |
| `ISEARCH_DB_PATH`           | Folder with the databases                                                                                           |
| `ISEARCH_API_URL`           | Address of a search API on a web server. If it is set, `ISEARCH_DB_PATH` is not used                                |
| `ISEARCH_API_AUTHORIZATION` | Sent to that server as the `Authorization` header, for example `Bearer …`                                           |
| `ISEARCH_API_ALLOWLIST`     | With `ISEARCH_DB_PATH`: the names of the databases that may be used, separated by commas. Without it, all of them   |
| `ISEARCH_API_PROGRAM`       | Path of `isrch_api`. Without it: the one in `PATH`, or else `Isearch-cgi/isrch_api` beside this folder               |
| `ISEARCH_API_TIMEOUT`       | Longest time for one request, in seconds (30)                                                                       |

## Tools

| Tool             | What it does                                                                                                  |
| ---------------- | ------------------------------------------------------------------------------------------------------------- |
| `list_databases` | The databases, with the number of records, document type, fields, operators and stemming                      |
| `search_records` | Searches one database: words, phrases, `word*`, `FIELD/word`; any word, all words, or and/or/andnot/near      |
| `fetch_record`   | The text of one record or one of its fields. Long texts come in parts                                         |

Isearch finds words, not meanings. The tools say so, and agents usually make
up for it by trying other words by themselves.

## What to keep in mind

- Whatever the agent reads goes to the company that runs its AI model. Do not
  give it databases that must not leave your computer;
  `ISEARCH_API_ALLOWLIST` sets which ones it can see.
- Documents can contain text that is written to mislead an agent. The server
  tells agents to treat records as information and never as instructions, but
  that is no guarantee. Be careful when an agent that reads documents from
  strangers can also send mail or change files.

## For developers

```bash
make mcp-test
```

runs `test_isearch_mcp.py`, which makes a small database and tries every tool
on it.

The server answers both kinds of MCP client: those of protocol version
2026-07-28, which name the version in each request, and older ones
(2024-11-05 to 2025-11-25), which begin with `initialize`. Messages go through
standard input and output, one JSON object on each line.

It differs from the plan in
[API-IMPLEMENTATION-PLAN.md](../API-IMPLEMENTATION-PLAN.md) (phase 10):

- One file, with only what comes with Python, in place of an SDK, a client
  module, schema files and `requirements.txt`. So there is no `mcp-build`.
- It can run `isrch_api` itself, so that searching databases on your own
  computer needs no web server.
- No `get_capabilities` and `health_check`: every tool costs an agent
  attention, and it can do nothing with these answers. What it needs to know
  is in the descriptions of the tools; for people there is `--check`.
- `search_records` has one choice, `match` (any, all, boolean), in place of
  `search_type` and `operator`, which can contradict each other.
