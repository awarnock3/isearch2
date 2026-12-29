---
type: "query"
date: "2026-11-17T19:29:44.017296+00:00"
question: "Why does ParseEntry connect USMARC Record Parsing to DIF Field Normalization?"
contributor: "graphify"
outcome: "useful"
source_nodes: ["ParseEntry", "field", "DIF::atom()"]
---

# Q: Why does ParseEntry connect USMARC Record Parsing to DIF Field Normalization?

## Answer

Expanded from original query via vocab: [parse, entry, usmarc, record, dif, field, atom]. The undirected path is ParseEntry --defines [EXTRACTED]--> field <--calls [INFERRED 0.85]-- DIF::atom(). ParseEntry is in usmarc.cxx at L39 and defines the field member at L41; DIF::atom() is in dif.cxx at L836, and the inferred calls edge is at dif.cxx L841. Thus field is the graph bridge between the two communities, but the cross-community call is inferred, not a confirmed call.

## Outcome

- Signal: useful

## Source Nodes

- ParseEntry
- field
- DIF::atom()