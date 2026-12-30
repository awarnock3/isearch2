/*@@@
File:		dblock.hxx
Description:	A lock that keeps two programs from changing one database at once
@@@*/

#ifndef DBLOCK_HXX
#define DBLOCK_HXX

#include "defs.hxx"
#include "string.hxx"

/// Only one program at a time can have the lock of a database. It is a file
/// next to the database, <name>.lck, which is there only while the lock is
/// held. If the program ends in any way, also when it is killed, the system
/// gives the lock back; a file that stays behind does no harm. Programs that
/// only search do not need the lock. On Windows it does nothing.
class DBLOCK {
public:
	DBLOCK() {}
	/// Gives the lock back.
	~DBLOCK();
	/// Takes the lock of the database DbStem, without waiting. False if
	/// another program has it. If no lock is possible here, for example
	/// because the folder cannot be written, the result is true.
	GDT_BOOLEAN Take(const STRING& DbStem);
	/// The same, with a message if another program has the lock.
	GDT_BOOLEAN TakeOrSay(const STRING& DbStem);
	/// Gives the lock back and deletes the file.
	void Release();
private:
	DBLOCK(const DBLOCK&) = delete;
	DBLOCK& operator=(const DBLOCK&) = delete;
	STRING FileName;
	int Fd = -1;	// -1 if there is no lock
};

#endif
