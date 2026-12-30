/*@@@
File:		dblock.cxx
Description:	A lock that keeps two programs from changing one database at once
@@@*/

#include "dblock.hxx"

#include <errno.h>
#include <stdio.h>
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
