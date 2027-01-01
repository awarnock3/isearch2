/*@@@
File:		zipfile.cxx
Description:	Class ZIPFILE - reads the files in a ZIP file
@@@*/

#include <algorithm>
#include <ctype.h>
#include <vector>

#include "isearch.hxx"
#include "common.hxx"
#include "zipfile.hxx"

// A part that is larger than this when it is unpacked is not text. A small ZIP
// file can be made to unpack to any size.
static const size_t MaxUnpacked = 256 * 1024 * 1024;

/// The number in two bytes, the low one first.
static UINT4
Two(const std::string& Data, const size_t At) {
  return (UINT4)(UCHR)Data[At] | (UINT4)(UCHR)Data[At+1] << 8;
}

/// The number in four bytes, the low ones first.
static UINT4
Four(const std::string& Data, const size_t At) {
  return Two(Data, At) | Two(Data, At + 2) << 16;
}


// --------------------------------------------------------------- Inflate

// Takes bits from packed text, the lowest of each byte first.
class BITREADER {
public:
  /// Reads from Text, which has to stay there.
  BITREADER(const std::string& Text)
    : Data(Text), Next(0), Held(0), Count(0), AtEnd(false) {}
  /// The next Bits bits (at most 16) as a number. After the end it is 0, and
  /// IsPastEnd() is true.
  UINT4 Get(const INT Bits) {
    while (Count < Bits) {
      if (Next >= Data.size()) {
	AtEnd = true;
	return 0;
      }
      Held |= (UINT4)(UCHR)Data[Next++] << Count;
      Count += 8;
    }
    const UINT4 Result = Held & ((1U << Bits) - 1);
    Held >>= Bits;
    Count -= Bits;
    return Result;
  }
  /// Whether more was asked for than there is.
  bool IsPastEnd() const { return AtEnd; }
  /// Goes to the next whole byte and copies Length bytes from there.
  bool Copy(const size_t Length, std::string* Out) {
    Next -= (size_t)(Count / 8);
    Held = 0;
    Count = 0;
    const size_t There = std::min(Length, Data.size() - Next);
    Out->append(Data, Next, There);
    Next += There;
    return There == Length;
  }
  /// Forgets the bits up to the next whole byte.
  void Align() {
    Held >>= Count % 8;
    Count -= Count % 8;
  }

private:
  const std::string& Data;
  size_t Next;
  UINT4  Held;			// bits that were read and not taken yet
  INT    Count;			// of them
  bool   AtEnd;
};


// A Huffman code: the more often a symbol occurs, the fewer bits it has.
class HUFFMAN {
public:
  /// Makes the code from the number of bits of each symbol, 0 for those that
  /// do not occur. Returns false if there cannot be such a code.
  bool Set(const UCHR* Lengths, const INT Symbols) {
    std::fill(Counts, Counts + 16, 0);
    for (INT x = 0; x < Symbols; x++) Counts[Lengths[x]]++;
    Counts[0] = 0;
    INT Left = 1;
    for (INT Bits = 1; Bits < 16; Bits++) {
      Left = Left * 2 - Counts[Bits];
      if (Left < 0) return false;
    }
    INT Starts[16];
    Starts[1] = 0;
    for (INT Bits = 1; Bits < 15; Bits++)
      Starts[Bits+1] = Starts[Bits] + Counts[Bits];
    Order.assign((size_t)Symbols, 0);
    for (INT x = 0; x < Symbols; x++)
      if (Lengths[x]) Order[(size_t)Starts[Lengths[x]]++] = x;
    return true;
  }
  /// The next symbol, or -1 if there is none with these bits.
  INT Next(BITREADER* Bits) const {
    INT Code = 0, First = 0, Index = 0;
    for (INT Length = 1; Length < 16; Length++) {
      Code |= (INT)Bits->Get(1);
      if (Bits->IsPastEnd()) return -1;
      if (Code - First < Counts[Length])
	return Order[(size_t)(Index + Code - First)];
      Index += Counts[Length];
      First = (First + Counts[Length]) * 2;
      Code *= 2;
    }
    return -1;
  }

private:
  INT Counts[16];		// of the symbols with that many bits
  std::vector<INT> Order;	// the symbols, those with the fewest bits first
};


/// Reads the two codes at the start of a block that has its own.
static bool
ReadCodes(BITREADER* Bits, HUFFMAN* Letters, HUFFMAN* Distances) {
  static const UCHR Order[19] =
    { 16,17,18,0,8,7,9,6,10,5,11,4,12,3,13,2,14,1,15 };
  const INT LetterCount = (INT)Bits->Get(5) + 257;
  const INT DistanceCount = (INT)Bits->Get(5) + 1;
  const INT LengthCount = (INT)Bits->Get(4) + 4;
  if (LetterCount > 286 || DistanceCount > 30) return false;
  UCHR Lengths[320] = { 0 };
  for (INT x = 0; x < LengthCount; x++) Lengths[Order[x]] = (UCHR)Bits->Get(3);
  HUFFMAN Code;
  if (!Code.Set(Lengths, 19)) return false;
  std::fill(Lengths, Lengths + 320, 0);
  for (INT x = 0; x < LetterCount + DistanceCount; ) {
    const INT Symbol = Code.Next(Bits);
    if (Symbol < 0) return false;
    if (Symbol < 16) {
      Lengths[x++] = (UCHR)Symbol;
      continue;
    }
    if (Symbol == 16 && x == 0) return false;
    const UCHR Same = (Symbol == 16) ? Lengths[x-1] : 0;
    INT Times = (Symbol == 16) ? 3 + (INT)Bits->Get(2)
      : (Symbol == 17) ? 3 + (INT)Bits->Get(3) : 11 + (INT)Bits->Get(7);
    if (x + Times > LetterCount + DistanceCount) return false;
    while (Times-- > 0) Lengths[x++] = Same;
  }
  return Lengths[256] != 0 && Letters->Set(Lengths, LetterCount) &&
    Distances->Set(Lengths + LetterCount, DistanceCount);
}


bool
ZIPFILE::Inflate(const std::string& Packed, const size_t Limit,
		 std::string* Data) {
  static const INT LengthBase[29] = { 3,4,5,6,7,8,9,10,11,13,15,17,19,23,27,31,
    35,43,51,59,67,83,99,115,131,163,195,227,258 };
  static const INT LengthBits[29] = { 0,0,0,0,0,0,0,0,1,1,1,1,2,2,2,2,
    3,3,3,3,4,4,4,4,5,5,5,5,0 };
  static const INT DistanceBase[30] = { 1,2,3,4,5,7,9,13,17,25,33,49,65,97,129,
    193,257,385,513,769,1025,1537,2049,3073,4097,6145,8193,12289,16385,24577 };
  Data->clear();
  BITREADER Bits(Packed);
  for (bool Last = false; !Last; ) {
    Last = Bits.Get(1) != 0;
    const UINT4 Kind = Bits.Get(2);
    if (Bits.IsPastEnd() || Kind == 3) return false;
    if (Kind == 0) {
      Bits.Align();
      const UINT4 Length = Bits.Get(16);
      if (Bits.Get(16) != (Length ^ 0xFFFF) || Bits.IsPastEnd() ||
	  Data->size() + Length > Limit || !Bits.Copy(Length, Data))
	return false;
      continue;
    }
    HUFFMAN Letters, Distances;
    if (Kind == 2) {
      if (!ReadCodes(&Bits, &Letters, &Distances)) return false;
    } else {
      UCHR Lengths[288];
      for (INT x = 0; x < 288; x++)
	Lengths[x] = (x < 144) ? 8 : (x < 256) ? 9 : (x < 280) ? 7 : 8;
      Letters.Set(Lengths, 288);
      std::fill(Lengths, Lengths + 30, 5);
      Distances.Set(Lengths, 30);
    }
    for (;;) {
      INT Symbol = Letters.Next(&Bits);
      if (Symbol == 256) break;
      if (Symbol < 0 || Symbol > 285 || Data->size() >= Limit) return false;
      if (Symbol < 256) {
	*Data += (char)Symbol;
	continue;
      }
      Symbol -= 257;
      const size_t Length =
	(size_t)(LengthBase[Symbol] + (INT)Bits.Get(LengthBits[Symbol]));
      Symbol = Distances.Next(&Bits);
      if (Symbol < 0 || Symbol > 29) return false;
      const size_t Distance = (size_t)DistanceBase[Symbol] +
	Bits.Get(Symbol < 4 ? 0 : Symbol / 2 - 1);
      if (Bits.IsPastEnd() || Distance > Data->size() ||
	  Data->size() + Length > Limit)
	return false;
      // The two pieces may overlap, so byte by byte.
      for (size_t x = 0; x < Length; x++)
	*Data += (*Data)[Data->size() - Distance];
    }
  }
  return true;
}


/// The check sum that ZIP files have for each file in them.
static UINT4
Crc32(const std::string& Data) {
  static UINT4 Table[256];
  if (Table[1] == 0) {
    for (UINT4 x = 0; x < 256; x++) {
      UINT4 Value = x;
      for (INT Bit = 0; Bit < 8; Bit++)
	Value = (Value & 1) ? 0xEDB88320U ^ (Value >> 1) : Value >> 1;
      Table[x] = Value;
    }
  }
  UINT4 Result = 0xFFFFFFFFU;
  for (const char c : Data)
    Result = Table[(Result ^ (UCHR)c) & 0xFF] ^ (Result >> 8);
  return Result ^ 0xFFFFFFFFU;
}


// --------------------------------------------------------------- ZIPFILE

ZIPFILE::ZIPFILE(const STRING& FileName)
  : Fp(fopen(FileName, "rb")), FileSize(0) {
  if (!Fp) {
    Error = "it cannot be opened";
    return;
  }
  Fseek64(Fp, 0L, SEEK_END);
  const FOFF Size = Ftell64(Fp);
  FileSize = (Size > 0) ? (GPTYPE)Size : 0;
  ReadContents();
}


ZIPFILE::~ZIPFILE() {
  if (Fp) fclose(Fp);
}


bool
ZIPFILE::ReadAt(const GPTYPE Offset, const size_t Length, std::string* Data) {
  Data->clear();
  if (Offset > FileSize || Length > FileSize - Offset) return false;
  if (Length == 0) return true;
  Data->resize(Length);
  if (Fseek64(Fp, (FOFF)Offset, SEEK_SET) != 0) return false;
  Data->resize(fread(&(*Data)[0], 1, Length, Fp));
  return Data->size() == Length;
}


void
ZIPFILE::ReadContents() {
  std::string Data;
  if (FileSize == 0) {
    Error = "it is empty";
    return;
  }
  // Some sites send a message, such as "too many downloads", in place of a file.
  ReadAt(0, (size_t)std::min(FileSize, (GPTYPE)200), &Data);
  if (Data.compare(0, 2, "PK") != 0) {
    std::string Start;
    for (const char c : Data) {
      if ((UCHR)c < ' ' && !isspace((UCHR)c)) {	// it is not a text
	Start.clear();
	break;
      }
      if (Start.size() < 60) Start += isspace((UCHR)c) ? ' ' : c;
    }
    Error = "it is not a ZIP file";
    if (!Start.empty()) Error += ", but a text that begins with \"" + Start + "\"";
  }
  Data.resize(8);
  if (Data == "\xD0\xCF\x11\xE0\xA1\xB1\x1A\xE1") {
    Error = "it is a file of an old version of Word, or it has a password";
    return;
  }
  if (!Error.empty()) return;
  // The place of the table of contents is at the end, before a comment.
  const size_t Tail = (size_t)std::min(FileSize, (GPTYPE)(22 + 65535));
  ReadAt(FileSize - Tail, Tail, &Data);
  const size_t Found = Data.rfind(std::string("PK\5\6", 4));
  if (Found == std::string::npos || Data.size() - Found < 22) {
    Error = "it is damaged: its end is missing";
    return;
  }
  const UINT4 Count = Two(Data, Found + 10);
  const UINT4 Size = Four(Data, Found + 12), Offset = Four(Data, Found + 16);
  if (Offset == 0xFFFFFFFFU || Count == 0xFFFF) {
    Error = "it is a ZIP file of more than 4 GB, or with more than 65,000 files";
    return;
  }
  if (!ReadAt(Offset, Size, &Data)) {
    Error = "it is damaged: it has no table of contents";
    return;
  }
  size_t At = 0;
  for (UINT4 x = 0; x < Count; x++) {
    if (At + 46 > Data.size() || Four(Data, At) != 0x02014B50U) break;
    const size_t NameLength = Two(Data, At + 28);
    if (At + 46 + NameLength > Data.size()) break;
    MEMBER Member;
    Member.Flags = Two(Data, At + 8);
    Member.Method = Two(Data, At + 10);
    Member.Crc = Four(Data, At + 16);
    Member.Packed = Four(Data, At + 20);
    Member.Size = Four(Data, At + 24);
    Member.Offset = Four(Data, At + 42);
    std::string Name = Data.substr(At + 46, NameLength);
    // Some programs on Windows write these.
    std::replace(Name.begin(), Name.end(), '\\', '/');
    Members[Name] = Member;
    At += 46 + NameLength + Two(Data, At + 30) + Two(Data, At + 32);
  }
  if (Members.empty()) Error = "it is damaged: it has no table of contents";
}


const ZIPFILE::MEMBER*
ZIPFILE::Find(const std::string& Name) const {
  const auto Exact = Members.find(Name);
  if (Exact != Members.end()) return &Exact->second;
  for (const auto& Member : Members) {
    if (Member.first.size() == Name.size() &&
	std::equal(Name.begin(), Name.end(), Member.first.begin(),
		   [](const char a, const char b) {
		     return tolower((UCHR)a) == tolower((UCHR)b); }))
      return &Member.second;
  }
  return nullptr;
}


bool
ZIPFILE::Has(const std::string& Name) const {
  return Find(Name) != nullptr;
}


bool
ZIPFILE::Read(const std::string& Name, std::string* Data) {
  Data->clear();
  Error.clear();
  const MEMBER* Member = Find(Name);
  std::string Head, Packed;
  if (!Member) {
    Error = "there is no '" + Name + "' in it";
  } else if (Member->Flags & 1) {
    Error = "it has a password";
  } else if (Member->Method != 0 && Member->Method != 8) {
    Error = "'" + Name + "' in it is packed in a way that is not supported";
  } else if (Member->Size > MaxUnpacked) {
    Error = "'" + Name + "' in it is larger than 256 MB";
  } else if (Member->Size > MaxUnpacked - Unpacked) {
    // BUGFIX #1 (docs/BUG_CATALOG.md#doctypezipfilecxx): a book of 3 MB could take
    // 1.2 GB on the disk and 2.4 GB of memory. The limit was only for each file in it.
    Error = "the files in it are larger than 256 MB together";
  } else if (!ReadAt(Member->Offset, 30, &Head) ||
	     Four(Head, 0) != 0x04034B50U ||
	     !ReadAt((GPTYPE)Member->Offset + 30 + Two(Head, 26) + Two(Head, 28),
		     Member->Packed, &Packed)) {
    Error = "'" + Name + "' in it is damaged";
  } else {
    Unpacked += Member->Size;
    bool Good = true;
    if (Member->Method == 8) Good = Inflate(Packed, Member->Size, Data);
    else Data->swap(Packed);
    if (!Good || Data->size() != Member->Size || Crc32(*Data) != Member->Crc)
      Error = "'" + Name + "' in it is damaged";
  }
  return Error.empty();
}
