// Tests for src/dblock.cxx: only one program at a time may change a database.
#include "catch_amalgamated.hpp"
#include "dblock.hxx"

#include <filesystem>
#include <fstream>
#include <unistd.h>

namespace fs = std::filesystem;

/// A new folder that is removed at the end of the test.
struct LOCKFOLDER {
  fs::path Path;
  LOCKFOLDER() {
    Path = fs::temp_directory_path() / ("dblock-" + std::to_string(getpid()));
    fs::create_directory(Path);
  }
  ~LOCKFOLDER() { fs::remove_all(Path); }
  STRING Db() const { return STRING((Path / "DB").c_str()); }
  bool HasFile() const { return fs::exists(Path / "DB.lck"); }
};

TEST_CASE("DBLOCK: only one can have the lock", "[dblock]") {
  LOCKFOLDER Folder;
  DBLOCK First, Second;
  REQUIRE(First.Take(Folder.Db()));
  CHECK(Folder.HasFile());
  CHECK_FALSE(Second.Take(Folder.Db()));
  // The failed one has not deleted the file of the other.
  CHECK(Folder.HasFile());
  First.Release();
  CHECK_FALSE(Folder.HasFile());
  CHECK(Second.Take(Folder.Db()));
  CHECK_FALSE(First.Take(Folder.Db()));
}

TEST_CASE("DBLOCK: databases have locks of their own", "[dblock]") {
  LOCKFOLDER Folder;
  STRING Other = Folder.Db();
  Other.Cat("2");
  DBLOCK First, Second;
  CHECK(First.Take(Folder.Db()));
  CHECK(Second.Take(Other));
}

TEST_CASE("DBLOCK: the destructor gives the lock back", "[dblock]") {
  LOCKFOLDER Folder;
  {
    DBLOCK Lock;
    CHECK(Lock.Take(Folder.Db()));
  }
  CHECK_FALSE(Folder.HasFile());
  DBLOCK Next;
  CHECK(Next.Take(Folder.Db()));
}

TEST_CASE("DBLOCK: a file that was left behind does no harm", "[dblock]") {
  LOCKFOLDER Folder;
  std::ofstream(Folder.Path / "DB.lck") << "old";
  DBLOCK Lock;
  CHECK(Lock.Take(Folder.Db()));
  Lock.Release();
  CHECK_FALSE(Folder.HasFile());
}

TEST_CASE("DBLOCK: without a folder there is nothing to protect", "[dblock]") {
  LOCKFOLDER Folder;
  DBLOCK Lock;
  CHECK(Lock.Take(STRING((Folder.Path / "nowhere" / "DB").c_str())));
}
