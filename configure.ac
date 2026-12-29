dnl Process this file with autoconf to produce a configure script.

AC_INIT

dnl Checks for programs.
AC_PROG_CC
AC_PROG_CXX([c++ g++ clang++])
AC_PROG_RANLIB

dnl The Makefile asks for C++17. Compilers from before 2018 do not have all of
dnl it: <filesystem> may be missing, or in a library of its own.
AC_LANG_PUSH([C++])
AC_MSG_CHECKING([whether $CXX has C++17 and its <filesystem>])
SAVED_CXXFLAGS=$CXXFLAGS
CXXFLAGS="$CXXFLAGS -std=c++17"
AC_LINK_IFELSE([AC_LANG_PROGRAM([[#include <filesystem>]],
				[[return std::filesystem::exists("/") ? 0 : 1;]])],
	       [AC_MSG_RESULT([yes])],
	       [AC_MSG_RESULT([no])
		AC_MSG_ERROR([a C++17 compiler is required, such as GCC 9 or Clang 9])])
CXXFLAGS=$SAVED_CXXFLAGS
AC_LANG_POP([C++])

dnl Checks for libraries.
AC_CHECK_LIB([m], [cos], [],
             [AC_MSG_ERROR([math library is required])])
AC_CHECK_LIB([expat], [XML_ParserCreate], [],
             [AC_MSG_ERROR([the Expat library is required: libexpat1-dev on Debian and Ubuntu, expat-devel on Fedora, expat from Homebrew. If it is there, tell where with CPPFLAGS=-I... and LDFLAGS=-L...])])

dnl Checks for header files.
AC_CHECK_HEADER([expat.h], [],
                [AC_MSG_ERROR([expat.h is required])])

dnl Bundled libraries are compiled from the source tree, not linked from
dnl system installations.
AC_MSG_CHECKING([for bundled SQLite and Snowball files])
for file in \
  vendor/sqlite/sqlite3.c vendor/sqlite/sqlite3.h \
  vendor/snowball/runtime/api.c vendor/snowball/runtime/api.h \
  vendor/snowball/runtime/snowball_runtime.c vendor/snowball/runtime/snowball_runtime.h \
  vendor/snowball/src_c/stem_UTF_8_english.c vendor/snowball/src_c/stem_UTF_8_english.h \
  vendor/snowball/src_c/stem_UTF_8_french.c vendor/snowball/src_c/stem_UTF_8_french.h \
  vendor/snowball/src_c/stem_UTF_8_german.c vendor/snowball/src_c/stem_UTF_8_german.h \
  vendor/snowball/src_c/stem_UTF_8_italian.c vendor/snowball/src_c/stem_UTF_8_italian.h
do
  if test ! -r "$srcdir/$file"; then
    AC_MSG_ERROR([required bundled dependency not found: $file])
  fi
done
AC_MSG_RESULT([yes])

dnl Checks for typedefs, structures, and compiler characteristics.

AC_CHECK_SIZEOF(short int, 0)
AC_CHECK_SIZEOF(int, 0)
AC_CHECK_SIZEOF(long int, 0)
AC_CHECK_SIZEOF(long long int, 0)

dnl Checks for library functions.

AC_CONFIG_HEADERS([src/conf.h])
AC_CONFIG_FILES([src/Makefile.000 config.mk])

AC_OUTPUT

echo "Isearch configuration complete."
