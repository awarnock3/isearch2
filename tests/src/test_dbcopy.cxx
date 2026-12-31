// Tests for src/dbcopy.cxx and the locks for it in src/dblock.cxx: a database is
// changed on a copy, and searches go on in the old files meanwhile.
#include "catch_amalgamated.hpp"
#include "dbcopy.hxx"
#include "dblock.hxx"

#include <atomic>
#include <chrono>
#include <fstream>
#include <map>
#include <sstream>
#include <thread>
#include <unistd.h>

namespace fs = std::filesystem;
using CLOCK = std::chrono::steady_clock;

/// A new folder with the files of a database, removed at the end of the test.
struct COPYFOLDER {
  fs::path Path;
  COPYFOLDER() {
    Path = fs::temp_directory_path() / ("dbcopy-" + std::to_string(getpid()));
    fs::remove_all(Path);
    fs::create_directories(Path / "DB.unpacked/books");
    for (const char* File : {"DB.dbi", "DB.mdb", "DB.dfd", "DB.num", "DB.inx.1",
			     "DB.inx.2", "DB.001", "DB.002", "DB.syn",
			     "DB.unpacked/books/a.epub.txt"})
      Write(File, std::string("old ") + File);
    // These are not files of the database.
    for (const char* File : {"DB.gils", "DB.txt", "DB2.dbi", "DB.old.dbi", "a.txt"})
      Write(File, "other");
  }
  ~COPYFOLDER() { fs::remove_all(Path); }
  STRING Db() const { return STRING((Path / "DB").c_str()); }
  void Write(const fs::path& File, const std::string& Text) const {
    std::ofstream(Path / File) << Text;
  }
  /// The names and contents of all files.
  std::map<std::string, std::string> All() const {
    std::map<std::string, std::string> Result;
    for (const auto& Entry : fs::recursive_directory_iterator(Path)) {
      if (!Entry.is_regular_file()) continue;
      std::ostringstream Text;
      Text << std::ifstream(Entry.path()).rdbuf();
      Result[fs::relative(Entry.path(), Path).string()] = Text.str();
    }
    return Result;
  }
  /// Changes the copy as a program would: new contents, one part instead of two,
  /// one field less, and another book.
  void Change(const std::string& Stem) const {
    const fs::path Copy(Stem);
    const fs::path Folder = Copy.parent_path();
    for (const char* File : {"DB.dbi", "DB.mdb", "DB.dfd", "DB.inx", "DB.001",
			     "DB.syn"}) {
      fs::remove(Folder / File);
      std::ofstream(Folder / File) << "new " << File;
    }
    for (const char* File : {"DB.num", "DB.inx.1", "DB.inx.2", "DB.002"})
      fs::remove(Folder / File);
    fs::remove_all(Folder / "DB.unpacked/books");
    fs::create_directories(Folder / "DB.unpacked/more");
    std::ofstream(Folder / "DB.unpacked/more/b.epub.txt") << "new book";
  }
  /// What is to be there after Change() and Finish().
  static std::map<std::string, std::string> Changed() {
    return {{"DB.dbi", "new DB.dbi"}, {"DB.mdb", "new DB.mdb"},
	    {"DB.dfd", "new DB.dfd"}, {"DB.inx", "new DB.inx"},
	    {"DB.001", "new DB.001"}, {"DB.syn", "new DB.syn"}, {"DB.use", ""},
	    {"DB.unpacked/more/b.epub.txt", "new book"},
	    {"DB.gils", "other"}, {"DB.txt", "other"}, {"DB2.dbi", "other"},
	    {"DB.old.dbi", "other"}, {"a.txt", "other"}};
  }
};


TEST_CASE("DBCOPY: the database stays as it was until Finish()", "[dbcopy]") {
  COPYFOLDER Folder;
  const auto Before = Folder.All();
  DBCOPY Copy;
  REQUIRE(Copy.Start(Folder.Db(), GDT_TRUE));
  const fs::path Stem((const CHR*)Copy.GetStem());
  CHECK(Stem.filename() == "DB");
  CHECK(fs::exists(Stem.parent_path() / "DB.mdb"));
  CHECK(fs::exists(Stem.parent_path() / "DB.unpacked/books/a.epub.txt"));
  CHECK_FALSE(fs::exists(Stem.parent_path() / "DB.gils"));
  Folder.Change(Stem.string());
  auto Now = Folder.All();
  for (const auto& File : Before) CHECK(Now[File.first] == File.second);
  REQUIRE(Copy.Finish());
  CHECK(Folder.All() == COPYFOLDER::Changed());
  CHECK_FALSE(fs::exists(Folder.Path / "DB.updating"));
}

TEST_CASE("DBCOPY: without Finish() nothing changes", "[dbcopy]") {
  COPYFOLDER Folder;
  const auto Before = Folder.All();
  {
    DBCOPY Copy;
    REQUIRE(Copy.Start(Folder.Db(), GDT_TRUE));
    Folder.Change((const CHR*)Copy.GetStem());
  }
  CHECK(Folder.All() == Before);
}

TEST_CASE("DBCOPY: a new database does not need the old files", "[dbcopy]") {
  COPYFOLDER Folder;
  DBCOPY Copy;
  REQUIRE(Copy.Start(Folder.Db(), GDT_FALSE));
  const fs::path Work = fs::path((const CHR*)Copy.GetStem()).parent_path();
  CHECK(fs::is_empty(Work));
  std::ofstream(Work / "DB.dbi") << "new";
  std::ofstream(Work / "DB.iq1") << "left over";
  REQUIRE(Copy.Finish());
  const auto Now = Folder.All();
  CHECK(Now.at("DB.dbi") == "new");
  CHECK(Now.count("DB.iq1") == 0);
  CHECK(Now.count("DB.mdb") == 0);
  CHECK_FALSE(fs::exists(Folder.Path / "DB.unpacked"));
  CHECK(Now.at("DB.txt") == "other");
}

TEST_CASE("DBCOPY: files keep their time and their rights", "[dbcopy]") {
  COPYFOLDER Folder;
  const auto Time = fs::file_time_type::clock::now() - std::chrono::hours(50);
  const auto Rights = fs::perms::owner_read | fs::perms::owner_write;
  fs::last_write_time(Folder.Path / "DB.mdb", Time);
  fs::permissions(Folder.Path / "DB.mdb", Rights);
  DBCOPY Copy;
  REQUIRE(Copy.Start(Folder.Db(), GDT_TRUE));
  REQUIRE(Copy.Finish());
  CHECK(fs::last_write_time(Folder.Path / "DB.mdb") == Time);
  CHECK(fs::status(Folder.Path / "DB.mdb").permissions() == Rights);
}

TEST_CASE("DBCOPY: Recover() finishes from every point", "[dbcopy]") {
  // The program is killed after so many of the steps in PutInPlace().
  for (int Steps = 0; Steps <= 13; Steps++) {
    CAPTURE(Steps);
    COPYFOLDER Folder;
    const fs::path Work = Folder.Path / "DB.updating";
    {
      DBCOPY Copy;
      REQUIRE(Copy.Start(Folder.Db(), GDT_TRUE));
      Folder.Change((const CHR*)Copy.GetStem());
      // The destructor is not to delete it.
      fs::rename(Work, Folder.Path / "kept");
    }
    fs::rename(Folder.Path / "kept", Work);
    std::ofstream(Work / "ready")
      << "DB.001\nDB.dbi\nDB.dfd\nDB.inx\nDB.mdb\nDB.syn\nDB.unpacked\n";
    int Step = 0;
    for (const char* File : {"DB.001", "DB.dfd", "DB.inx", "DB.mdb", "DB.syn"})
      if (Step++ < Steps) fs::rename(Work / File, Folder.Path / File);
    if (Step++ < Steps) fs::rename(Folder.Path / "DB.unpacked", Work / "old");
    if (Step++ < Steps) fs::rename(Work / "DB.unpacked", Folder.Path / "DB.unpacked");
    for (const char* File : {"DB.002", "DB.inx.1", "DB.inx.2", "DB.num"})
      if (Step++ < Steps) fs::remove(Folder.Path / File);
    if (Step++ < Steps) fs::rename(Work / "DB.dbi", Folder.Path / "DB.dbi");
    if (Step++ < Steps) fs::remove(Work / "ready");
    REQUIRE(DBCOPY::Recover(Folder.Db()));
    CHECK(Folder.All().size() + (Steps == 13 ? 1 : 0) >= COPYFOLDER::Changed().size());
    auto Now = Folder.All();
    Now["DB.use"] = "";
    CHECK(Now == COPYFOLDER::Changed());
    CHECK_FALSE(fs::exists(Work));
  }
}

TEST_CASE("DBCOPY: Recover() deletes a copy that is not complete", "[dbcopy]") {
  COPYFOLDER Folder;
  const auto Before = Folder.All();
  Folder.Write("DB.dbi", "old DB.dbi");
  fs::create_directory(Folder.Path / "DB.updating");
  Folder.Write("DB.updating/DB.dbi", "half");
  Folder.Write("DB.updating/list", "DB.dbi\n");
  CHECK(DBCOPY::Recover(Folder.Db()));
  CHECK(Folder.All() == Before);
  CHECK(DBCOPY::Recover(Folder.Db()));
}

TEST_CASE("DBCOPY: a folder of somebody else is not deleted", "[dbcopy]") {
  COPYFOLDER Folder;
  fs::create_directory(Folder.Path / "DB.updating");
  Folder.Write("DB.updating/thesis.txt", "ten years of work");
  const auto Before = Folder.All();
  CHECK_FALSE(DBCOPY::Recover(Folder.Db()));
  DBCOPY Copy;
  CHECK_FALSE(Copy.Start(Folder.Db(), GDT_FALSE));
  CHECK(Folder.All() == Before);
}

TEST_CASE("DBCOPY: no copy if a file is a symbolic link", "[dbcopy]") {
  COPYFOLDER Folder;
  fs::rename(Folder.Path / "DB.mdb", Folder.Path / "elsewhere");
  fs::create_symlink("elsewhere", Folder.Path / "DB.mdb");
  DBCOPY Copy;
  CHECK_FALSE(Copy.Start(Folder.Db(), GDT_TRUE));
  CHECK_FALSE(Copy.IsStarted());
  CHECK_FALSE(fs::exists(Folder.Path / "DB.updating"));
  CHECK(Copy.Finish());
}

TEST_CASE("DBREADER: an exchange waits for readers, and readers for it", "[dbcopy]") {
  COPYFOLDER Folder;
  Folder.Write("DB.use", "");
  DBREADER First, Second;
  First.Take(Folder.Db());
  Second.Take(Folder.Db());	// any number at a time
  std::atomic<bool> Taken{false}, Read{false};
  std::atomic<bool> End{false};
  std::thread Writer([&]() {
    DBEXCHANGE Exchange;
    Exchange.Take(Folder.Db());
    Taken = true;
    while (!End) std::this_thread::sleep_for(std::chrono::milliseconds(1));
  });
  std::this_thread::sleep_for(std::chrono::milliseconds(100));
  CHECK_FALSE(Taken);
  First.Release();
  std::this_thread::sleep_for(std::chrono::milliseconds(50));
  CHECK_FALSE(Taken);
  Second.Release();
  while (!Taken) std::this_thread::sleep_for(std::chrono::milliseconds(1));
  std::thread Late([&]() {
    DBREADER Third;
    Third.Take(Folder.Db());
    Read = true;
  });
  std::this_thread::sleep_for(std::chrono::milliseconds(100));
  CHECK_FALSE(Read);
  End = true;
  Writer.join();
  Late.join();
  CHECK(Read);
}

TEST_CASE("DBEXCHANGE: a reader that never ends does not stop it", "[dbcopy]") {
  COPYFOLDER Folder;
  Folder.Write("DB.use", "");
  DBREADER Reader;
  Reader.Take(Folder.Db());
  const auto Start = CLOCK::now();
  DBEXCHANGE Exchange;
  Exchange.Take(Folder.Db());
  CHECK(CLOCK::now() - Start < std::chrono::seconds(12));
}

TEST_CASE("DBREADER: nothing to wait for without the files", "[dbcopy]") {
  COPYFOLDER Folder;
  DBREADER Reader;
  Reader.Take(Folder.Db());
  Reader.Take(STRING("/no/such/folder/DB"));
  Reader.Release();
  SUCCEED();
}

TEST_CASE("DBCOPY puts a database in the place of another", "[dbcopy]") {
	COPYFOLDER Files;
	const fs::path New = Files.Path / "sub";
	fs::create_directories(New / "fresh.unpacked");
	for (const char* File : {"fresh.dbi", "fresh.mdb", "fresh.inx",
				 "fresh.unpacked/c.txt", "fresh.old.dbi"})
		Files.Write(New / File, std::string("new ") + File);
	auto Expected = Files.All();
	for (const char* File : {"DB.dfd", "DB.num", "DB.inx.1", "DB.inx.2", "DB.001",
				 "DB.002", "DB.syn", "DB.unpacked/books/a.epub.txt"})
		Expected.erase(File);
	Expected["DB.dbi"] = "new fresh.dbi";
	Expected["DB.mdb"] = "new fresh.mdb";
	Expected["DB.inx"] = "new fresh.inx";
	Expected["DB.unpacked/c.txt"] = "new fresh.unpacked/c.txt";
	{
		DBCOPY Copy;
		REQUIRE(Copy.StartFrom(Files.Db(), STRING((New / "fresh").c_str())));
		REQUIRE(Files.All().at("DB.dbi") == "old DB.dbi");	// until Finish()
		REQUIRE(Copy.Finish());
	}
	auto Seen = Files.All();
	Seen.erase("DB.use");
	REQUIRE(Seen == Expected);
}
