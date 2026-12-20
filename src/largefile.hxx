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
inline int  Fseek64(FILE* fp, FOFF off, int whence) { return fseeko(fp, (off_t)off, whence); }
inline FOFF Ftell64(FILE* fp)                       { return (FOFF)ftello(fp); }
#endif

#endif
