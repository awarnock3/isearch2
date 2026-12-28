# Graph Report - Isearch2  (2026-11-17)

## Corpus Check
- 145 files · ~238,726 words
- Verdict: corpus is large enough that graph structure adds value.

## Summary
- 1983 nodes · 4565 edges · 129 communities (101 shown, 28 thin omitted)
- Extraction: 96% EXTRACTED · 4% INFERRED · 0% AMBIGUOUS · INFERRED: 175 edges (avg confidence: 0.85)
- Token cost: 0 input · 0 output

## Community Hubs (Navigation)
- Core Index and Merge
- Core String Implementation
- Result Attribute Lists
- CGI API and Fetch
- Core CLI Entrypoints
- Indexing Commands
- C Runtime Dependencies
- Character Case Utilities
- Date Search
- Search Results and Records
- CGI Request Utilities
- Core Search Operators
- Thesaurus Traversal
- CGI Request Parsing
- Registry and Configuration
- Metadata Tables
- Search and Filename Handling
- MARC Dump Presentation
- US Patent Parsing
- Debug and Firewall
- DIF Field Normalization
- Database Management
- Interval List Search
- Search API Execution
- Result Set Operations
- Metadata Records
- Doctype Metadata Parsers
- FGDC Numeric Fields
- CGI API Documentation
- Numeric List Search
- Record Object Management
- SGML and FGDC Records
- ANZ Metadata Parsing
- Global Data Types
- Mail Folder Presentation
- Thesaurus Search
- Vocabulary Lists
- Virtual Database Aggregation
- Date Query Parsing
- FGDC Document Parsing
- Search Query Parsing
- Bibliographic Document Parsers
- CIPC Patent Fields
- GILS XML Records
- DFT File I/O
- HTML Record Parsing
- Generic List Utilities
- DFD Table Management
- Term Search Queries
- MD5 File Utilities
- CGI JSON Requests
- US Patent Output
- MARC Field Utilities
- CIPP Patent Fields
- Colon Document Parsing
- MEDLINE Records
- Memo Document Parsing
- ReferBib Parsing
- USMARC Record Parsing
- Field Control Tables
- Attribute List Operations
- Search CGI Frontend
- Patent Presentation
- Hash Index Utilities
- DFD File Access
- Result Set Records
- Base Doctype Framework
- File Position Tables
- MARC Record Access
- Query Conversion
- DFD Metadata Definitions
- Individual Search Results
- String List Utilities
- SGML GILS Records
- HTML CGI Rendering
- Database Byte Swapping
- MARC Formatting
- Emacs Info Parsing
- SOIF Metadata Parsing
- HTML Tag Processing
- LITMED Medical Records
- Markdown Presentation
- Plain Text Presentation
- CGI API Tests
- Database Search Presentation
- Index Term Search
- Stopword Handling
- Filmline Metadata
- Merge Sorting
- Operand Stack Management
- String Stack Utilities
- CGI API Configuration
- IAFADOC Parsing
- IKnowDoc Parsing
- Generic Stack Utilities
- Document Information Lookup
- DIF and USMARC Bridge
- Database Cleanup Utilities
- DIF Record Presentation
- Unified Field Mapping
- USMARC Presentation
- Thesaurus Parent Entries
- Global File Map
- Boolean Database Search
- Result Set Insertion
- Record Cache Management
- Thesaurus File Access
- Merge Unit Initialization
- C++ Stream Operators
- Attribute Value Access
- Attribute Set Updates
- Attribute List Copying
- Numeric Field Management
- Numeric Query Search
- Thesaurus Entry Lists
- DIF Doctype Initialization
- DIF Field Parsing
- Attribute Copy Operators
- File Map Initialization
- Operand Attribute Setup
- Operand Copy Assignment
- Record Cache Initialization

## God Nodes (most connected - your core abstractions)
1. `INT` - 196 edges
2. `CHR` - 134 edges
3. `GDT_BOOLEAN` - 109 edges
4. `DOUBLE` - 64 edges
5. `PCHR` - 60 edges
6. `INT4` - 52 edges
7. `StrCaseCmp()` - 27 edges
8. `PFILE` - 24 edges
9. `StrNCaseCmp()` - 20 edges
10. `main()` - 20 edges

## Surprising Connections (you probably didn't know these)
- `USPAT::pato_HtmlElement()` --calls--> `GetFileSize()`  [INFERRED]
  doctype/uspat.cxx → src/common.cxx
- `USPAT::pato_TextHtmlElement()` --calls--> `GetFileSize()`  [INFERRED]
  doctype/uspat.cxx → src/common.cxx
- `DOCTYPE::ReplaceWithSpace()` --calls--> `IsAlnum()`  [INFERRED]
  doctype/doctype.cxx → src/common.cxx
- `CIPP::ParseDate()` --calls--> `ParseIsoDate()`  [INFERRED]
  doctype/cipp.cxx → src/common.cxx
- `FILMLINE::UnifiedName()` --references--> `CHR`  [EXTRACTED]
  doctype/filmline.cxx → src/gdt.h

## Import Cycles
- None detected.

## Hyperedges (group relationships)
- **Isearch API CGI Deployment Options** — isearch_cgi_readme_api_isrch_api, isearch_cgi_readme_api_apache_cgi, isearch_cgi_readme_api_nginx_fcgiwrap [EXTRACTED 1.00]

## Communities (129 total, 28 thin omitted)

### Community 0 - "Core Index and Merge"
Cohesion: 0.10
Nodes (12): ATTRLIST::AddEntry(), ATTRLIST::SetEntry(), INTERVALFLD::INTERVALFLD(), INTERVALFLD::operator=(), MERGEUNIT::Flush(), MERGEUNIT::GetGp(), MERGEUNIT::GetSistring(), MERGEUNIT::Smallest() (+4 more)

### Community 1 - "Core String Implementation"
Cohesion: 0.06
Nodes (45): UCHR, STRING::CaseEquals(), STRING::Cat(), STRING::Cmp(), STRING::Copy(), STRING::Equals(), STRING::EraseAfter(), STRING::EraseBefore() (+37 more)

### Community 2 - "Result Attribute Lists"
Cohesion: 0.04
Nodes (46): ATTR::GetAttrType(), ATTR::SetAttrType(), ATTRLIST::AttrSetRelation(), ATTRLIST::AttrSetStructure(), ATTRLIST::DeleteEntry(), ATTRLIST::GetEntry(), ATTRLIST::GetTotalEntries(), ATTRLIST::Resize() (+38 more)

### Community 3 - "CGI API and Fetch"
Cohesion: 0.08
Nodes (25): LoadApiConfig(), HandleCapabilities(), HandleDatabases(), HandleFetch(), HandleHealth(), HasSuffix(), ExecuteFetch(), GetJsonField() (+17 more)

### Community 4 - "Core CLI Entrypoints"
Cohesion: 0.08
Nodes (22): AddTrailingSlash(), DBExists(), GetFileSize(), ParseIsoDate(), RemoveFileExtension(), RemoveFileName(), RemovePath(), rename() (+14 more)

### Community 5 - "Indexing Commands"
Cohesion: 0.08
Nodes (27): FPREC::GetClosed(), FPREC::GetFileName(), FPREC::GetFilePointer(), FPREC::GetOpenMode(), FPREC::GetPriority(), FPREC::operator=(), FPREC::SetClosed(), FPREC::SetFileName() (+19 more)

### Community 6 - "C Runtime Dependencies"
Cohesion: 0.06
Nodes (15): FIRSTLINE::FIRSTLINE(), FIRSTLINE::ParseFields(), FTP::FTP(), FTP::Present(), IRLIST::IRLIST(), IRLIST::ParseRecords(), LISTDIGEST::LISTDIGEST(), LISTDIGEST::ParseRecords() (+7 more)

### Community 7 - "Character Case Utilities"
Cohesion: 0.08
Nodes (31): ANZLIC::find_end_tag(), ANZMETA::find_end_tag(), CIPC::find_end_tag(), CIPP::find_end_tag(), CIPP::parse_tags(), COLONDOC::UnifiedName(), DOCTYPE::ParseWords(), EOS_GUIDE::ParseFields() (+23 more)

### Community 8 - "Date Search"
Cohesion: 0.09
Nodes (30): ATTRLIST::AttrGetRightTruncation(), ATTRLIST::AttrSetRightTruncation(), DATERANGE::Contains(), DATERANGE::DATERANGE(), SRCH_DATE::DateCompare(), SRCH_DATE::Equals(), SRCH_DATE::IsAfter(), SRCH_DATE::IsBefore() (+22 more)

### Community 9 - "Search Results and Records"
Cohesion: 0.09
Nodes (25): RESULT::GetDbNum(), RESULT::GetDocumentType(), RESULT::GetFileName(), RESULT::GetFullFileName(), RESULT::GetHighlightedRecord(), RESULT::GetHitTable(), RESULT::GetKey(), RESULT::GetMdt() (+17 more)

### Community 10 - "CGI Request Utilities"
Cohesion: 0.09
Nodes (24): ANZLIC::parse_tags(), SGMLNORM::parse_tags(), SGMLNORM::store_attributes(), USPAT::AddCommas(), USPAT::pato_Cleanup(), USPAT::pato_Code(), USPAT::pato_GetMonth(), USPAT::pato_GoodClass() (+16 more)

### Community 11 - "Core Search Operators"
Cohesion: 0.09
Nodes (13): DFT::AddEntry(), DFT::DFT(), DFT::operator=(), FC::GetFieldEnd(), FC::GetFieldStart(), FC::SetFieldEnd(), FC::SetFieldStart(), operator<<() (+5 more)

### Community 12 - "Thesaurus Traversal"
Cohesion: 0.09
Nodes (16): EntrySearchCmp(), EntrySortCmp(), ParentSearchCmp(), ParentSortCmp(), TH_ENTRY::GetString(), TH_ENTRY::SetString(), TH_PARENT::GetString(), TH_PARENT::SetString() (+8 more)

### Community 13 - "CGI Request Parsing"
Cohesion: 0.19
Nodes (21): SGMLTAG::find_end_tag(), AddGetTerms(), ContainsNoCase(), GenerateRequestId(), IsMethod(), ParseBoolean(), ParseDouble(), ParseGetRequest() (+13 more)

### Community 14 - "Registry and Configuration"
Cohesion: 0.14
Nodes (21): trimWhitespace(), parseMetaDefaults(), REGISTRY::AddData(), REGISTRY::AddFromFile(), REGISTRY::clone(), REGISTRY::FindNode(), REGISTRY::fprint(), REGISTRY::GetData() (+13 more)

### Community 15 - "Metadata Tables"
Cohesion: 0.11
Nodes (15): SIZE_T, MDT::AddEntry(), MDT::GetEntry(), MDT::GetMdtRecord(), MDT::GetNextGlobal(), MDT::GetTotalEntries(), MDT::GetUniqueKey(), MDT::LookupByGp() (+7 more)

### Community 16 - "Search and Filename Handling"
Cohesion: 0.08
Nodes (11): FILENAME::FILENAME(), FILENAME::ParseRecords(), FILENAME::Present(), GOPHER::GOPHER(), GOPHER::Present(), ONELINE::ONELINE(), ONELINE::ParseRecords(), PARA::PARA() (+3 more)

### Community 17 - "MARC Dump Presentation"
Cohesion: 0.12
Nodes (17): GetSubfield(), GetSubfields(), HasSubfield(), HasSubfieldTag(), MARCDUMP::BeforeSearching(), MARCDUMP::MARCDUMP(), MARCDUMP::ParseFields(), MARCDUMP::ParseRecords() (+9 more)

### Community 18 - "US Patent Parsing"
Cohesion: 0.10
Nodes (21): USPAT::ParseFields(), USPAT::ParseRecords(), USPAT::PatentPath(), USPAT::pato_ClassFixup(), USPAT::pato_ExpandDate(), USPAT::pato_FindField(), USPAT::pato_FindGroup(), USPAT::pato_FreeBuffer() (+13 more)

### Community 19 - "Debug and Firewall"
Cohesion: 0.10
Nodes (10): Debug::_init(), Debug::trap(), Debug, _active_categories, _category, _environment_setting, Firewall::_init(), Firewall::trap() (+2 more)

### Community 20 - "DIF Field Normalization"
Cohesion: 0.10
Nodes (13): dbg(), DIF::atomtail(), DIF::field(), DIF::group(), DIF::groupbody(), DIF::ParseDate(), DIF::ParseDateRange(), DIF::ParseDateSingle() (+5 more)

### Community 21 - "Database Management"
Cohesion: 0.12
Nodes (17): IDB::BeginRsetPresent(), IDB::ComposeDbFn(), IDB::DeleteByKey(), IDB::DfdtGetFileName(), IDB::EndRsetPresent(), IDB::GetDbFileStem(), IDB::GetDbVersionNumber(), IDB::GetDocumentDeleted() (+9 more)

### Community 22 - "Interval List Search"
Cohesion: 0.10
Nodes (16): INTERVALLIST::DiskFind(), INTERVALLIST::Dump(), INTERVALLIST::Find(), INTERVALLIST::GetEndMaxValue(), INTERVALLIST::GetEndMinValue(), INTERVALLIST::GetStartMaxValue(), INTERVALLIST::GetStartMinValue(), INTERVALLIST::INTERVALLIST() (+8 more)

### Community 23 - "Search API Execution"
Cohesion: 0.13
Nodes (12): BuildQueryFromTerms(), BuildResultUrl(), BuildSquery(), ExecuteSearch(), HasBooleanTokens(), OperatorToken(), SearchTypeName(), TOKENGEN::GetEntry() (+4 more)

### Community 24 - "Result Set Operations"
Cohesion: 0.11
Nodes (12): IRSET::And(), IRSET::AndNot(), IRSET::CharProx(), IRSET::Concat(), IRSET::Duplicate(), IRSET::GetParent(), IRSET::Init(), IRSET::IRSET() (+4 more)

### Community 25 - "Metadata Records"
Cohesion: 0.13
Nodes (20): MDTREC::GetDeleted(), MDTREC::GetDocumentType(), MDTREC::GetFileName(), MDTREC::GetFullFileName(), MDTREC::GetGlobalFileEnd(), MDTREC::GetGlobalFileStart(), MDTREC::GetKey(), MDTREC::GetLocalRecordEnd() (+12 more)

### Community 26 - "Doctype Metadata Parsers"
Cohesion: 0.10
Nodes (10): ANZLIC::ANZLIC(), ANZLIC::GetCleanedFieldData(), ANZLIC::ParseFields(), ANZLIC::ParseRecords(), ANZLIC::Present(), ANZLIC:: UsefulSearchField(), SGMLNORM::ParseFields(), SGMLNORM::ParseRecords() (+2 more)

### Community 27 - "FGDC Numeric Fields"
Cohesion: 0.10
Nodes (23): ANZLIC::ParseDateRange(), ANZLIC::ParseDateSingle(), CIPC::ParseGPoly(), CIPP::ParseGPoly(), FGDC::ParseExtent(), FGDC::ParseGPoly(), GetNumericValue(), DOUBLE (+15 more)

### Community 28 - "CGI API Documentation"
Cohesion: 0.09
Nodes (24): CNIDR Isearch-cgi README, Isearch OpenAPI CGI Deployment Guide, Apache CGI Deployment, Structured Byte Range Offsets, Capabilities Endpoint, Database Global Isearch Document Type, Databases Endpoint, API Environment Configuration (+16 more)

### Community 29 - "Numeric List Search"
Cohesion: 0.10
Nodes (14): NUMERICLIST::DiskFind(), NUMERICLIST::Dump(), NUMERICLIST::Find(), NUMERICLIST::GetMaxValue(), NUMERICLIST::GetMinValue(), NUMERICLIST::GetNextHitPosition(), NUMERICLIST::LoadTable(), NUMERICLIST::Matcher() (+6 more)

### Community 30 - "Record Object Management"
Cohesion: 0.13
Nodes (16): RECORD::GetDft(), RECORD::GetDocumentType(), RECORD::GetFileName(), RECORD::GetFullFileName(), RECORD::GetKey(), RECORD::GetPathName(), RECORD::GetRecordEnd(), RECORD::GetRecordStart() (+8 more)

### Community 31 - "SGML and FGDC Records"
Cohesion: 0.11
Nodes (7): FGDCSITE::FGDCSITE(), FGDCSITE::Present(), FGDCSITE::UsefulSearchField(), GILS::GILS(), GILS::Present(), SGMLTAG::ParseFields(), SGMLTAG::SGMLTAG()

### Community 32 - "ANZ Metadata Parsing"
Cohesion: 0.15
Nodes (14): ANZMETA::ANZMETA(), ANZMETA::GetCleanedFieldData(), ANZMETA::parse_tags(), ANZMETA::ParseComputed(), ANZMETA::ParseDate(), ANZMETA::ParseDateRange(), ANZMETA::ParseExtent(), ANZMETA::ParseFields() (+6 more)

### Community 33 - "Global Data Types"
Cohesion: 0.10
Nodes (18): FLOAT, INT2, INT8, LONG, PFLOAT, PPCHR, PPUCHR, PUCHR (+10 more)

### Community 34 - "Mail Folder Presentation"
Cohesion: 0.11
Nodes (9): MAILFOLDER::accept_tag(), MAILFOLDER::IsMailFromLine(), MAILFOLDER::IsNewsLine(), MAILFOLDER::MAILFOLDER(), MAILFOLDER::NameKey(), MAILFOLDER::parse_tags(), MAILFOLDER::ParseFields(), MAILFOLDER::ParseRecords() (+1 more)

### Community 35 - "Thesaurus Search"
Cohesion: 0.10
Nodes (17): GB::GB(), INT4, IDB::GetDbState(), IDB::SetDbState(), IRSET::Fill(), IRSET::GetRset(), INDEX::MultiTermSearch(), NUMERICFLD::GetGlobalStart() (+9 more)

### Community 36 - "Vocabulary Lists"
Cohesion: 0.13
Nodes (9): STERM::Duplicate(), STERM::GetTerm(), STERM::operator=(), STERM::SetTerm(), VLIST::AddNode(), VLIST::GetNextNodePtr(), VLIST::GetNodePtr(), VLIST::operator=() (+1 more)

### Community 37 - "Virtual Database Aggregation"
Cohesion: 0.17
Nodes (12): VIDB::AndSearch(), VIDB::BeginRsetPresent(), VIDB::EndRsetPresent(), VIDB::GetDbNameByNumber(), VIDB::GetDfdt(), VIDB::GetGlobalDocType(), VIDB::GetRecordDfdt(), VIDB::Initialize() (+4 more)

### Community 38 - "Date Query Parsing"
Cohesion: 0.35
Nodes (13): INDEX::DateRangeSearch(), INDEX::DateRangeSearchContains(), INDEX::DateSearch(), INDEX::DoDateSearch(), INDEX::SingleDateSearch(), INDEX::SingleDateSearchAfter(), INDEX::SingleDateSearchBefore(), INDEX::YMDSearchAfter() (+5 more)

### Community 39 - "FGDC Document Parsing"
Cohesion: 0.18
Nodes (11): BuildCommandLine(), FGDC::FGDC(), FGDC::GetCleanedFieldData(), FGDC::parse_tags(), FGDC::ParseComputed(), FGDC::ParseDate(), FGDC::ParseDateRange(), FGDC::ParseFields() (+3 more)

### Community 40 - "Search Query Parsing"
Cohesion: 0.14
Nodes (10): SQUERY::GetKWAQSTerm(), SQUERY::GetOpstack(), SQUERY::GetTerm(), SQUERY::OpenThesaurus(), SQUERY::operator=(), SQUERY::SetKWAQSTerm(), SQUERY::SetOpstack(), SQUERY::SetRpnTerm() (+2 more)

### Community 41 - "Bibliographic Document Parsers"
Cohesion: 0.12
Nodes (6): BIBTEX::BIBTEX(), BIBTEX::ParseFields(), BIBTEX::ParseRecords(), BIBTEX::Present(), EOS_GUIDE::EOS_GUIDE(), EOS_GUIDE::Present()

### Community 42 - "CIPC Patent Fields"
Cohesion: 0.17
Nodes (9): CIPC::CIPC(), CIPC::GetCleanedFieldData(), CIPC::parse_tags(), CIPC::ParseDate(), CIPC::ParseDateRange(), CIPC::ParseFields(), CIPC::ParseRecords(), CIPC::Present() (+1 more)

### Community 43 - "GILS XML Records"
Cohesion: 0.31
Nodes (13): CleanString(), GILSXML::GILSXML(), GILSXML::Present(), GILSXML::Present_HTML_F(), GILSXML::Present_HTML_G(), GILSXML::Present_HTML_S(), GILSXML::Present_SGML_F(), GILSXML::Present_SGML_G() (+5 more)

### Community 44 - "DFT File I/O"
Cohesion: 0.12
Nodes (17): DFT::Read(), DFT::Write(), FC::Read(), FC::Write(), FCT::Read(), FCT::Write(), PFILE, RECORD::Read() (+9 more)

### Community 45 - "HTML Record Parsing"
Cohesion: 0.19
Nodes (9): find_next_tag(), HTML::GetMetadata(), HTML::HTML(), HTML::ParseFields(), HTML::ParseRecords(), HTML:: Present(), IgnoreHTMLTag(), IsHTMLAttributeTag() (+1 more)

### Community 46 - "Generic List Utilities"
Cohesion: 0.23
Nodes (12): GLIST::DataType(), GLIST::Delete(), GLIST::First(), GLIST::GetLength(), GLIST::InsertAfter(), GLIST::InsertBefore(), GLIST::IsEmpty(), GLIST::Last() (+4 more)

### Community 47 - "DFD Table Management"
Cohesion: 0.17
Nodes (8): DFDT::AddEntry(), DFDT::DFDT(), DFDT::FastAddEntry(), DFDT::GetDfdRecord(), DFDT::GetEntry(), DFDT::LoadTable(), DFDT::operator=(), DFDT::SaveTable()

### Community 48 - "Term Search Queries"
Cohesion: 0.14
Nodes (9): INDEX::AndSearch(), INDEX::BuildGpList(), INDEX::INDEX(), INDEX::RsetOr(), INDEX::Search(), INDEX::SoundexSearch(), INDEX::TermSearch(), SoundexDigit() (+1 more)

### Community 49 - "MD5 File Utilities"
Cohesion: 0.26
Nodes (12): byteReverse(), MD5Final(), MD5Init(), MD5Transform(), MD5Update(), do_check(), get_md5_line(), hex_digit() (+4 more)

### Community 50 - "CGI JSON Requests"
Cohesion: 0.24
Nodes (5): JsonReader, len, p, pos, ParseJsonTerms()

### Community 51 - "US Patent Output"
Cohesion: 0.18
Nodes (13): USPAT::pato_DisposePatent(), USPAT::pato_Get_PN(), USPAT::pato_Get_TI(), USPAT::pato_html_CloseFormat(), USPAT::pato_HtmlElement(), USPAT::pato_HtmlElementSet(), USPAT::pato_ReadPatent(), USPAT::pato_TextElement() (+5 more)

### Community 52 - "MARC Field Utilities"
Cohesion: 0.16
Nodes (9): codeconvert(), GetNum(), GetSubf(), MemBlock, normalize(), ReadMARC(), rescan(), SeekMARC() (+1 more)

### Community 53 - "CIPP Patent Fields"
Cohesion: 0.22
Nodes (8): CIPP::CIPP(), CIPP::GetCleanedFieldData(), CIPP::ParseDate(), CIPP::ParseDateRange(), CIPP::ParseFields(), CIPP::ParseRecords(), CIPP::Present(), CIPP::UsefulSearchField()

### Community 54 - "Colon Document Parsing"
Cohesion: 0.16
Nodes (5): COLONDOC::COLONDOC(), COLONDOC::ParseFields(), COLONDOC::ParseRecords(), COLONDOC::Present(), parse_tags()

### Community 55 - "MEDLINE Records"
Cohesion: 0.16
Nodes (5): MEDLINE::MEDLINE(), MEDLINE::ParseFields(), MEDLINE::ParseRecords(), MEDLINE::
Present(), parse_tags()

### Community 56 - "Memo Document Parsing"
Cohesion: 0.16
Nodes (5): MEMODOC::MEMODOC(), MEMODOC::ParseFields(), MEMODOC::ParseRecords(), MEMODOC::Present(), parse_tags()

### Community 57 - "ReferBib Parsing"
Cohesion: 0.16
Nodes (5): parse_tags(), REFERBIB::ParseFields(), REFERBIB::ParseRecords(), REFERBIB::Present(), REFERBIB::REFERBIB()

### Community 58 - "USMARC Record Parsing"
Cohesion: 0.16
Nodes (5): USMARC::ParseFields(), USMARC::ParseRecords(), USMARC::readFileContents(), USMARC::readMarcStructure(), USMARC::USMARC()

### Community 59 - "Field Control Tables"
Cohesion: 0.16
Nodes (6): FCT::AddEntry(), FCT::GetEntry(), FCT::operator=(), FCT::Print(), FCT::SubtractOffset(), operator<<()

### Community 60 - "Attribute List Operations"
Cohesion: 0.18
Nodes (13): GetValue(), ATTRLIST::AttrGetFieldName(), ATTRLIST::AttrGetFieldType(), ATTRLIST::AttrGetRelation(), ATTRLIST::AttrGetStructure(), ATTRLIST::AttrGetTermWeight(), ATTRLIST::AttrSetFieldName(), ATTRLIST::AttrSetFieldType() (+5 more)

### Community 61 - "Search CGI Frontend"
Cohesion: 0.32
Nodes (12): get_field(), get_term(), gettok(), main(), PrintJsonError(), PrintJsonEscaped(), PutHTMLBodyEnd(), PutHTMLBodyStart() (+4 more)

### Community 62 - "Patent Presentation"
Cohesion: 0.17
Nodes (7): GB::BuildDft(), GB::GetFieldName(), GB::InsertField(), USPAT::CleanTextString(), USPAT::pato_ElementSet(), USPAT::Present(), USPAT::USPAT()

### Community 63 - "Hash Index Utilities"
Cohesion: 0.24
Nodes (9): HASH::AddEntry(), HASH::Check(), HASH::Find(), HASH::GetValue(), HASH::HASH(), HASH::HashFunction(), HASH::Insert(), HASH::Setup() (+1 more)

### Community 64 - "DFD File Access"
Cohesion: 0.19
Nodes (7): DF::GetFct(), DF::GetFieldName(), DF::operator=(), DF::Read(), DF::SetFct(), DF::SetFieldName(), DF::Write()

### Community 65 - "Result Set Records"
Cohesion: 0.18
Nodes (4): RSET::AddEntry(), RSET::LoadTable(), RSET::SaveTable(), RSET::SetEntry()

### Community 66 - "Base Doctype Framework"
Cohesion: 0.21
Nodes (6): DOCTYPE::DOCTYPE(), DOCTYPE::GetMetadata(), DOCTYPE::ParseNumeric(), DOCTYPE::ParseRecords(), DOCTYPE::Present(), DOCTYPE::ReplaceWithSpace()

### Community 67 - "File Position Tables"
Cohesion: 0.20
Nodes (7): FPT::ffclose(), FPT::ffopen(), FPT::FPT(), FPT::HighPriority(), FPT::Init(), FPT::Lookup(), FPT::LowPriority()

### Community 68 - "MARC Record Access"
Cohesion: 0.26
Nodes (9): MARC::MARC(), fieldcopy(), GetField(), GetMARC(), SetField(), SetSubF(), tagcmp(), AllocSafe() (+1 more)

### Community 69 - "Query Conversion"
Cohesion: 0.24
Nodes (9): INFIX2RPN::GetDefaultOp(), INFIX2RPN::GetErrorMessage(), INFIX2RPN::INFIX2RPN(), INFIX2RPN::InputParsedOK(), INFIX2RPN::op2string(), INFIX2RPN::Parse(), INFIX2RPN::RegisterError(), INFIX2RPN::SetDefaultOp() (+1 more)

### Community 70 - "DFD Metadata Definitions"
Cohesion: 0.23
Nodes (7): DFD::GetAttributes(), DFD::GetFieldName(), DFD::GetFieldType(), DFD::operator=(), DFD::SetAttributes(), DFD::SetFieldName(), DFD::SetFieldType()

### Community 71 - "Individual Search Results"
Cohesion: 0.20
Nodes (6): IRESULT::AddToHitTable(), IRESULT::GetHitTable(), IRESULT::GetMdt(), IRESULT::operator=(), IRESULT::SetHitTable(), IRESULT::SetMdt()

### Community 72 - "String List Utilities"
Cohesion: 0.26
Nodes (8): STRLIST::AddEntry(), STRLIST::GetEntry(), STRLIST::GetValue(), STRLIST::Join(), STRLIST::operator=(), STRLIST::SearchCase(), STRLIST::SetEntry(), STRLIST::Split()

### Community 73 - "SGML GILS Records"
Cohesion: 0.31
Nodes (5): SGMLGILS::GetGRS1Record(), SGMLGILS::GetSUTRSRecord(), SGMLGILS::
Present(), SGMLGILS::SGMLGILS(), IDB::GetDocTypePtr()

### Community 74 - "HTML CGI Rendering"
Cohesion: 0.36
Nodes (9): get_field(), get_term(), gettok(), main(), PutHTMLBodyEnd(), PutHTMLBodyStart(), PutHTMLHead(), PutHTTPHeader() (+1 more)

### Community 75 - "Database Byte Swapping"
Cohesion: 0.22
Nodes (8): GpSwab(), FC::FlipBytes(), IDB::GpFread(), IDB::GpFwrite(), IDB::ParseWords(), IDB::WriteCentroid(), MDT::FlipIndexBytes(), MDTREC::FlipBytes()

### Community 76 - "MARC Formatting"
Cohesion: 0.33
Nodes (7): DISP_FORMAT, format_field(), MARC::GetPrettyBuffer(), MARC::Print(), MemBlock, outputline(), OutputString()

### Community 77 - "Emacs Info Parsing"
Cohesion: 0.22
Nodes (4): EMACSINFO::EMACSINFO(), EMACSINFO::ParseFields(), EMACSINFO::ParseRecords(), EMACSINFO::Present()

### Community 78 - "SOIF Metadata Parsing"
Cohesion: 0.20
Nodes (4): SOIF::ParseFields(), SOIF::ParseRecords(), SOIF::Present(), SOIF::SOIF()

### Community 79 - "HTML Tag Processing"
Cohesion: 0.25
Nodes (3): HTMLTAG::HTMLTAG(), HTMLTAG::ParseFields(), HTMLTAG::Present()

### Community 80 - "LITMED Medical Records"
Cohesion: 0.25
Nodes (3): LITMED::LITMED(), LITMED::ParseRecords(), LITMED:: Present()

### Community 81 - "Markdown Presentation"
Cohesion: 0.39
Nodes (4): ExtractMarkdownBrief(), ExtractMarkdownHeaders(), MARKDOWN::MARKDOWN(), MARKDOWN::Present()

### Community 82 - "Plain Text Presentation"
Cohesion: 0.28
Nodes (4): SIMPLE::AfterRset(), SIMPLE::BeforeRset(), SIMPLE::Present(), SIMPLE::SIMPLE()

### Community 83 - "CGI API Tests"
Cohesion: 0.56
Nodes (8): assert_status(), fail(), parse_body(), parse_status(), run_get(), run_get_env(), run_post(), test_api.sh script

### Community 84 - "Database Search Presentation"
Cohesion: 0.22
Nodes (5): IDB::GetFieldData(), IDB::IDB(), IDB::Initialize(), IDB::KeyLookup(), IDB::Present()

### Community 85 - "Index Term Search"
Cohesion: 0.25
Nodes (6): INDEX::DiskValidateInField(), INDEX::FlushIndexFiles(), INDEX::GetFilePointer(), INDEX::GetIndirectBuffer(), INDEX::ValidateInField(), INDEX::WriteFieldData()

### Community 86 - "Stopword Handling"
Cohesion: 0.28
Nodes (5): STOPWORD::AddWords(), STOPWORD::ImportFromTextFile(), STOPWORD::IsStopWord(), STOPWORD::Resize(), STOPWORD::STOPWORD()

### Community 87 - "Filmline Metadata"
Cohesion: 0.29
Nodes (3): FILMLINE::FILMLINE(), FILMLINE::
Present(), FILMLINE::UnifiedName()

### Community 88 - "Merge Sorting"
Cohesion: 0.36
Nodes (4): buildGpHeap(), buildHeap(), GpHsort(), hsort()

### Community 89 - "Operand Stack Management"
Cohesion: 0.25
Nodes (4): OPSTACK::operator=(), OPSTACK::OPSTACK(), OPSTACK::Pop(), OPSTACK::Push()

### Community 90 - "String Stack Utilities"
Cohesion: 0.32
Nodes (5): STRSTACK::Examine(), STRSTACK::GetTotalEntries(), STRSTACK::IsEmpty(), STRSTACK::Pop(), STRSTACK::Push()

### Community 91 - "CGI API Configuration"
Cohesion: 0.38
Nodes (3): ApiConfig::ApiConfig(), ParseAllowList(), ReadPositiveIntEnv()

### Community 93 - "IKnowDoc Parsing"
Cohesion: 0.33
Nodes (3): IKNOWDOC::IKNOWDOC(), IKNOWDOC::ParseFields(), parse_tags()

### Community 94 - "Generic Stack Utilities"
Cohesion: 0.38
Nodes (4): GSTACK::GetSize(), GSTACK::Pop(), GSTACK::Push(), GSTACK::Top()

### Community 95 - "Document Information Lookup"
Cohesion: 0.29
Nodes (6): IDB::AddRecord(), IDB::DocTypeAddRecord(), IDB::GetDocumentInfo(), IDB::ParseFields(), IDB::ReplaceWithSpace(), IDB::SetDocumentInfo()

### Community 96 - "DIF and USMARC Bridge"
Cohesion: 0.33
Nodes (6): DIF::atom(), ParseEntry, field, name, subfield, tag

### Community 97 - "Database Cleanup Utilities"
Cohesion: 0.33
Nodes (6): IsBigEndian(), IDB::Index(), IDB::KillAll(), IDB::SetWrongEndian(), INDEX::MergeIndexFiles(), StrUnlink()

### Community 99 - "Unified Field Mapping"
Cohesion: 0.40
Nodes (5): UnifiedList.txt (Unified Field Names), Presentation-string to Bib-1 number mapping, Extension fields without Bib-1 value, Subject field family, Title field family

### Community 101 - "Thesaurus Parent Entries"
Cohesion: 0.40
Nodes (4): TH_PARENT::Copy(), TH_PARENT_LIST::AddEntry(), TH_PARENT_LIST::GetEntry(), TH_PARENT::operator=()

### Community 104 - "Result Set Insertion"
Cohesion: 0.50
Nodes (3): IRSET::AddEntry(), IRSET::FastAddEntry(), IRSET::StealTable()

### Community 106 - "Thesaurus File Access"
Cohesion: 0.50
Nodes (3): THESAURUS::OpenChildrenFile(), THESAURUS::OpenParentsFile(), THESAURUS::OpenSynonymFile()

## Knowledge Gaps
- **23 isolated node(s):** `_category`, `_environment_setting`, `_active_categories`, `_fatal`, `GDT_FALSE` (+18 more)
  These have ≤1 connection - possible missing edges or undocumented components. (Counts symbols only; 471 node(s) total have ≤1 connection when file, concept and rationale nodes are included.)
- **28 thin communities (<3 nodes) omitted from report** — run `graphify query` to explore isolated nodes.

## Suggested Questions
_Questions this graph is uniquely positioned to answer:_

- **Why does `INT` connect `Result Attribute Lists` to `Core Index and Merge`, `Core String Implementation`, `CGI API and Fetch`, `Core CLI Entrypoints`, `Indexing Commands`, `Character Case Utilities`, `Date Search`, `Search Results and Records`, `CGI Request Utilities`, `Thesaurus Traversal`, `CGI Request Parsing`, `Registry and Configuration`, `MARC Dump Presentation`, `US Patent Parsing`, `Database Management`, `Interval List Search`, `Result Set Operations`, `FGDC Numeric Fields`, `Numeric List Search`, `ANZ Metadata Parsing`, `Global Data Types`, `Thesaurus Search`, `Vocabulary Lists`, `Virtual Database Aggregation`, `Generic List Utilities`, `DFD Table Management`, `Term Search Queries`, `US Patent Output`, `Field Control Tables`, `Attribute List Operations`, `Search CGI Frontend`, `Patent Presentation`, `Hash Index Utilities`, `Result Set Records`, `Base Doctype Framework`, `File Position Tables`, `HTML CGI Rendering`, `Database Byte Swapping`, `MARC Formatting`, `Index Term Search`, `Stopword Handling`, `String Stack Utilities`, `CGI API Configuration`, `Generic Stack Utilities`, `Document Information Lookup`, `Database Cleanup Utilities`, `Global File Map`, `Result Set Insertion`, `Record Cache Management`, `Merge Unit Initialization`, `Attribute Value Access`, `Attribute Set Updates`, `Numeric Field Management`?**
  _High betweenness centrality (0.093) - this node is a cross-community bridge._
- **What connects `_category`, `_environment_setting`, `_active_categories` to the rest of the system?**
  _23 weakly-connected nodes found - possible documentation gaps or missing edges._
- **Should `Core Index and Merge` be split into smaller, more focused modules?**
  _Cohesion score 0.09962406015037593 - nodes in this community are weakly interconnected._
- **Why does `CHR` connect `Character Case Utilities` to `Core String Implementation`, `CGI API and Fetch`, `Core CLI Entrypoints`, `Indexing Commands`, `Date Search`, `CGI Request Utilities`, `CGI Request Parsing`, `Registry and Configuration`, `MARC Dump Presentation`, `US Patent Parsing`, `DIF Field Normalization`, `Database Management`, `Search API Execution`, `FGDC Numeric Fields`, `ANZ Metadata Parsing`, `Global Data Types`, `Mail Folder Presentation`, `Thesaurus Search`, `FGDC Document Parsing`, `CIPC Patent Fields`, `Term Search Queries`, `CGI JSON Requests`, `US Patent Output`, `CIPP Patent Fields`, `Attribute List Operations`, `Search CGI Frontend`, `Hash Index Utilities`, `Base Doctype Framework`, `File Position Tables`, `Query Conversion`, `String List Utilities`, `HTML CGI Rendering`, `Database Byte Swapping`, `MARC Formatting`, `Index Term Search`, `Stopword Handling`, `Filmline Metadata`, `CGI API Configuration`?**
  _High betweenness centrality (0.064) - this node is a cross-community bridge._
- **Should `Core String Implementation` be split into smaller, more focused modules?**
  _Cohesion score 0.05764411027568922 - nodes in this community are weakly interconnected._
- **Why does `GDT_BOOLEAN` connect `Date Search` to `Core Index and Merge`, `Core String Implementation`, `Core CLI Entrypoints`, `Indexing Commands`, `C Runtime Dependencies`, `Character Case Utilities`, `Thesaurus Traversal`, `Metadata Tables`, `MARC Dump Presentation`, `Database Management`, `Search API Execution`, `Metadata Records`, `Doctype Metadata Parsers`, `SGML and FGDC Records`, `ANZ Metadata Parsing`, `Global Data Types`, `Mail Folder Presentation`, `Date Query Parsing`, `FGDC Document Parsing`, `CIPC Patent Fields`, `GILS XML Records`, `Generic List Utilities`, `CIPP Patent Fields`, `Attribute List Operations`, `Search CGI Frontend`, `Base Doctype Framework`, `Query Conversion`, `Database Search Presentation`, `Index Term Search`, `Stopword Handling`, `String Stack Utilities`, `Database Cleanup Utilities`, `DIF Record Presentation`, `Merge Unit Initialization`?**
  _High betweenness centrality (0.056) - this node is a cross-community bridge._
- **Should `Result Attribute Lists` be split into smaller, more focused modules?**
  _Cohesion score 0.038461538461538464 - nodes in this community are weakly interconnected._

`graphify-out/` was written into the working tree and is not ignored, so it appears in `git status`. Add `graphify-out/` to `.gitignore` or commit only the outputs your team should share.