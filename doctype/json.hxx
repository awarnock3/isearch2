/*@@@
File:		json.hxx
Description:	Class JSON - JSON data, one record or a list of records
@@@*/

#ifndef JSON_HXX
#define JSON_HXX

#include "fielddoc.hxx"

// Data in JSON. If the file is a list, in brackets, each part of it is a
// record. So is each value of a file with several one after the other. The
// option records=NAME, or NAME.NAME, says where the list is if it is inside
// an object.
//
// Each value is a field with the name it has in the file. AUTHOR.NAME is the
// "name" in the object "author", and AUTHOR all of that object. Names and the
// signs of JSON are not indexed.
class JSON : public FIELDDOC {
public:
  /// A document type for JSON files.
  JSON(PIDBOBJ DbParent);
  /// Makes a record of each part of the list, or of each value.
  void ParseRecords(const RECORD& FileRecord);
  /// Also takes out the names, "null", and codes such as "\n" and "\u00e9",
  /// as their letters are not part of the text.
  void ReplaceWithSpace(PCHR data, INT length);
  /// Finds the letters that are written as codes, such as "\u00e9".
  void FindEscapes(const CHR* Text, const INT Length,
		   std::vector<TEXTESCAPE>* Escapes);

protected:
  void FindValues(const STRING& FileName, const std::string& Text,
		  std::vector<VALUE>* Values, std::string* Error);
  /// Reads a value with its codes, such as "2025\/12\/22".
  bool ReadValue(const std::string& Type, const std::string& Text,
		 DOUBLE* Numbers) const;

private:
  /// Goes past one value of any kind. False if the file ends first.
  static GDT_BOOLEAN SkipValue(FILEREADER* File);
  /// Goes past the next name in an object, to its value. False if there is none.
  static GDT_BOOLEAN NextName(FILEREADER* File, std::string* Name);
  /// Tells the user, once, if a file that is one record has a long list in it.
  void SuggestList(FILEREADER* File, const STRING& FileName);
  /// Goes to the list that the option records=Path asks for. False if there is
  /// none.
  static GDT_BOOLEAN FindList(FILEREADER* File, const std::string& Path);

  bool Suggested;
};

typedef JSON* PJSON;

#endif
