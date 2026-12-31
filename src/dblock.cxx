/*@@@
File:		dblock.cxx
Description:	A lock that keeps two programs from changing one database at once
@@@*/

#include "dblock.hxx"

#include <errno.h>
#include <chrono>
#include <stdio.h>
#include <thread>
#if !defined(_MSDOS) && !defined(_WIN32)
#include <fcntl.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>
#define HAVE_DBLOCK
#endif


DBLOCK::~DBLOCK() {
  Release();
}


GDT_BOOLEAN
DBLOCK::Take(const STRING& DbStem) {
  Release();
#ifdef HAVE_DBLOCK
  STRING Name = DbStem;
  Name.Cat(DbExtLock);
  for (;;) {
    int NewFd = open(Name, O_RDWR | O_CREAT | O_CLOEXEC, 0666);
    // The file of another user is enough to see whether it is locked.
    if (NewFd < 0) NewFd = open(Name, O_RDONLY | O_CLOEXEC);
    if (NewFd < 0) return GDT_TRUE;
    if (flock(NewFd, LOCK_EX | LOCK_NB) != 0) {
      const int Problem = errno;
      close(NewFd);
      if (Problem == EINTR) continue;
      if (Problem == EWOULDBLOCK) return GDT_FALSE;
      unlink(Name);	// there are no locks on this kind of disk
      return GDT_TRUE;
    }
    // The program that had the lock may have deleted the file in between.
    struct stat Mine, There;
    if (fstat(NewFd, &Mine) == 0 && stat(Name, &There) == 0 &&
	Mine.st_dev == There.st_dev && Mine.st_ino == There.st_ino) {
      Fd = NewFd;
      FileName = Name;
      return GDT_TRUE;
    }
    close(NewFd);
  }
#else
  (void)DbStem;
  return GDT_TRUE;
#endif
}


GDT_BOOLEAN
DBLOCK::TakeOrSay(const STRING& DbStem) {
  if (Take(DbStem)) return GDT_TRUE;
  fflush(stdout);
  fprintf(stderr, "ERROR: Another Iindex or Iutil is changing the database %s\n"
	  "at the moment. Nothing was changed. Try again when it has ended.\n",
	  (const CHR*)DbStem);
  return GDT_FALSE;
}


void
DBLOCK::Release() {
#ifdef HAVE_DBLOCK
  if (Fd < 0) return;
  unlink(FileName);	// while it is locked, so that nobody else has it
  close(Fd);
  Fd = -1;
#endif
}


#ifdef HAVE_DBLOCK
// Two locks: every reader has the one of <name>.use as long as it reads. To get
// it, it needs the one of <name>.dbi for a moment. Without that second lock, a
// database that is searched all the time would never be free.

/// Takes a lock of the kind How, LOCK_SH or LOCK_EX, on an open file. It tries for
/// so many milliseconds. False if it could not get it.
static bool
WaitForLock(const int File, const int How, const int Milliseconds) {
  using CLOCK = std::chrono::steady_clock;
  const auto End = CLOCK::now() + std::chrono::milliseconds(Milliseconds);
  while (flock(File, How | LOCK_NB) != 0) {
    if (errno == EINTR) continue;
    if (errno != EWOULDBLOCK || CLOCK::now() >= End) return false;
    std::this_thread::sleep_for(std::chrono::milliseconds(2));
  }
  return true;
}


/// Opens <name>.dbi and takes the lock that every reader needs for a moment.
/// -1 if there is no such file.
static int
OpenGate(const STRING& DbStem, const int How, const int Milliseconds) {
  STRING Name = DbStem;
  Name.Cat(DbExtDbInfo);
  const int File = open(Name, O_RDONLY | O_CLOEXEC);
  if (File >= 0) WaitForLock(File, How, Milliseconds);
  return File;
}
#endif


DBREADER::~DBREADER() {
  Release();
}


void
DBREADER::Take(const STRING& DbStem) {
  Release();
#ifdef HAVE_DBLOCK
  STRING Name = DbStem;
  Name.Cat(DbExtUse);
  const int File = open(Name, O_RDONLY | O_CLOEXEC);
  if (File < 0) return;
  // Longer than DBEXCHANGE::Take() waits. If a program was stopped in the middle,
  // a search that may fail is better than one that never ends.
  const int Longest = 20000;
  const int Gate = OpenGate(DbStem, LOCK_SH, Longest);
  WaitForLock(File, LOCK_SH, Longest);
  if (Gate >= 0) close(Gate);
  Fd = File;
#else
  (void)DbStem;
#endif
}


void
DBREADER::Release() {
#ifdef HAVE_DBLOCK
  if (Fd >= 0) close(Fd);
  Fd = -1;
#endif
}


DBEXCHANGE::~DBEXCHANGE() {
#ifdef HAVE_DBLOCK
  if (Fd >= 0) close(Fd);
  if (Gate >= 0) close(Gate);
#endif
}


void
DBEXCHANGE::Take(const STRING& DbStem) {
#ifdef HAVE_DBLOCK
  STRING Name = DbStem;
  Name.Cat(DbExtUse);
  Fd = open(Name, O_RDONLY | O_CREAT | O_CLOEXEC, 0666);
  // First without stopping anybody, then with new readers waiting.
  if (Fd >= 0 && WaitForLock(Fd, LOCK_EX, 5000)) return;
  Gate = OpenGate(DbStem, LOCK_EX, 3000);
  if (Fd >= 0) WaitForLock(Fd, LOCK_EX, 3000);
#else
  (void)DbStem;
#endif
}
