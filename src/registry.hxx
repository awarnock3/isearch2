// $Id: registry.hxx,v 1.7 2000/02/04 23:40:35 cnidr Exp $
/************************************************************************
Copyright Notice

Copyright (c) MCNC, Clearinghouse for Networked Information Discovery and
Retrieval, 1994. 

Permission to use, copy, modify, distribute, and sell this software and
its documentation, in whole or in part, for any purpose is hereby granted
without fee, provided that

1. The above copyright notice and this permission notice appear in all
copies of the software and related documentation. Notices of copyright
and/or attribution which appear at the beginning of any file included in
this distribution must remain intact. 

2. Users of this software agree to make their best efforts (a) to return
to MCNC any improvements or extensions that they make, so that these may
be included in future releases; and (b) to inform MCNC/CNIDR of noteworthy
uses of this software. 

3. The names of MCNC and Clearinghouse for Networked Information Discovery
and Retrieval may not be used in any advertising or publicity relating to
the software without the specific, prior written permission of MCNC/CNIDR. 

THE SOFTWARE IS PROVIDED "AS-IS" AND WITHOUT WARRANTY OF ANY KIND,
EXPRESS, IMPLIED OR OTHERWISE, INCLUDING WITHOUT LIMITATION, ANY WARRANTY
OF MERCHANTABILITY OR FITNESS FOR A PARTICULAR PURPOSE. 

IN NO EVENT SHALL MCNC/CNIDR BE LIABLE FOR ANY SPECIAL, INCIDENTAL,
INDIRECT OR CONSEQUENTIAL DAMAGES OF ANY KIND, OR ANY DAMAGES WHATSOEVER
RESULTING FROM LOSS OF USE, DATA OR PROFITS, WHETHER OR NOT ADVISED OF THE
POSSIBILITY OF DAMAGE, AND ON ANY THEORY OF LIABILITY, ARISING OUT OF OR
IN CONNECTION WITH THE USE OR PERFORMANCE OF THIS SOFTWARE. 
************************************************************************/

/*@@@
File:		registry.hxx
Version:	1.00
$Revision: 1.7 $
Description:	Class REGISTRY - Structured Profile Registry
Author:		Nassib Nassar, nrn@cnidr.org
@@@*/

// ISEARCH2-CLEANUP: processed 2026-08-07
// See docs/PROCESSING_STATUS.md and docs/BUG_CATALOG.md.

#ifndef REGISTRY_HXX
#define REGISTRY_HXX

#include "gdt.h"
#include "defs.hxx"
#include "common.hxx"
#include "string.hxx"
#include "vlist.hxx"
#include "strlist.hxx"

// A tree of named nodes -- first-child/next-sibling representation
// (Next chains a node's siblings, Child points to its first child) --
// used to hold structured config/profile data (e.g. parsed INI-style
// "[section]\nkey=val1,val2" files via Profile*, or the nested
// "<tag>...</tag>" meta-defaults format via parseMetaDefaults() below)
// addressable by a STRLIST path of node names down from the root.
class REGISTRY {
public:
  /// A tree with nothing in it but its title.
  REGISTRY(const STRING& Title);
  /// The same with a C string as the title.
  REGISTRY(const CHR *Title);
  /// Deep-copies OtherRegistry's whole subtree (via clone() below);
  /// safe under self-assignment.
  REGISTRY& operator=(const REGISTRY& OtherRegistry);
  /// Recursively deep-copies this node and its whole subtree.
  REGISTRY* clone() const;
  /// Writes everything below Position as nested tags.
  void PrintSgml(FILE* fp, const STRLIST& Position);
  /// Replaces Position's children with Value's entries (one child node
  /// per entry).
  void SetData(const STRLIST& Position, const STRLIST& Value);
  /// Appends Value's entries as additional children of Position.
  void AddData(const STRLIST& Position, const STRLIST& Value);
  /// Fills *StrlistBuffer with Position's direct children's data, or
  /// clears it if Position doesn't exist.
  void GetData(const STRLIST& Position, STRLIST *StrlistBuffer);
  /// Writes everything from Position down to a file. If it cannot be
  /// written, nothing is said.
  void SaveToFile(const STRING& FileName, const STRLIST& Position);
  /// Replaces everything below Position by what is in a file from
  /// SaveToFile(). A file that is not there leaves nothing.
  void LoadFromFile(const STRING& FileName, const STRLIST& Position);
  /// Adds what is in a file from SaveToFile() below Position.
  void AddFromFile(const STRING& FileName, const STRLIST& Position);
  /// Note: ProfileGetString() and ProfileWriteString() consider
  /// a comma-delimited string in Entry to be a list of values, and
  /// will store each as a separate node in the registry.  That is
  /// the deepest level of nesting that these two functions allow.
  /// For access to full nesting, I recommend using SetData()/AddData()
  /// and GetData().
  void ProfileGetString(const STRING& Section, const STRING& Entry,
			const STRING& Default, STRING *StringBuffer);
  /// Sets the value of Entry in Section. See ProfileGetString() for commas.
  void ProfileWriteString(const STRING& Section, const STRING& Entry,
			  const STRING& StringData);
  /// Note: ProfileLoadFromFile() and ProfileAddFromFile() also parse
  /// a comma-delimited list (e.g., tag=val1,val2,val3) into multiple nodes.
  void ProfileLoadFromFile(const STRING& FileName, const STRLIST& Position);
  /// Adds what is in an .ini file below Position.
  void ProfileAddFromFile(const STRING& FileName, const STRLIST& Position);
  /// Writes the whole tree in the form of an .ini file. FileName and
  /// Position are not used.
  void ProfileWrite(ostream& os, const STRING& FileName, const STRLIST& Position);
//  friend ostream & operator<<(ostream& os, const REGISTRY& Registry);
  /// Frees everything below, and the neighbours after this node.
  ~REGISTRY();

private:
  /// Writes this node, everything below it and the neighbours after it as
  /// nested tags.
  void PrintSgml(FILE* fp);
  /// Adds what is in an .ini file below this node. Lines that begin with #
  /// or ; are left out.
  void ProfileAddFromFile(const STRING& FileName);
  /// Replaces everything below this node by what is in a file from
  /// SaveToFile().
  void LoadFromFile(const STRING& FileName);
  /// Adds what is in a file from SaveToFile() below this node.
  void AddFromFile(const STRING& FileName);
//  void Print(ostream& os, const INT Level) const;
	/// Writes this node and everything below it: one line for each,
	/// with as many spaces in front as it is deep, and a +.
	void fprint(FILE* fp, const INT level = 0) const;
  /// Writes this node and everything below it in the form of an .ini file.
  void ProfilePrint(ostream& os, const INT Level) const;
  /// The nodes directly below this one.
  void GetData(STRLIST *StrlistBuffer);
  /// Removes everything below this node.
  void DeleteChildren();
  /// The node of this name directly below, or null. Capital and small
  /// letters are the same.
  REGISTRY* FindNode(const STRING& Position);
  /// The same, but it adds the node if there is none.
  REGISTRY* GetNode(const STRING& Position);
  /// The node at the end of a path of names, or null.
  REGISTRY* FindNode(const STRLIST& Position);
  /// The same, but it adds the nodes that are missing.
  REGISTRY* GetNode(const STRLIST& Position);
  /// Replaces the nodes directly below this one.
  void SetData(const STRLIST& Value);
  /// Adds nodes directly below this one, at the end.
  void AddData(const STRLIST& Value);
  STRING Data;
  REGISTRY* Next;
  REGISTRY* Child;
};

typedef REGISTRY* PREGISTRY;

/// Parses a simple `"<tag>...`</tag>"-nested meta-defaults file into a
/// REGISTRY tree rooted at a "meta" node, keyed by tag-name path.
REGISTRY*   parseMetaDefaults(const STRING& filename);

#endif
