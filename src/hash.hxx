/*
	CLASS HASH - Memory-Based hashing using open-addressed quadratic
        probing.

	Jim Fullton
	5/2/96

*/
// ISEARCH2-CLEANUP: processed 2026-08-06
// See docs/PROCESSING_STATUS.md and docs/BUG_CATALOG.md.

#ifndef HASH_HXX
#define HASH_HXX

// BUGFIX #1: header used INT/CHR and STRING without including their
// definitions; see docs/BUG_CATALOG.md#srchashhxx.
#include "gdt.h"
#include "string.hxx"
#include <string>
#include <unordered_map>

// typedef your hash table parameters
// these should be changed for your application


typedef INT Key_type;
typedef CHR *Data_type;

// this should be OK for most applications
typedef struct item_tag {
  Key_type Key;
  INT State;
  Data_type Block;
} Item_type;


//@ManMemo: Memory-Based hashing using open-addressed quadratic probing.
/*@Doc: The {\em HASH} class implements a simple memory-based hash table
using open-addressed quadratic probing.  As with any open-addressed hash
method, the hash table must be large enough to contain every entry, and
there must be no duplicate keys.

We handle the entry count problem by returning a status tha tindicates
whether or not an insertion occurred.  Insertion failure is not an error
condition in our Isearch application, so we simply flag it.

The default hash table size is 997.

The hash item contains a key, a state variable, and a pointer to a block
of data.  The data blocks must be dynamically allocated using {\bf
malloc()} as they are free'd in the hash table destructor.  The {\bf
State} variable contains the following information:

\begin{center}
\begin{tabular}{ll} {\bf Value} & {\bf Meaning} \\
\hline
0 & Empty Slot\\
1 & Filled Slot \\
2 & Deleted Slot - Continue Probe
\end{tabular}
\end{center}

Note: no public method currently sets State to 2 (there is no
Delete/Remove) -- the tombstone case above is real probing logic
{\em Insert}/{\em Find}/{\em Check} all handle, but it's presently
unreachable in this codebase.

*/

class HASH{
	
public:
//@ManMemo: Create a hash object of table size {\em Size} entries.

  /// A table with room for Size numbers.
  HASH(INT Size);
/*@Doc This constructor simply creates a hash object with a hash table
of user-defined size.  It is important to pick a good number for hash
table sizes when dealing with open-addressing and quadratic probing -
prime numbers are frequently effective, but powers of two are very poor
choices.
*/

  /// A table with room for 997 numbers.
  HASH();
/*@Doc: This constructor creates a hash object with a table size of 997
entries.
*/
		
/// Insert an item into the hash table
  INT Insert(Item_type item) const;
/*@Doc: The item is a Item_type object with the {\bf Key} and {\bf
Block} variables set.
*/

  /// Finds an item by its number. The caller deletes it.
  Item_type *Find(Key_type r) const;
/*@Doc: This method returns either the item matching {\bf Key} or
NULL on failure.*/

  /// Whether there is an item with this number.
  INT Check(Key_type r) const;
/*@Doc: This method returns 1 if there is an item matching {\bf Key} or
0 if not.
*/

  /// The value that AddEntry() has kept for a name, or an empty string.
  void GetValue(const STRING& a, STRING *b) const;
  void AddEntry(const STRING& a) const;

  /// Frees the table and what was put into it.
  ~HASH();

/*@Doc: This basic destructor destroys the hash object, and also {\bf
deletes all data referenced by Table->Block!!}
*/
private:
  // The name=value entries (BUGFIX #6, docs/BUG_CATALOG.md#srchashcxx).
  mutable std::unordered_map<std::string,std::string> Names;
  Item_type *H; // 997 is a nice prime number
  INT TableSize;
  /// Where in the table a number belongs.
  INT HashFunction(Key_type item) const;
  /// Sets up the table.
  void Setup(INT size);
	

};

typedef HASH *PHASH;
#endif
