/*@@@
File:		fieldvalue.hxx
Description:	Class FIELDVALUE - numbers, dates and areas of a field
@@@*/

#ifndef FIELDVALUE_HXX
#define FIELDVALUE_HXX

#include <stdio.h>
#include <string>
#include <vector>

#include "defs.hxx"
#include "string.hxx"

/// A value of a field that is not searched for words: a number, a time, or an
/// area on the map. In the file of the field, they come one after the other, in
/// the order in which the documents were indexed.
class FIELDVALUE {
public:
  /// What the values of a field are.
  enum KIND {
    WORDS,			// not here: the field is searched for words
    NUMBER,			// a number, or two from which it goes to which
    TIME,			// a date, or the first and the last day
    AREA			// west, north, east and south, in degrees
  };

  GPTYPE Gp;			// where it is among all documents
  DOUBLE Numbers[4];

  /// The kind for the type of a field, such as "DATE-RANGE".
  static KIND GetKind(const STRING& FieldType);
  /// How many of Numbers there are for such a type.
  static INT  GetSize(const STRING& FieldType);
  /// The first day of a date such as 1985 or 198502, or the last one. Others stay
  /// as they are, such as DATE_PRESENT.
  static DOUBLE Day(const DOUBLE Date, const bool Last);
  /// Adds this value to a file. False if that is not possible.
  bool        Write(FILE* Fp, const STRING& FieldType) const;
  /// Reads the values in a file, or only those of the documents from First to
  /// Last. If that is not possible, it says why, and returns none.
  static std::vector<FIELDVALUE> ReadAll(const STRING& FileName,
					 const STRING& FieldType,
					 const GPTYPE First = 0,
					 const GPTYPE Last = ~(GPTYPE)0);

  /// Reads what is searched for in a field of numbers or dates: a value; one
  /// after "<", "<=", ">", ">=" or "="; or two with ".." between them, of which
  /// one can be left out. The sign goes to Relation, as ZRelLT and so on, and
  /// if there is none, it stays as it was. False if this is no such thing.
  static bool ReadQuery(const std::string& Text, const KIND Kind,
			INT* Relation, DOUBLE* From, DOUBLE* To);
  /// Whether this number or time fits the one from From to To. Dates are days,
  /// such as 19850101. A value that goes from one to another begins before To
  /// for ZRelLE, for instance, and it ends before To for
  /// ZRelBeforeDuring_Strict.
  bool        Fits(const KIND Kind, const INT Relation, const DOUBLE From,
		   const DOUBLE To) const;
  /// Whether this area and another have a place in common. West can be more
  /// than east, if the area goes across the line where the date changes.
  bool        Meets(const DOUBLE North, const DOUBLE South, const DOUBLE West,
		    const DOUBLE East) const;
  /// The value as text, such as "1985-01-01". An area is north, south, west
  /// and east, as in a query.
  std::string GetText(const STRING& FieldType) const;
};

#endif
