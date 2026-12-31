/*@@@
File:		dbcopy.hxx
Description:	Changes a database on a copy, so that searches go on meanwhile
@@@*/

#ifndef DBCOPY_HXX
#define DBCOPY_HXX

#include "defs.hxx"
#include "string.hxx"

#include <filesystem>
#include <set>
#include <string>

/// A copy of a database for a program that changes it. The copy is in a folder
/// next to the database, NAME.updating, and its files have the same names.
/// Searches use the old files until Finish() puts the new ones in their place.
/// The program needs the lock of the database (DBLOCK) all the time. Not on
/// Windows, where a file cannot be replaced while a program reads it.
class DBCOPY {
public:
	DBCOPY() {}
	/// Deletes the copy, unless Finish() has used it.
	~DBCOPY();
	/// Makes the folder, and copies the files of the database DbStem into it
	/// if WithFiles. False if that is not possible, with a message; the
	/// program then has to change the database itself.
	GDT_BOOLEAN Start(const STRING& DbStem, const GDT_BOOLEAN WithFiles);
	/// Makes the folder, and copies the files of the database Source into it, to
	/// take the place of the database DbStem. False if that failed, with a
	/// message.
	GDT_BOOLEAN StartFrom(const STRING& DbStem, const STRING& Source);
	/// Whether there is a copy now.
	GDT_BOOLEAN IsStarted() const { return !Folder.empty(); }
	/// The path and name of the copy, as for -d.
	STRING GetStem() const;
	/// Puts the files of the copy in the place of those of the database. No
	/// object may have either database open. False if that failed, with a
	/// message.
	GDT_BOOLEAN Finish();
	/// Looks for a copy that a program left behind when it was killed. If it
	/// was complete, its files are put in place now, otherwise it is deleted.
	/// False if that failed, with a message.
	static GDT_BOOLEAN Recover(const STRING& DbStem);
private:
	DBCOPY(const DBCOPY&) = delete;
	DBCOPY& operator=(const DBCOPY&) = delete;
	void SetNames(const STRING& DbStem);
	std::set<std::string> FilesOfDatabase() const;
	void CopyFiles(const std::set<std::string>& Names) const;
	GDT_BOOLEAN PutInPlace();
	std::filesystem::path Folder;	// of the copy; empty if there is none
	std::filesystem::path Home;	// the folder of the database
	std::string Name;		// of the database, without its folder
};

#endif
