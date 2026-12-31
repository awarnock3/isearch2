#!/usr/bin/env bash
set -euo pipefail

# Iindex replaces existing databases unless -a is supplied. Review before running.
INDEXER="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)/bin/Iindex"
COLLECTIONS=/data/collections
DB=/data/db

mkdir -p "$DB"/{bibtex,csv,docx,epub,html,json,jsonl,markdown,sgmlnorm,simple,usmarc,xml}

echo "Indexing BIBTEX"
"$INDEXER" -d "$DB/bibtex/bibtex" -t BIBTEX "$COLLECTIONS/bibtex/*.bib"

echo "Indexing CSV"
"$INDEXER" -d "$DB/csv/Artificial_Intelligence_Subject-Based_Resources_20251211_387" -t CSV "$COLLECTIONS/csv/Artificial_Intelligence_Subject-Based_Resources_20251211_387.csv"
"$INDEXER" -d "$DB/csv/Rehabs_of_Vacant_Buildings" -t CSV "$COLLECTIONS/csv/Rehabs_of_Vacant_Buildings.csv"

echo "Indexing DOCX"
"$INDEXER" -d "$DB/docx/docxcorp" -t DOCX "$COLLECTIONS"/docx/docxcorp/*.docx

echo "Indexing EPUB"
"$INDEXER" -d "$DB/epub/gutenberg_epubs" -t EPUB "$COLLECTIONS"/epub/*.epub

echo "Indexing FGDC"
"$INDEXER" -d "$DB/xml/fgdc" -t FGDC "$COLLECTIONS"/xml/ERDDAP/fgdc/*.xml

echo "Indexing HTML"
"$INDEXER" -d "$DB/html/isearch-docs" -t HTML -r "$COLLECTIONS"/html

echo "Indexing ISO19115"
"$INDEXER" -d "$DB/xml/iso19115" -t ISO19115 "$COLLECTIONS"/xml/ERDDAP/iso19115/*.xml

echo "Indexing JSON"
"$INDEXER" -d "$DB/json/json" -t JSON "$COLLECTIONS"/json/*.json

echo "Indexing JSONL"
"$INDEXER" -d "$DB/jsonl/arcsecs-research_reports" -t JSONL "$COLLECTIONS/jsonl/arcsecs-research_reports.jsonl"
"$INDEXER" -d "$DB/jsonl/arcsecs-scientific_papers" -t JSONL "$COLLECTIONS/jsonl/arcsecs-scientific_papers.jsonl"

echo "Indexing Markdown"
"$INDEXER" -d "$DB/markdown/markdown-corpus-master" -t MARKDOWN "$COLLECTIONS"/markdown/*.md

echo "Indexing SIMPLE"
"$INDEXER" -d "$DB/txt/tl2-data-v1.2-txt" -t SIMPLE "$COLLECTIONS"/txt/tl2-data-v1.2/*.txt

echo "Indexing TAXON"
"$INDEXER" -d "$DB/xml/tl2-data-v1.2-taxon" -t TAXON "$COLLECTIONS"/xml/tl2-data-v1.2/*.xml

echo "Indexing USMARC"
"$INDEXER" -d "$DB/usmarc/usmarc" -t USMARC "$COLLECTIONS"/usmarc/*.mrc

echo "Indexing XMLNORM"
"$INDEXER" -d "$DB/xml/tl2-data-v1.2-xml" -t XMLNORM "$COLLECTIONS"/xml/tl2-data-v1.2/examples/*.xml
