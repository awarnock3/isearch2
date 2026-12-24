
/*
 * Copyright (c) 1992 The Regents of the University of California.
 * All rights reserved.
 *
 * Author:	Ray Larson, ray@sherlock.berkeley.edu
 *		School of Library and Information Studies, UC Berkeley
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 * 1. Redistributions of source code must retain the above copyright
 *    notice, this list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright
 *    notice, this list of conditions and the following disclaimer in the
 *    documentation and/or other materials provided with the distribution.
 * 3. All advertising materials mentioning features or use of this software
 *    must display the following acknowledgement:
 *	This product includes software developed by the University of
 *	California, Berkeley.
 * 4. Neither the name of the University nor the names of its contributors
 *    may be used to endorse or promote products derived from this software
 *    without specific prior written permission.
 *
 * THIS SOFTWARE IS PROVIDED BY THE REGENTS AND THE AUTHOR ``AS IS'' AND
 * ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 * ARE DISCLAIMED.  IN NO EVENT SHALL THE REGENTS OR CONTRIBUTORS BE LIABLE
 * FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
 * DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS
 * OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
 * HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT
 * LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY
 * OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF
 * SUCH DAMAGE.
 */
// ISEARCH2-CLEANUP: processed 2026-08-07
// See docs/PROCESSING_STATUS.md and docs/BUG_CATALOG.md.

#ifndef _MARCLIB_HXX
#define _MARCLIB_HXX

#include <stdio.h>
#include <ctype.h>
#include <fcntl.h>
#include <errno.h>

#include "marcdefs.hxx"
#include "memcntl.hxx"

// Free-function MARC record/field parsing library used by src/marc.cxx
// (its only current caller): read a raw MARC record off disk
// (ReadMARC/SeekMARC), parse it into the MARC_REC/MARC_FIELD/
// MARC_SUBFIELD tree (GetMARC/SetField/SetSubF), then look fields and
// subfields up by tag/code (GetField/GetSubf). extern "C" linkage is
// deliberately not restored here even though the original had it
// commented out: marclib.cxx's own definitions below use ordinary C++
// linkage, so declaring C linkage here would mismatch and fail to
// link.
  /// The number in the first n characters of s. n must be less than 10.
  INT4           GetNum(char *s,int n);
  /// Reads the subfields of a field from its data. Returns 1 if there are
  /// none.
  int            SetSubF(MARC_FIELD *f, char *dat);
  /// Adds a field to a record, from its entry in the directory of the
  /// record. Null if there is no memory.
  MARC_FIELD    *SetField(MARC_REC *rec, MARC_DIRENTRY_OVER *dir);
  /// Reads the next record from a file into buffer. Returns its length, or
  /// 0 at the end of the file. Nothing calls it.
  INT4           ReadMARC(int file,char *buffer, int buffsize);
  /// Goes to record number recnumber in a file, with the help of a second
  /// file that says where each begins. Nothing calls it.
  INT4           SeekMARC(int marcfile,int assocfile,int recnumber);
  /// Reads a record from its text. With copy, the record gets a copy of the
  /// text, and otherwise it refers to buffer. Null if that fails.
  MARC_REC      *GetMARC(char *buffer,INT4 lrecl,int copy);
  /// Copies a field up to its end, and adds a 0 byte. Returns the length
  /// with the 0 byte.
  int            fieldcopy(char *To, char *From);
  /// Puts characters that can be printed in place of the delimiters and
  /// control characters.
  void           codeconvert(char *string);
  /// The same for one character. Nothing calls it.
  char           charconvert(char c);
  /// Copies a subfield up to its end, and adds a 0 byte. With flag, bytes
  /// from 128 on are left out.
  int            subfcopy(char *To, char *From,int flag);
  /// Compares a tag with a pattern such as 24x, where x stands for any
  /// character. 0 if they match.
  int            tagcmp(const char *pattag, const char *comptag);
  /// The first field with this tag, from startf on, or from the start of
  /// the record if startf is null. Its text goes to buffer, unless that is
  /// null.
  MARC_FIELD    *GetField(MARC_REC *rec,MARC_FIELD *startf,
		       char *buffer,const char *tag);
  /// The first subfield of a field with this code, or null. Its text goes
  /// to buffer, unless that is null.
  MARC_SUBFIELD *GetSubf(MARC_FIELD *f, char *buffer, char code);
  /// Turns a Library of Congress call number into a form that can be
  /// sorted. Nothing calls it.
  char          *normalize(char *in, char *out);
/*
#ifdef __cplusplus
}
#endif
*/
#endif
