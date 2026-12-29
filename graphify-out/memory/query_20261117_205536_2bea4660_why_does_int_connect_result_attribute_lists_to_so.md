---
type: "query"
date: "2026-11-17T20:55:36.777218+00:00"
question: "Why does INT connect Result Attribute Lists to so many communities?"
contributor: "graphify"
outcome: "useful"
source_nodes: ["INT", "StrCaseCmp()", "WriteHttpHeader()", "DOCTYPE::ParseWords()"]
---

# Q: Why does INT connect Result Attribute Lists to so many communities?

## Answer

Expanded from original query via vocab: [int, result, attribute, list]. In the graph, INT is at src/gdt.h:L59 and belongs to Result Attribute Lists. It has 196 connections to 196 distinct neighboring nodes spanning 54 neighboring communities; 195 edges are EXTRACTED references and one is the containing gdt.h edge. Examples include StrCaseCmp() (src/string.cxx:L1328), WriteHttpHeader() (Isearch-cgi/api_response.cxx:L52), and DOCTYPE::ParseWords() (doctype/doctype.cxx:L81). This makes INT a cross-community type-reference hub, not evidence of calls or runtime control flow.

## Outcome

- Signal: useful

## Source Nodes

- INT
- StrCaseCmp()
- WriteHttpHeader()
- DOCTYPE::ParseWords()