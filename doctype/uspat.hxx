// $Id: uspat.hxx,v 1.2 1998/05/12 16:48:38 cnidr Exp $
/************************************************************************
Copyright Notice

Copyright (c) MCNC, Clearinghouse for Networked Information Discovery
and Retrieval, 1995.

Permission to use, copy, modify, distribute, and sell this software and
its documentation, in whole or in part, for any purpose is hereby
granted without fee, provided that

1. The above copyright notice and this permission notice appear in all
copies of the software and related documentation. Notices of copyright
and/or attribution which appear at the beginning of any file included in
this distribution must remain intact.

2. Users of this software agree to make their best efforts (a) to return
to MCNC any improvements or extensions that they make, so that these may
be included in future releases; and (b) to inform MCNC/CNIDR of
noteworthy uses of this software.

3. The names of MCNC and Clearinghouse for Networked Information
Discovery and Retrieval may not be used in any advertising or publicity
relating to the software without the specific, prior written permission
of MCNC/CNIDR.

THE SOFTWARE IS PROVIDED "AS-IS" AND WITHOUT WARRANTY OF ANY KIND,
EXPRESS, IMPLIED OR OTHERWISE, INCLUDING WITHOUT LIMITATION, ANY
WARRANTY OF MERCHANTABILITY OR FITNESS FOR A PARTICULAR PURPOSE.

IN NO EVENT SHALL MCNC/CNIDR BE LIABLE FOR ANY SPECIAL, INCIDENTAL,
INDIRECT OR CONSEQUENTIAL DAMAGES OF ANY KIND, OR ANY DAMAGES WHATSOEVER
RESULTING FROM LOSS OF USE, DATA OR PROFITS, WHETHER OR NOT ADVISED OF
THE POSSIBILITY OF DAMAGE, AND ON ANY THEORY OF LIABILITY, ARISING OUT
OF OR IN CONNECTION WITH THE USE OR PERFORMANCE OF THIS SOFTWARE.
************************************************************************/

// ISEARCH2-CLEANUP: processed 2026-08-09
// See docs/PROCESSING_STATUS.md and docs/BUG_CATALOG.md.

/*@@@
File:		uspat.hxx
Version:	1.00
$Revision: 1.2 $
Description:	Class USPAT - Greenbook-style US patent Text
Author:		Jim Fullton - Jim.Fullton@cnidr.org
@@@*/

#ifndef USPAT_HXX
#define USPAT_HXX

#include "defs.hxx"
#include "isearch.hxx"
#include "doctype.hxx"
#include "reclist.hxx"

/* add miscellaneous PATO defs here.  clean up later */


#define PATO_MAXSTR 256
#define RS_SUTRS "1.2.840.10003.5.101"
#define RS_HTML "1.2.840.10003.5.1000.34.1"


typedef struct tagPATO_FIELD {
	char ID[6];
	char Data[PATO_MAXSTR];
	struct tagPATO_FIELD* Next;
} PATO_FIELD;

typedef struct tagPATO_GROUP {
	char ID[6];
	PATO_FIELD* Fields;
	struct tagPATO_GROUP* Next;
} PATO_GROUP;

typedef struct tagPATO_PATENT {
	PATO_GROUP* Groups;
} PATO_PATENT;

typedef struct tagPATO_BUFFER {
	int Index;
	char* Data;
	int Size;
} PATO_BUFFER;

typedef struct tagPATO_OUTPUT {
	int Type; /* 0:stdout, 1:file, 2:buffer */
	FILE* fp;
	PATO_BUFFER* Buffer;
} PATO_OUTPUT;


/// Greenbook-style US Patent text doctype. ParseRecords() forwards to
/// DOCTYPE::ParseRecords() unchanged, so (like doctype/soif.cxx) each
/// input file is treated as a single whole-file record; ParseFields()
/// then reads that one record's bytes and renders them via the pato_*
/// family of presentation helpers (Text/HTML/TextHtml element and
/// element-set formatters), driven by Present(). Most of the pato_*
/// surface is legacy formatting logic carried over largely as-is; only
/// the core parse/present entry points received a full bug-fix pass
/// (see docs/BUG_CATALOG.md).
class USPAT : public DOCTYPE {
public:
	char pato_HostName[256];
	char pato_DBName[256];
	//char RecBuffer[2000000];
	PATO_PATENT *Patent;
	/// A document type for US patents in the Green Book format.
	USPAT(IDBOBJ* DbParent);
	void AddFieldDefs();
	void ParseRecords(const RECORD& FileRecord);

	/// Reads NewRecord's [RecordStart, RecordEnd) byte range from its
	/// source file and builds its DFT. RecordEnd == 0 is the whole-file
	/// sentinel (same convention as doctype/usmarc.cxx): the end is
	/// computed via ftell() at EOF instead, so an empty file must not
	/// fall back to `ftell() - 1` (see BUGFIX #1 in docs/BUG_CATALOG.md).
	void ParseFields(RECORD* NewRecord)  ;

	/// Renders a single result record into StringBuffer for the given
	/// ElementSet/record-syntax (Rs), via pato_ReadPatent() +
	/// pato_ElementSet(). Owns and frees PreferredRecordSyntax,
	/// pcPRS, and RecBuffer on every exit path (see BUGFIX #2).
	void Present(const RESULT& ResultRecord, const STRING& ElementSet,
		const STRING &Rs, STRING* StringBuffer);
	
	/// Nothing to free.
	~USPAT();
private:
	
	/// Takes the blanks off both ends of a text, in place.
	void pato_Cleanup(PCHR s) const;
	/// Copies item number X, from 1, of a list to Item. Without such an
	/// item, Item is empty.
	PCHR pato_item(PCHR S, INT X, PCHR Item, CHR Delim)const ;
	/// The number of items in a list, or 0 if it is blank.
	INT pato_itemCount(PCHR S, CHR Delim) const;
	/// Ends a line at its line end, and takes the blanks off that end.
	PCHR RmTrailBlanks(PCHR S)const ;
	/// Parses PatentSize bytes of raw Buffer into a linked PATO_PATENT
	/// group/field structure. Copies up to 200 bytes per line into a
	/// fixed-size scratch buffer, bounded by remaining input (see
	/// BUGFIX #4 — memccpy() must never be asked to read past
	/// Buffer + PatentSize).
	PATO_PATENT* pato_ReadPatent(PCHR Buffer, INT PatentSize)const ;
	/// Copies the title to S, with a line end. SSize is the room there
	/// is. Null if the patent has no title.
	PCHR pato_Get_TI(PATO_PATENT* Patent, PCHR S, INT SSize)const ;
	/// Turns line ends and tabs into spaces, and several spaces into
	/// one. Nothing calls it.
	void CleanTextString(PSTRING StringBuffer)const ;
	/// The first group with this name, such as "INVT", or null.
	PATO_GROUP* pato_FindGroup(PATO_PATENT* Patent, const CHR* Group)const ;
	/// The first field with this name in a group, such as "NAM", or
	/// null.
	PATO_FIELD* pato_FindField(PATO_GROUP* Group, const CHR* Field)const ;
	/// Copies the number of the patent to S, with its letters first and
	/// without leading zeros.
	PCHR pato_Get_PN(PATO_PATENT* Patent, PCHR S, INT SSize)const ;
	/// Frees a patent with its groups and fields.
	void pato_DisposePatent(PATO_PATENT* Patent) const;
	/// Makes Output write to a buffer.
	void pato_OutputBuffer(PATO_OUTPUT* Output, PATO_BUFFER* Buffer)const ;
	/// Makes an empty buffer of Size bytes. It grows as necessary.
	void pato_InitBuffer(PATO_BUFFER* Buffer, INT Size) const;
	/// Frees the text of a buffer.
	void pato_FreeBuffer(PATO_BUFFER* Buffer) const;
	/// Copies the text of a field to S, which has room for SSize
	/// characters. It is empty if the group has no such field.
	PCHR pato_GetField(PATO_GROUP* Group, const CHR* Field, PCHR S, size_t SSize) const;
	// Takes the destination's size from its array type, so a call cannot
	// copy past the end of it.
	/// The same for an array, whose size it knows by itself.
	template <size_t N>
	PCHR pato_GetField(PATO_GROUP* Group, const CHR* Field, CHR (&S)[N]) const {
	  return pato_GetField(Group, Field, S, N);
	}
	//void InsertField(PDFT pdft,PCHR Field, INT Start, INT End) const;
	/// Copies a number from S1 to S2, with a comma after each three
	/// digits.
	void AddCommas(PCHR S1, PCHR S2) const;
	/// Puts ", " in place of each semicolon, in place.
	void Semi_to_Comma(PCHR S1) const;
	/// Gives the words for a code that says how two applications are
	/// related, such as "continuation-in-part of Ser No. ".
	void pato_Code(PCHR S, INT Code, INT Size, INT Flag) const;
	/// Writes the elements in a list such as "PN,TI,AB" in the format
	/// asked for: HTML, TEXTHTML or plain text. B stands for the number
	/// and the title, and so does what it does not know.
	void pato_ElementSet(PATO_OUTPUT* Output, PATO_PATENT* Patent,
		PSTRING ElementSet, PCHR Format) const;
	/// Writes one element, such as TI, as plain text.
	void pato_TextElement(PATO_OUTPUT* Output, PATO_PATENT* Patent,
		PCHR Element) const;
	/// The same as HTML.
	void pato_HtmlElement(PATO_OUTPUT* Output, PATO_PATENT* Patent,
		PCHR Element) const;
  	/// The same as HTML that looks like the plain text.
  	void pato_TextHtmlElement(PATO_OUTPUT* Output, PATO_PATENT* Patent,
		PCHR Element) const;
	/// The path of a patent in a tree of directories made from its
	/// number. Nothing calls it.
	void PatentPath(PCHR fn, PCHR path)const ;
	/// Writes as many spaces as S is short of length.
	void space(CHR* S, INT length, PATO_OUTPUT* Output) const;
	/// Writes a text to where Output says: the screen, a file or a
	/// buffer.
	void pato_Write(PATO_OUTPUT* Output, const CHR* S) const;
	/// Writes a list of elements as HTML.
	void pato_HtmlElementSet(PATO_OUTPUT* Output, PATO_PATENT* Patent,
		PCHR ElementSet)const ; 
   	/// The same with pato_TextHtmlElement().
   	void pato_TextHtmlElementSet(PATO_OUTPUT* Output, PATO_PATENT* Patent,
		PCHR ElementSet)const ; 
	/// The same as plain text.
	void pato_TextElementSet(PATO_OUTPUT* Output, PATO_PATENT* Patent,
		PCHR ElementSet)const ;
	/// Writes the number of a class with three digits before and after
	/// the point.
	void pato_ClassFixup(PCHR S)const ;
	/// Adds a text to a buffer. Returns its length, or 0 if there is no
	/// memory.
	int pato_WriteBuffer(PATO_BUFFER* Buffer, const CHR* S)const ;
	/// Whether a text is a number of a subclass. If so, it gets a point
	/// and two digits after it.
	INT pato_GoodClass(PCHR Sub)const ;
	/// Writes the paragraphs, tables and equations of a group as HTML.
	void pato_html_AllPA(PATO_OUTPUT* Output, PATO_GROUP* Group)const ;
	/// The same as plain text.
	void pato_text_AllPA(PATO_OUTPUT* Output, PATO_GROUP* Group)const ;
	/// Makes a link of each "FIG." in a text. Nothing calls it.
	void pato_html_FigLinks(PCHR Data, PCHR Buffer)const ;
	/// Turns names of signs, such as ".degree.", into HTML.
	void pato_html_Special(PCHR Data, PCHR Buffer)const ;
	/// Writes the end tags for a paragraph, table or equation.
	void pato_html_CloseFormat(PATO_OUTPUT* Output, PCHR Format)const ;
	/// Turns a date such as 19990126 into "Jan. 26, 1999". Changes S.
	void pato_ExpandDate(PCHR S, PCHR Buffer) const;
	/// Writes the further lines of a field.
	void pato_html_Continue(PATO_OUTPUT* Output, PATO_FIELD* Field) const;
	/// Gives the short name of month x, from 1.
	PCHR pato_GetMonth(INT x, PCHR S) const;
	/// Whether this is a field with a paragraph. Nothing calls it.
	INT pato_PA(PCHR ID)const ;
	/// Writes the names and addresses of the inventors or others, from
	/// GroupStart on, as HTML.
	void pato_html_Names(PATO_OUTPUT* Output, PATO_GROUP* GroupStart,
		INT MaxNumNames)const ;
	/// The same as plain text.
	void pato_text_Names(PATO_OUTPUT* Output, PATO_GROUP* GroupStart)const ;
	/// Writes the first name, and "et. al." if there are more.
	void pato_NameCount(PATO_OUTPUT* Output, PATO_GROUP* GroupStart,
			    INT MaxNumNames) const;
};

typedef USPAT* PUSPAT;


#include <string.h>
#include "string.hxx"
#include "strlist.hxx"
#include "dft.hxx"
#include "dfd.hxx"
#include "idbobj.hxx"
#include "gdt.h"

/// Greenbook column-tagged field parser: walks a fixed-format record
/// (c_record, c_length bytes) where each field is introduced by a
/// 4-character column tag, extracting (name, [start,end)) pairs via
/// GetFieldName() and indexing them via InsertField(). Distinct from
/// USPAT's blank-line-delimited record format above; used by
/// BuildDft() to construct a DFT for a single Greenbook-style record.
class GB {
	STRLIST c_field_name_list;
	INT4 	c_field_name_count,
		c_length;
	CHR 	*c_record;

	/// Reads the 4-character column tag at c_record[Start], then scans
	/// past it to the next non-blank column start. Both the initial tag
	/// read and the scan must stay within [0, c_length) — Start can
	/// legally land at or past the last tag on the final field of a
	/// record ending without a trailing delimiter (see BUGFIX #3).
	/// Returns nonzero (Done) once no further field remains.
	INT GetFieldName(const INT4 Start, STRING *Name, INT4 *NextFieldStart);
	/// Adds a field to pdft, under the short name for a group and a
	/// field, such as AN for "ASSG-NAM".
	void InsertField(PIDBOBJ Db, PDFT pdft, const STRING& Field, INT Start, 
		INT End) const;
public:
	GB(CHR *Record, const INT4 Length);
	/// Nothing to free.
	~GB();

	/// Finds the fields of the record that are in FieldNames, within
	/// the groups in Hierarchies. The caller has to delete the result.
	PDFT BuildDft(PIDBOBJ Db, STRLIST& FieldNames, STRLIST& Hierarchies);
};

#endif

























