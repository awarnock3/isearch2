// $Id: date.hxx,v 1.4 1998/05/12 16:48:57 cnidr Exp $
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
File:		date.hxx
Version:	$Revision: 1.4 $
Description:	Class SRCH_DATE - Isearch Date data structures class
Author:		Archie Warnock (warnock@clark.net), A/WWW Enterprises
@@@*/

// ISEARCH2-CLEANUP: processed 2026-08-07
// See docs/PROCESSING_STATUS.md and docs/BUG_CATALOG.md.

#ifndef DATE_HXX
#define DATE_HXX

#include "defs.hxx"
#include "string.hxx"

// DATE Routines

const DOUBLE YEAR_LOWER   =        99.0;
const DOUBLE MONTH_LOWER  =     99999.0;
const DOUBLE DAY_LOWER    =   9999999.0;

const DOUBLE YEAR_UPPER   =     10000.0;
const DOUBLE MONTH_UPPER  =   1000000.0;
const DOUBLE DAY_UPPER    = 100000000.0;

const DOUBLE DATE_ERROR   = -99999999.0;
const DOUBLE DATE_UNKNOWN = -99999998.0;

const DOUBLE DATE_PRESENT = 100000001.0;

enum Date_Precision { BAD_DATE=-1, YEAR_PREC, MONTH_PREC, DAY_PREC };
enum Date_Match { MATCH_ERROR=-1, BEFORE, BEFORE_DURING, DURING_EQUALS, 
		  DURING_AFTER, AFTER };

// A date stored as a single DOUBLE in YYYY, YYYYMM, or YYYYMMDD
// format (d_date), with d_prec recording which of the three it is so
// comparisons between dates of different granularity can trim the
// more precise one down first (see DateCompare()). A default-
// constructed SRCH_DATE (d_date == DATE_ERROR, d_prec == BAD_DATE)
// reads as invalid until assigned a real value.
class SRCH_DATE

{
  friend class DATERANGE;
public:
  /// No date: DATE_ERROR.
  SRCH_DATE();
  /// A copy of another date.
  SRCH_DATE(const SRCH_DATE& OtherDate);
  /// A date from a number such as 1998, 199806 or 19980615.
  SRCH_DATE(const DOUBLE FloatVal);
  /// A date from text such as 19980615. Text after the number is ignored.
  SRCH_DATE(const STRING& String);
  /// The same from a C string.
  SRCH_DATE(const CHR* CString);
  /// The same from a LONG.
  SRCH_DATE(const LONG LongVal);
  /// The same from an INT.
  SRCH_DATE(const INT IntVal);

  /// Copies another date.
  SRCH_DATE&          operator=(const SRCH_DATE& OtherDate);
  /// The date as a number, such as 19980615.
  DOUBLE         GetValue() const { return d_date; }
  /// Whether the date is a year, a year and month, or a day. BAD_DATE if it
  /// is none of them.
  Date_Precision GetPrecision() const { return d_prec; }

  /// Whether it is only a year.
  GDT_BOOLEAN IsYearDate();
  /// Whether it is a year and month.
  GDT_BOOLEAN IsMonthDate();
  /// Whether it is a year, month and day.
  GDT_BOOLEAN IsDayDate();
  /// Whether it is no date.
  GDT_BOOLEAN IsBogusDate();
  /// Whether it is a date. The month and day are not checked.
  GDT_BOOLEAN IsValidDate();

  /// Takes off the day. False, and no change, for a year.
  GDT_BOOLEAN TrimToMonth();
  /// Takes off the month and the day.
  GDT_BOOLEAN TrimToYear();

  /// Makes a year into its January. False, and no change, for a day.
  GDT_BOOLEAN PromoteToMonthStart();
  /// Makes a year into its December. False, and no change, for a day.
  GDT_BOOLEAN PromoteToMonthEnd();
  /// Makes a year or a month into its first day.
  GDT_BOOLEAN PromoteToDayStart();
  /// Makes a year or a month into its last day, which is always the 31st.
  GDT_BOOLEAN PromoteToDayEnd();

  // Sets this to today's local date (YYYYMMDD, DAY_PREC), or an error
  // state (see BUGFIX #2 in source) if strftime() can't format it.
  void        GetTodaysDate();
  
  /// Whether this date is before the other one. If one of them is less
  /// exact, both are compared only that far.
  GDT_BOOLEAN IsBefore(const SRCH_DATE& OtherDate) const;
  /// Whether both dates are the same, as far as the less exact one goes:
  /// 1998 and 19980615 are.
  GDT_BOOLEAN Equals(const SRCH_DATE& OtherDate) const;
  /// The same as Equals().
  GDT_BOOLEAN IsDuring(const SRCH_DATE& OtherDate) const;
  /// Whether this date is after the other one. If one of them is less
  /// exact, both are compared only that far.
  GDT_BOOLEAN IsAfter(const SRCH_DATE& OtherDate) const;

  /// Does nothing.
  ~SRCH_DATE();

private:
  /// Reads a date such as 1986, 1986-02, 1986-02-01 or 19860201. What is after
  /// it, such as "T12:00:00Z", does not count.
  void        Read(const char* Text);
  // Methods
  /// Works out from the size of the number whether it is a year, a month or
  /// a day.
  void        SetPrecision();
  /// How this date relates to the other one, for IsBefore() and the others.
  /// MATCH_ERROR if one of them is no date.
  Date_Match  DateCompare(const SRCH_DATE& OtherDate) const;


  // Data
  DOUBLE            d_date;  // A float w/ format YYYY, YYYYMM or YYYYMMDD
  Date_Precision    d_prec;

};

typedef SRCH_DATE* PSRCH_DATE;

class DATERANGE
{
public:
  /// A range without dates.
  DATERANGE();
  /// A range from one date to another.
  DATERANGE(const SRCH_DATE& NewStart, const SRCH_DATE& NewEnd);
  /// A range of one date.
  DATERANGE(const SRCH_DATE& NewDate);
  /// A range from text with two dates and a space, slash or comma between.
  /// If there is only one, the range is no date at all.
  DATERANGE(const STRING& DateString);
  /// The same from a C string.
  DATERANGE(const CHR* DateString);

  /// The first date.
  SRCH_DATE  GetStart() { return d_start; }
  /// The last date.
  SRCH_DATE  GetEnd() { return d_end; }

  /// Sets the first date.
  void  SetStart(const SRCH_DATE& NewStart)   { d_start = NewStart; }
  /// Sets the first date from a number.
  void  SetStart(const DOUBLE NewStart)  { d_start = NewStart; }
  /// Sets the first date from a C string.
  void  SetStart(const CHR* NewStart)    { d_start = NewStart; }
  /// Sets the first date from a STRING.
  void  SetStart(const STRING& NewStart) { d_start = NewStart; }

  /// Sets the last date.
  void  SetEnd(const SRCH_DATE& NewEnd)       { d_end = NewEnd; }
  /// Sets the last date from a number.
  void  SetEnd(const DOUBLE NewEnd)      { d_end = NewEnd; }
  /// Sets the last date from a C string.
  void  SetEnd(const CHR* NewEnd)        { d_end = NewEnd; }
  /// Sets the last date from a STRING.
  void  SetEnd(const STRING& NewEnd)     { d_end = NewEnd; }

  /// True iff TestDate falls within [d_start, d_end], inclusive.
  GDT_BOOLEAN Contains(const SRCH_DATE& TestDate) const;

  /// Does nothing.
  ~DATERANGE();

private:
  SRCH_DATE d_start;
  SRCH_DATE d_end;

};

typedef DATERANGE* PDATERANGE;
#endif
