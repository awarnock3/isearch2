/*@@@
File:		dblock.hxx
Description:	A lock that keeps two programs from changing one database at once
@@@*/

#ifndef DBLOCK_HXX
#define DBLOCK_HXX

#include "defs.hxx"
#include "string.hxx"

/// Only one program at a time can have the lock of a database. It is a file
/// next to the database, NAME.lck, which is there only while the lock is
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

/// What a program holds that reads a database, so that its files are not
/// exchanged in the meantime. Any number of programs can have it. The file for
/// it, NAME.use, stays next to the database. If it is not there or cannot be
/// read, there is nothing to wait for. On Windows it does nothing.
class DBREADER {
public:
	DBREADER() {}
	/// Ends the use of the database.
	~DBREADER();
	/// Waits while the files of the database DbStem are being exchanged. That
	/// takes a moment.
	void Take(const STRING& DbStem);
	/// Ends the use of the database. Files that are open can still be read.
	void Release();
private:
	DBREADER(const DBREADER&) = delete;
	DBREADER& operator=(const DBREADER&) = delete;
	int Fd = -1;
};

/// For the program that exchanges the files of a database: no DBREADER begins
/// until it ends. See DBCOPY.
class DBEXCHANGE {
public:
	DBEXCHANGE() {}
	/// Lets the programs that wait go on.
	~DBEXCHANGE();
	/// Waits until no program uses the database DbStem, but not longer than a
	/// few seconds: a program that is still reading then has most of its files
	/// open and can go on with the old ones.
	void Take(const STRING& DbStem);
private:
	DBEXCHANGE(const DBEXCHANGE&) = delete;
	DBEXCHANGE& operator=(const DBEXCHANGE&) = delete;
	int Gate = -1, Fd = -1;
};

#endif
