/*@@@
File:		zipfile.hxx
Description:	Class ZIPFILE - reads the files in a ZIP file
@@@*/

#ifndef ZIPFILE_HXX
#define ZIPFILE_HXX

#include <map>
#include <stdio.h>
#include <string>

#include "defs.hxx"
#include "string.hxx"

// A ZIP file, which is what EPUB and Word files are. It reads what those two
// use: files that are stored as they are, or packed with "deflate". The file
// is not trusted: every length in it is checked, and what is too large is
// refused.
class ZIPFILE {
public:
  /// Opens a file and reads its table of contents. If that fails, GetError()
  /// says why.
  ZIPFILE(const STRING& FileName);
  /// Closes the file.
  ~ZIPFILE();
  /// What went wrong last, or an empty string.
  const std::string& GetError() const { return Error; }
  /// Whether there is a file with this name in it.
  bool Has(const std::string& Name) const;
  /// Unpacks the file with this name. If that fails it returns false, Data has
  /// what could be read, and GetError() says why. It unpacks no more than 256 MB in
  /// all.
  bool Read(const std::string& Name, std::string* Data);

  /// Unpacks text packed with "deflate" (RFC 1951). Returns false if it is
  /// damaged, or longer than Limit bytes. Data has what was read until then.
  static bool Inflate(const std::string& Packed, const size_t Limit,
		      std::string* Data);

private:
  ZIPFILE(const ZIPFILE&);
  ZIPFILE& operator=(const ZIPFILE&);
  /// Where a file is in the ZIP file, and how it is packed.
  struct MEMBER {
    UINT4 Method, Flags, Crc, Packed, Size, Offset;
  };
  /// Reads Length bytes at Offset. Returns false if they are not there.
  bool ReadAt(const GPTYPE Offset, const size_t Length, std::string* Data);
  /// Reads the table of contents.
  void ReadContents();
  /// The member with this name, in any case if there is no exact one, or null.
  const MEMBER* Find(const std::string& Name) const;

  PFILE  Fp;
  GPTYPE FileSize;
  std::map<std::string, MEMBER> Members;
  size_t Unpacked = 0;		// the size of all that Read() has unpacked
  std::string Error;
};

#endif
