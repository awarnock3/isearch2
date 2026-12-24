// 64-bit file positions, independent of the platform's `long`.
//
// `long` is 32 bits on 64-bit Windows (MSVC, MinGW), so fseek()/ftell()
// fail on files over 2 GiB there. These wrappers always take and return a
// 64-bit offset: fseeko/ftello on POSIX and Cygwin (where off_t is 64 bits
// with _FILE_OFFSET_BITS=64), _fseeki64/_ftelli64 on native Windows.

#ifndef LARGEFILE_HXX
#define LARGEFILE_HXX

#ifndef _FILE_OFFSET_BITS
#define _FILE_OFFSET_BITS 64
#endif

#include <stdio.h>
#include <stdint.h>
#include <sys/types.h>

typedef int64_t FOFF;

#if defined(_WIN32) && !defined(__CYGWIN__)
inline int  Fseek64(FILE* fp, FOFF off, int whence) { return _fseeki64(fp, off, whence); }
inline FOFF Ftell64(FILE* fp)                       { return _ftelli64(fp); }
#elif defined(__CYGWIN__)
// Strict -std=c++17 hides fseeko/ftello on Cygwin, but its `long` is 64 bits
// (LP64), so plain fseek/ftell already reach past 2 GiB.
static_assert(sizeof(long) == 8, "Cygwin build must be 64-bit");
inline int  Fseek64(FILE* fp, FOFF off, int whence) { return fseek(fp, (long)off, whence); }
inline FOFF Ftell64(FILE* fp)                       { return (FOFF)ftell(fp); }
#else
/// fseek() for files of more than 2 GiB.
inline int  Fseek64(FILE* fp, FOFF off, int whence) { return fseeko(fp, (off_t)off, whence); }
/// ftell() for files of more than 2 GiB.
inline FOFF Ftell64(FILE* fp)                       { return (FOFF)ftello(fp); }
#endif

// Reads up to Len bytes at Off and returns how many it got. For many small
// reads all over a file: fseek() and fread() ask the system twice, and copy
// 4096 bytes, for every one of them.
#if defined(_WIN32) || defined(__CYGWIN__)
inline int ReadAt(FILE* fp, char* Buffer, int Len, FOFF Off) {
  if (Off < 0 || Fseek64(fp, Off, SEEK_SET) != 0) return 0;
  return (int)fread(Buffer, 1, (size_t)Len, fp);
}
#else
#include <unistd.h>
/// Reads up to Len bytes at Off and returns how many it got.
inline int ReadAt(FILE* fp, char* Buffer, int Len, FOFF Off) {
  int Got = 0;
  while (Got < Len) {
    const ssize_t n = pread(fileno(fp), Buffer + Got, (size_t)(Len - Got), (off_t)(Off + Got));
    if (n <= 0) break;
    Got += (int)n;
  }
  return Got;
}
#endif

#endif
