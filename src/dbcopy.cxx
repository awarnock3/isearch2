/*@@@
File:		dbcopy.cxx
Description:	Changes a database on a copy, so that searches go on meanwhile
@@@*/

#include "dbcopy.hxx"
#include "common.hxx"
#include "dblock.hxx"
#include "idb.hxx"

#include <fstream>
#include <stdexcept>
#include <stdio.h>
#include <system_error>
#if !defined(_MSDOS) && !defined(_WIN32)
#include <sys/stat.h>
#include <unistd.h>
#endif

namespace fs = std::filesystem;

// The list of files while it is written.
static const CHR* const DraftFile = "list";
// In the folder of a complete copy. It has the names of all its files, one on
// each line. While it is there, the files may be moved, and Recover() goes on
// with that.
static const CHR* const ReadyFile = "ready";
// The folder for the old unpacked text, until it is deleted.
static const CHR* const OldFolder = "old";


/// Whether File is one that belongs to a run, not to the database.
static bool
IsTemporary(const std::string& File) {
  const std::string End = fs::path(File).extension().string();
  return End == DbExtTemp || End == DbExtIndexQueue1 ||
    End == DbExtIndexQueue2 || End == DbExtLock || End == DbExtUse;
}


/// Copies a file with its time, its rights and, if possible, its owner. If Link,
/// the new name is for the same file: for files that nothing writes to again.
static void
CopyFile(const fs::path& From, const fs::path& To, const bool Link) {
  std::error_code Problem;
  if (Link) {
    fs::create_hard_link(From, To, Problem);
    if (!Problem) return;
  }
  fs::copy_file(From, To);
  // OutdatedText() compares the time of unpacked text.
  fs::last_write_time(To, fs::last_write_time(From));
#if !defined(_MSDOS) && !defined(_WIN32)
  struct stat Info;
  if (stat(From.c_str(), &Info) == 0 &&
      chown(To.c_str(), Info.st_uid, Info.st_gid) != 0) {
    // Only root can do it. The copy then belongs to the user of the program.
  }
#endif
}


/// Copies a folder of unpacked text, with the folders in it.
static void
CopyFolder(const fs::path& From, const fs::path& To) {
  fs::create_directory(To, From);
  for (const auto& Entry : fs::directory_iterator(From)) {
    const fs::path Target = To / Entry.path().filename();
    if (fs::is_directory(Entry.symlink_status())) CopyFolder(Entry.path(), Target);
    else CopyFile(Entry.path(), Target, true);
  }
}


DBCOPY::~DBCOPY() {
  std::error_code Ignored;
  if (!Folder.empty()) fs::remove_all(Folder, Ignored);
}


void
DBCOPY::SetNames(const STRING& DbStem) {
  const fs::path Stem((const CHR*)DbStem);
  Home = Stem.parent_path().empty() ? fs::path(".") : Stem.parent_path();
  Name = Stem.filename().string();
  Folder = Home / (Name + DbExtUpdating);
}


STRING
DBCOPY::GetStem() const {
  return STRING((Folder / Name).c_str());
}


// The names of the files that belong to the database, without temporary ones and
// without the folder for unpacked text.
std::set<std::string>
DBCOPY::FilesOfDatabase() const {
  std::set<std::string> Names;
  for (const auto& Entry : fs::directory_iterator(Home)) {
    const std::string File = Entry.path().filename().string();
    if (IsDatabaseFile(Name.c_str(), File.c_str()) && !IsTemporary(File))
      Names.insert(File);
  }
  return Names;
}


void
DBCOPY::CopyFiles(const std::set<std::string>& Names) const {
  const std::string Index = Name + DbExtIndex;
  for (const std::string& File : Names) {
    // The parts of the original index are only read, or replaced as a whole.
    CopyFile(Home / File, Folder / File, File.compare(0, Index.size(), Index) == 0);
  }
  const std::string Unpacked = Name + DbExtUnpacked;
  if (fs::is_directory(Home / Unpacked))
    CopyFolder(Home / Unpacked, Folder / Unpacked);
}


GDT_BOOLEAN
DBCOPY::Start(const STRING& DbStem, const GDT_BOOLEAN WithFiles) {
#if defined(_MSDOS) || defined(_WIN32)
  (void)DbStem;
  (void)WithFiles;
  return GDT_FALSE;
#else
  if (!Recover(DbStem)) return GDT_FALSE;
  // From here on, the folder is not there, or it is that of this program.
  SetNames(DbStem);
  std::error_code Ignored;
  if (!fs::is_directory(Home, Ignored)) {
    Folder.clear();	// Iindex says it when it makes the first file
    return GDT_FALSE;
  }
  std::string Reason;
  try {
    std::set<std::string> Names;
    if (fs::is_symlink(Home / (Name + DbExtUnpacked)))
      Reason = Name + DbExtUnpacked + " is a symbolic link";
    if (WithFiles && Reason.empty()) {
      Names = FilesOfDatabase();
      const std::string Index = Name + DbExtIndex;
      uintmax_t Size = 0;
      for (const std::string& File : Names) {
	if (fs::is_symlink(Home / File))
	  Reason = File + " is a symbolic link";
	else if (File.compare(0, Index.size(), Index) != 0)
	  Size += fs::file_size(Home / File);
      }
      if (Reason.empty() && Size > fs::space(Home).available)
	Reason = "there is not enough space for a copy";
    }
    if (Reason.empty()) {
      fs::create_directory(Folder);
      if (WithFiles) CopyFiles(Names);
      return GDT_TRUE;
    }
  } catch (const std::exception& Problem) {
    Reason = Problem.what();
  }
  fs::remove_all(Folder, Ignored);
  Folder.clear();
  fflush(stdout);
  fprintf(stderr, "The database itself is changed, not a copy: %s.\n"
	  "Searches can fail until this has ended.\n", Reason.c_str());
  return GDT_FALSE;
#endif
}


GDT_BOOLEAN
DBCOPY::StartFrom(const STRING& DbStem, const STRING& Source) {
  DBCOPY Other;		// only for its names
  Other.SetNames(Source);
  Other.Folder.clear();
  SetNames(DbStem);
  try {
    fs::create_directory(Folder);
    for (const std::string& File : Other.FilesOfDatabase())
      CopyFile(Other.Home / File, Folder / (Name + File.substr(Other.Name.size())),
	       true);
    const std::string Unpacked = Other.Name + DbExtUnpacked;
    if (fs::is_directory(Other.Home / Unpacked))
      CopyFolder(Other.Home / Unpacked, Folder / (Name + DbExtUnpacked));
    return GDT_TRUE;
  } catch (const std::exception& Problem) {
    fflush(stdout);
    fprintf(stderr, "ERROR: %s.\n", Problem.what());
  }
  std::error_code Ignored;
  fs::remove_all(Folder, Ignored);
  Folder.clear();
  return GDT_FALSE;
}


// Moves the files that the list in ReadyFile names. It can be called again if the
// program was killed half-way.
GDT_BOOLEAN
DBCOPY::PutInPlace() {
  try {
    std::set<std::string> New;
    std::ifstream List(Folder / ReadyFile);
    for (std::string Line; std::getline(List, Line); ) New.insert(Line);
    if (New.empty()) throw std::runtime_error("the list of its files is empty");
    const std::string Settings = Name + DbExtDbInfo;
    const std::string Unpacked = Name + DbExtUnpacked;
    {
      DBEXCHANGE Exchange;
      Exchange.Take((Home / Name).c_str());
      for (const std::string& File : New) {
	if (File != Settings && File != Unpacked && fs::exists(Folder / File))
	  fs::rename(Folder / File, Home / File);
      }
      const bool HasNew = fs::exists(Folder / Unpacked);
      if ((HasNew || New.count(Unpacked) == 0) &&
	  fs::is_directory(fs::symlink_status(Home / Unpacked)))
	fs::rename(Home / Unpacked, Folder / OldFolder);
      if (HasNew) fs::rename(Folder / Unpacked, Home / Unpacked);
      for (const std::string& File : FilesOfDatabase()) {
	if (New.count(File) == 0) fs::remove(Home / File);
      }
      // The last one, because DBREADER looks at this file first.
      if (fs::exists(Folder / Settings))
	fs::rename(Folder / Settings, Home / Settings);
    }
    fs::remove(Folder / ReadyFile);
  } catch (const std::exception& Problem) {
    fflush(stdout);
    fprintf(stderr, "ERROR: The new files of the database are not all in place: %s.\n"
	    "They are in %s. The next Iindex or Iutil that changes\n"
	    "the database tries it again.\n", Problem.what(), Folder.c_str());
    Folder.clear();	// not to be deleted
    return GDT_FALSE;
  }
  std::error_code Ignored;
  fs::remove_all(Folder, Ignored);
  Folder.clear();
  return GDT_TRUE;
}


GDT_BOOLEAN
DBCOPY::Finish() {
  if (Folder.empty()) return GDT_TRUE;
  try {
    // Under another name first, so that half a list is never taken for a whole one.
    const fs::path Draft = Folder / DraftFile;
    std::ofstream List(Draft);
    for (const auto& Entry : fs::directory_iterator(Folder)) {
      const std::string File = Entry.path().filename().string();
      if (Entry.path() != Draft && !IsTemporary(File)) List << File << "\n";
    }
    List.close();
    if (!List) throw std::runtime_error("cannot write in " + Folder.string());
    fs::rename(Draft, Folder / ReadyFile);
  } catch (const std::exception& Problem) {
    fflush(stdout);
    fprintf(stderr, "ERROR: %s. The database was not changed.\n", Problem.what());
    return GDT_FALSE;
  }
  return PutInPlace();
}


GDT_BOOLEAN
DBCOPY::Recover(const STRING& DbStem) {
  DBCOPY Left;
  Left.SetNames(DbStem);
  std::error_code Ignored;
  if (!fs::is_directory(fs::symlink_status(Left.Folder, Ignored))) {
    Left.Folder.clear();
    return GDT_TRUE;
  }
  // Somebody may have a folder of that name for something else.
  for (fs::directory_iterator Entry(Left.Folder, Ignored), End;
       !Ignored && Entry != End; Entry.increment(Ignored)) {
    const std::string File = Entry->path().filename().string();
    if (File.compare(0, Left.Name.size() + 1, Left.Name + ".") != 0 &&
	File != ReadyFile && File != DraftFile && File != OldFolder) {
      fflush(stdout);
      fprintf(stderr, "ERROR: %s is not from Iindex, because %s is in it.\n"
	      "Move it away, or give the database another name.\n",
	      Left.Folder.c_str(), File.c_str());
      Left.Folder.clear();
      return GDT_FALSE;
    }
  }
  // Without the list, the destructor deletes the folder.
  if (!fs::exists(Left.Folder / ReadyFile, Ignored)) return GDT_TRUE;
  return Left.PutInPlace();
}
