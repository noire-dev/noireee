/*
===========================================================================
Copyright (C) 1999-2005 Id Software, Inc.

This file is part of Quake III Arena source code.

Quake III Arena source code is free software; you can redistribute it
and/or modify it under the terms of the GNU General Public License as
published by the Free Software Foundation; either version 2 of the License,
or (at your option) any later version.

Quake III Arena source code is distributed in the hope that it will be
useful, but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with Quake III Arena source code; if not, write to the Free Software
Foundation, Inc., 51 Franklin St, Fifth Floor, Boston, MA  02110-1301  USA
===========================================================================
*/
/*****************************************************************************
 * name:		files.c
 *
 * desc:		handle based filesystem for Noire Engine
 *
 * $Archive: /MissionPack/code/qcommon/files.c $
 *
 *****************************************************************************/

#include "q_shared.h"
#include "qcommon.h"
#include "unzip.h"
#include <limits.h>

/*
=============================================================================

QUAKE3 FILESYSTEM

All of Quake's data access is through a hierarchical file system, but the contents of
the file system can be transparently merged from several sources.

A "qpath" is a reference to game file data.  MAX_ZPATH is 256 characters, which must include
a terminating zero. "..", "\\", and ":" are explicitly illegal in qpaths to prevent any
references outside the quake directory system.

Noire uses one installation root containing game/, addons/ and userdata/.
Local addons are scanned by the engine and are never controlled by a connected server.

To save disk space and speed loading, directory trees can be collapsed into ZIP archives.
A game or addon directory can contain multiple .zip files. Loose files take precedence over
ZIP contents; ZIP archives are searched in descending filename order so later patches can
override earlier archives.

Because we will have updated executables freely available online, there is no point to
trying to restrict demo / oem versions of the game with code changes.  Demo / oem versions
should be exactly the same executables as release versions, but with different data that
automatically restricts where game media can come from to prevent add-ons from working.

File search order for a qpath such as "sound/newstuff/test.wav":

1. enabled addons in sidebar order (the first item has the highest priority)
2. userdata/config
3. game/ loose files and ZIP archives
4. userdata/downloads
5. userdata and installation root (read-only search roots)

Server downloads are written beneath userdata/downloads/.


The filesystem can be restarted after a server ZIP download. Local addon state is
read from the archived Cvars and remains independent of the connected server.

Path separators and casing are normalized by the VFS.

The filesystem uses a fixed game directory and local addon mounts. User-writable
files are stored under userdata/; server downloads are isolated in userdata/downloads/.

=============================================================================

*/

// every time a new demo zip file is built, this checksum must be updated.
// the easiest way to get it is to just run the game and see what it spits out
#ifndef STANDALONE
#define DEMO_PAK0_CHECKSUM 2985612116u
static const unsigned int pak_checksums[] = {1566731103u, 298122907u, 412165236u, 2991495316u, 1197932710u, 4087071573u, 3709064859u, 908855077u, 977125798u};

static const unsigned int missionpak_checksums[] = {2430342401u, 511014160u, 2662638993u, 1438664554u};
#endif

// if this is defined, the executable positively won't work with any paks other
// than the demo pak, even if productid is present.  This is only used for our
// last demo release to prevent the mac and linux users from using the demo
// executable with the production windows pak before the mac/linux products
// hit the shelves a little later
// NOW defined in build files
// #define PRE_RELEASE_TADEMO

#define MAX_ZPATH 256
#define MAX_SEARCH_PATHS 4096
#define MAX_ADDONS 4096
#define NOIRE_GAME_DIR "game"
#define MAX_FILEHASH_SIZE 1024

typedef struct fileInPack_s {
	char* name;                 // name of the file
	unsigned long pos;          // file info position in zip
	unsigned long len;          // uncompress file size
	struct fileInPack_s* next;  // next file in the hash
} fileInPack_t;

typedef struct {
	char pakPathname[MAX_OSPATH];  // Directory containing this ZIP archive
	char pakFilename[MAX_OSPATH];  // Full ZIP archive path
	char pakBasename[MAX_OSPATH];  // ZIP filename without extension
	char pakGamename[MAX_OSPATH];  // Mounted virtual directory (game or addons/<id>)
	unzFile handle;                // handle to zip file
	unsigned int checksum;         // regular checksum
		int numfiles;                  // number of files in zip
	int referenced;                // referenced file flags
	int hashSize;                  // hash table size (power of 2)
	fileInPack_t** hashTable;      // hash table
	fileInPack_t* buildBuffer;     // buffer with the filenames etc.
} pack_t;

typedef struct {
	char path[MAX_OSPATH];      // c:\quake3
	char fullpath[MAX_OSPATH];  // Full installation/userdata directory
	char gamedir[MAX_OSPATH];   // Mounted virtual directory
} directory_t;

typedef struct searchpath_s {
	struct searchpath_s* next;

	pack_t* pack;  // only one of pack / dir will be non NULL
	directory_t* dir;
} searchpath_t;

static char fs_defaultGameDir[MAX_OSPATH];
static cvar_t* fs_debug;
/* Installation-relative layout: <root>/game, <root>/addons, <root>/userdata. */
static char fs_installPath[MAX_OSPATH];
static char fs_userdataPath[MAX_OSPATH];
static char fs_downloadPath[MAX_OSPATH];
static char fs_configPath[MAX_OSPATH];
static searchpath_t* fs_searchpaths;
static int fs_readCount;      // total bytes read
static int fs_loadCount;      // total files read
static int fs_loadStack;      // total files in memory
static int fs_packFiles = 0;  // total number of files in packs


typedef union qfile_gus {
	FILE* o;
	unzFile z;
} qfile_gut;

typedef struct qfile_us {
	qfile_gut file;
	bool unique;
} qfile_ut;

typedef struct {
	qfile_ut handleFiles;
	bool handleSync;
	int fileSize;
	int zipFilePos;
	int zipFileLen;
	bool zipFile;
	char name[MAX_ZPATH];
} fileHandleData_t;

static fileHandleData_t fsh[MAX_FILE_HANDLES];

typedef struct addonConfig_s {
	char name[MAX_QPATH];
	int enabled;
	int order;
	bool hasOrder;
} addonConfig_t;

// ZIP references are retained only for optional server autodownload checks.
static int fs_numServerReferencedPaks;
static unsigned int fs_serverReferencedPaks[MAX_SEARCH_PATHS];  // checksums
static char* fs_serverReferencedPakNames[MAX_SEARCH_PATHS];     // zip names

// last valid game folder used

#ifdef FS_MISSING
FILE* missingFiles = NULL;
#endif

/* C99 defines __func__ */
#if __STDC_VERSION__ < 199901L
#if __GNUC__ >= 2 || _MSC_VER >= 1300
#define __func__ __FUNCTION__
#else
#define __func__ "(unknown)"
#endif
#endif

/*
==============
FS_Initialized
==============
*/

bool FS_Initialized(void) { return (fs_searchpaths != NULL); }

/*
=================
FS_LoadStack
return load stack
=================
*/
int FS_LoadStack(void) { return fs_loadStack; }

/*
================
return a hash value for the filename
================
*/
static long FS_HashFileName(const char* fname, int hashSize) {
	int i;
	long hash;
	char letter;

	hash = 0;
	i = 0;
	while(fname[i] != '\0') {
		letter = tolower(fname[i]);
		if(letter == '.') break;              // don't include extension
		if(letter == '\\') letter = '/';      // damn path names
		if(letter == PATH_SEP) letter = '/';  // damn path names
		hash += (long)(letter) * (i + 119);
		i++;
	}
	hash = (hash ^ (hash >> 10) ^ (hash >> 20));
	hash &= (hashSize - 1);
	return hash;
}

static fileHandle_t FS_HandleForFile(void) {
	int i;

	for(i = 1; i < MAX_FILE_HANDLES; i++) {
		if(fsh[i].handleFiles.file.o == NULL) {
			return i;
		}
	}
	Com_Error(ERR_DROP, "FS_HandleForFile: none free");
	return 0;
}

static FILE* FS_FileForHandle(fileHandle_t f) {
	if(f < 1 || f >= MAX_FILE_HANDLES) {
		Com_Error(ERR_DROP, "FS_FileForHandle: out of range");
	}
	if(fsh[f].zipFile == true) {
		Com_Error(ERR_DROP, "FS_FileForHandle: can't get FILE on zip file");
	}
	if(!fsh[f].handleFiles.file.o) {
		Com_Error(ERR_DROP, "FS_FileForHandle: NULL");
	}

	return fsh[f].handleFiles.file.o;
}

void FS_ForceFlush(fileHandle_t f) {
	FILE* file;

	file = FS_FileForHandle(f);
	setvbuf(file, NULL, _IONBF, 0);
}

/*
================
FS_fplength
================
*/

long FS_fplength(FILE* h) {
	long pos;
	long end;

	pos = ftell(h);
	fseek(h, 0, SEEK_END);
	end = ftell(h);
	fseek(h, pos, SEEK_SET);

	return end;
}

/*
================
FS_filelength

If this is called on a non-unique FILE (from a ZIP archive),
it will return the size of the ZIP archive, not the expected
size of the file.
================
*/
long FS_filelength(fileHandle_t f) {
	FILE* h;

	h = FS_FileForHandle(f);

	if(h == NULL)
		return -1;
	else
		return FS_fplength(h);
}

/*
====================
FS_ReplaceSeparators

Fix things up differently for win/unix/mac
====================
*/
static void FS_ReplaceSeparators(char* path) {
	char* s;
	bool lastCharWasSep = false;

	for(s = path; *s; s++) {
		if(*s == '/' || *s == '\\') {
			if(!lastCharWasSep) {
				*s = PATH_SEP;
				lastCharWasSep = true;
			} else {
				memmove(s, s + 1, strlen(s));
			}
		} else {
			lastCharWasSep = false;
		}
	}
}

/*
===================
FS_BuildOSPath

Qpath may have either forward or backwards slashes
===================
*/
char* FS_BuildOSPath(const char* base, const char* game, const char* qpath) {
	char temp[MAX_OSPATH];
	static char ospath[2][MAX_OSPATH];
	static int toggle;

	toggle ^= 1;  // flip-flop to allow two returns without clash

	if(!game || !game[0]) {
		game = fs_defaultGameDir;
	}

	Com_sprintf(temp, sizeof(temp), "/%s/%s", game, qpath);
	FS_ReplaceSeparators(temp);
	Com_sprintf(ospath[toggle], sizeof(ospath[0]), "%s%s", base, temp);

	return ospath[toggle];
}

/*
===================
FS_BaseDir_BuildOSPath

Qpath may have either forward or backwards slashes
===================
*/
char* FS_BaseDir_BuildOSPath(const char* base, const char* qpath) {
	char* ospath = FS_BuildOSPath(base, qpath, "");
	ospath[strlen(ospath) - 1] = '\0';

	return ospath;
}

/*
============
FS_CreatePath

Creates any directories needed to store the given filename
============
*/
bool FS_CreatePath(const char* OSPath) {
	char* ofs;
	char path[MAX_OSPATH];

	if(!OSPath || !*OSPath) {
		return false;
	}

	// make absolutely sure that it can't back up the path
	// FIXME: is c: allowed???
	if(strstr(OSPath, "..") || strstr(OSPath, "::")) {
		Com_Printf("WARNING: refusing to create relative path \"%s\"\n", OSPath);
		return true;
	}

	Q_strncpyz(path, OSPath, sizeof(path));
	FS_ReplaceSeparators(path);

	// Skip creation of the root directory as it will always be there
	ofs = strchr(path, PATH_SEP);
	if(ofs != NULL) {
		ofs++;
	}

	for(; ofs != NULL && *ofs; ofs++) {
		if(*ofs == PATH_SEP) {
			// create the directory
			*ofs = 0;
			if(!Sys_Mkdir(path)) {
				Com_Error(ERR_FATAL, "FS_CreatePath: failed to create path \"%s\"", path);
			}
			*ofs = PATH_SEP;
		}
	}

	return false;
}

/*
=================
FS_CheckFilenameIsMutable

ERR_FATAL if trying to maniuplate a file with the platform library, or zip extension
=================
 */
static void FS_CheckFilenameIsMutable(const char* filename, const char* function) {
	// Check if the filename ends with the library, or zip extension
	if(Sys_DllExtension(filename) || COM_CompareExtension(filename, ".zip")) {
		Com_Error(ERR_FATAL,
		          "%s: Not allowed to manipulate '%s' due "
		          "to %s extension",
		          function,
		          filename,
		          COM_GetExtension(filename));
	}
}

static bool FS_UserDataPathIsSafe(const char* filename, const char* function) {
	if(FS_CheckDirTraversal(filename)) {
		Com_Printf("WARNING: %s rejected unsafe userdata path '%s'\n", function, filename ? filename : "(null)");
		return false;
	}
	return true;
}

/*
===========
FS_Remove

===========
*/
void FS_Remove(const char* osPath) {
	FS_CheckFilenameIsMutable(osPath, __func__);

	remove(osPath);
}

/*
===========
FS_Remove_HomeData

===========
*/
void FS_Remove_HomeData(const char* homePath) {
	if(!FS_UserDataPathIsSafe(homePath, __func__)) return;
	FS_CheckFilenameIsMutable(homePath, __func__);
	remove(FS_BaseDir_BuildOSPath(fs_userdataPath, homePath));
}

/*
================
FS_FileInPathExists

Tests if path and file exists
================
*/
bool FS_FileInPathExists(const char* testpath) {
	FILE* filep;

	filep = Sys_FOpen(testpath, "rb");

	if(filep) {
		fclose(filep);
		return true;
	}

	return false;
}

/*
================
FS_FileExists_HomeData

Tests if the file exists in the current gamedir, this DOES NOT
search the paths.  This is to determine if opening a file to write
(which always goes into the current gamedir) will cause any overwrites.
NOTE TTimo: this goes with FS_FOpenFileWrite for opening the file afterwards
================
*/
bool FS_FileExists_HomeData(const char* file) { return FS_UserDataPathIsSafe(file, __func__) && FS_FileInPathExists(FS_BaseDir_BuildOSPath(fs_userdataPath, file)); }

/*
================
FS_BaseDir_FileExists_HomeData

Tests if the file exists
================
*/
static bool FS_BaseDir_FileExists_HomeData(const char* file) { return FS_UserDataPathIsSafe(file, __func__) && FS_FileInPathExists(FS_BaseDir_BuildOSPath(fs_userdataPath, file)); }

/*
===========
FS_OSPath_FOpenFileWrite
===========
*/
static fileHandle_t FS_OSPath_FOpenFileWrite(const char* ospath, const char* filename) {
	fileHandle_t f;

	if(!fs_searchpaths) {
		Com_Error(ERR_FATAL, "Filesystem call made without initialization");
	}

	f = FS_HandleForFile();
	fsh[f].zipFile = false;

	if(fs_debug->integer) {
		Com_Printf("FS_OSPath_FOpenFileWrite: %s\n", ospath);
	}

	FS_CheckFilenameIsMutable(ospath, __func__);

	if(FS_CreatePath(ospath)) {
		return 0;
	}

	fsh[f].handleFiles.file.o = Sys_FOpen(ospath, "wb");

	Q_strncpyz(fsh[f].name, filename, sizeof(fsh[f].name));

	fsh[f].handleSync = false;
	if(!fsh[f].handleFiles.file.o) {
		f = 0;
	}
	return f;
}

/*
===========
FS_BaseDir_FOpenFileWrite_HomeConfig
===========
*/
fileHandle_t FS_BaseDir_FOpenFileWrite_HomeConfig(const char* filename) { return FS_UserDataPathIsSafe(filename, __func__) ? FS_OSPath_FOpenFileWrite(FS_BaseDir_BuildOSPath(fs_configPath, filename), filename) : 0; }

/*
===========
FS_BaseDir_FOpenFileWrite_HomeData
===========
*/
fileHandle_t FS_BaseDir_FOpenFileWrite_HomeData(const char* filename) { return FS_UserDataPathIsSafe(filename, __func__) ? FS_OSPath_FOpenFileWrite(FS_BaseDir_BuildOSPath(fs_userdataPath, filename), filename) : 0; }

/*
===========
FS_BaseDir_FOpenFileWrite_HomeState
===========
*/
fileHandle_t FS_BaseDir_FOpenFileWrite_HomeState(const char* filename) { return FS_UserDataPathIsSafe(filename, __func__) ? FS_OSPath_FOpenFileWrite(FS_BaseDir_BuildOSPath(fs_userdataPath, filename), filename) : 0; }

/*
===========
FS_BaseDir_FOpenFileRead

Search userdata first, then the installation game directory.
===========
*/
long FS_BaseDir_FOpenFileRead(const char* filename, fileHandle_t* fp) {
	fileHandle_t f = 0;
	FILE* file;
	long len;
	char* osPath;
	const char* gameRelativeName = filename;

	if(!fs_searchpaths) Com_Error(ERR_FATAL, "Filesystem call made without initialization");
	if(!FS_UserDataPathIsSafe(filename, __func__)) {
		if(fp) *fp = 0;
		return -1;
	}
	/* Server ZIP names are expressed as game/<archive>; the install root already points at Noire/. */
	if(!Q_stricmpn(filename, "game/", 5)) gameRelativeName = filename + 5;
	f = FS_HandleForFile();
	fsh[f].zipFile = false;
	Q_strncpyz(fsh[f].name, filename, sizeof(fsh[f].name));
	S_ClearSoundBuffer();
	osPath = FS_BaseDir_BuildOSPath(fs_userdataPath, filename);
	file = Sys_FOpen(osPath, "rb");
	if(!file) {
		osPath = FS_BaseDir_BuildOSPath(fs_downloadPath, filename);
		file = Sys_FOpen(osPath, "rb");
	}
	if(!file && !FS_CheckDirTraversal(filename)) {
		osPath = FS_BaseDir_BuildOSPath(fs_installPath, va("game/%s", gameRelativeName));
		file = Sys_FOpen(osPath, "rb");
	}
	if(!file) {
		if(fp) *fp = 0;
		return -1;
	}
	len = FS_fplength(file);
	fsh[f].handleFiles.file.o = file;
	fsh[f].handleSync = false;
	fsh[f].fileSize = len;
	if(fp) *fp = f;
	return len;
}

/*
===========
FS_BaseDir_Rename_HomeData

===========
*/
void FS_BaseDir_Rename_HomeData(const char* from, const char* to, bool safe) {
	char *from_ospath, *to_ospath;

	if(!fs_searchpaths) {
		Com_Error(ERR_FATAL, "Filesystem call made without initialization");
	}
	if(!FS_UserDataPathIsSafe(from, __func__) || !FS_UserDataPathIsSafe(to, __func__)) return;

	// don't let sound stutter
	S_ClearSoundBuffer();

	from_ospath = FS_BaseDir_BuildOSPath(fs_userdataPath, from);
	to_ospath = FS_BaseDir_BuildOSPath(fs_userdataPath, to);

	if(fs_debug->integer) {
		Com_Printf("FS_BaseDir_Rename_HomeData: %s --> %s\n", from_ospath, to_ospath);
	}

	if(safe) {
		FS_CheckFilenameIsMutable(to_ospath, __func__);
	}

	rename(from_ospath, to_ospath);
}

/*
==============
FS_FCloseFile

If the FILE pointer is an open ZIP archive, leave it open.

For some reason, other dll's can't just cal fclose()
on files returned by FS_FOpenFile...
==============
*/
void FS_FCloseFile(fileHandle_t f) {
	if(!fs_searchpaths) {
		Com_Error(ERR_FATAL, "Filesystem call made without initialization");
	}

	if(fsh[f].zipFile == true) {
		unzCloseCurrentFile(fsh[f].handleFiles.file.z);
		if(fsh[f].handleFiles.unique) {
			unzClose(fsh[f].handleFiles.file.z);
		}
		Com_Memset(&fsh[f], 0, sizeof(fsh[f]));
		return;
	}

	// we didn't find it as a pak, so close it as a unique file
	if(fsh[f].handleFiles.file.o) {
		fclose(fsh[f].handleFiles.file.o);
	}
	Com_Memset(&fsh[f], 0, sizeof(fsh[f]));
}

/*
===========
FS_FOpenFileWrite_HomeConfig
===========
*/
fileHandle_t FS_FOpenFileWrite_HomeConfig(const char* filename) { return FS_UserDataPathIsSafe(filename, __func__) ? FS_OSPath_FOpenFileWrite(FS_BaseDir_BuildOSPath(fs_configPath, filename), filename) : 0; }

/*
===========
FS_FOpenFileWrite_HomeData
===========
*/
fileHandle_t FS_FOpenFileWrite_HomeData(const char* filename) { return FS_UserDataPathIsSafe(filename, __func__) ? FS_OSPath_FOpenFileWrite(FS_BaseDir_BuildOSPath(fs_userdataPath, filename), filename) : 0; }

/*
===========
FS_FOpenFileWrite_HomeState
===========
*/
fileHandle_t FS_FOpenFileWrite_HomeState(const char* filename) { return FS_UserDataPathIsSafe(filename, __func__) ? FS_OSPath_FOpenFileWrite(FS_BaseDir_BuildOSPath(fs_userdataPath, filename), filename) : 0; }

/*
===========
FS_FOpenFileAppend_HomeData

===========
*/
fileHandle_t FS_FOpenFileAppend_HomeData(const char* filename) {
	char* ospath;
	fileHandle_t f;

	if(!fs_searchpaths) {
		Com_Error(ERR_FATAL, "Filesystem call made without initialization");
	}
	if(!FS_UserDataPathIsSafe(filename, __func__)) return 0;

	f = FS_HandleForFile();
	fsh[f].zipFile = false;

	Q_strncpyz(fsh[f].name, filename, sizeof(fsh[f].name));

	// don't let sound stutter
	S_ClearSoundBuffer();

	ospath = FS_BaseDir_BuildOSPath(fs_userdataPath, filename);

	if(fs_debug->integer) {
		Com_Printf("FS_FOpenFileAppend_HomeData: %s\n", ospath);
	}

	FS_CheckFilenameIsMutable(ospath, __func__);

	if(FS_CreatePath(ospath)) {
		return 0;
	}

	fsh[f].handleFiles.file.o = Sys_FOpen(ospath, "ab");
	fsh[f].handleSync = false;
	if(!fsh[f].handleFiles.file.o) {
		f = 0;
	}
	return f;
}

/*
===========
FS_FCreateOpenPipeFile

===========
*/
fileHandle_t FS_FCreateOpenPipeFile(const char* filename) {
	char* ospath;
	FILE* fifo;
	fileHandle_t f;

	if(!fs_searchpaths) {
		Com_Error(ERR_FATAL, "Filesystem call made without initialization");
	}
	if(!FS_UserDataPathIsSafe(filename, __func__)) return 0;

	f = FS_HandleForFile();
	fsh[f].zipFile = false;

	Q_strncpyz(fsh[f].name, filename, sizeof(fsh[f].name));

	// don't let sound stutter
	S_ClearSoundBuffer();

	ospath = FS_BaseDir_BuildOSPath(fs_userdataPath, filename);

	if(fs_debug->integer) {
		Com_Printf("FS_FCreateOpenPipeFile: %s\n", ospath);
	}

	FS_CheckFilenameIsMutable(ospath, __func__);

	fifo = Sys_Mkfifo(ospath);
	if(fifo) {
		fsh[f].handleFiles.file.o = fifo;
		fsh[f].handleSync = false;
	} else {
		Com_Printf(S_COLOR_YELLOW "WARNING: Could not create new com_pipefile at %s. "
		                          "com_pipefile will not be used.\n",
		           ospath);
		f = 0;
	}

	return f;
}

/*
===========
FS_FilenameCompare

Ignore case and seprator char distinctions
===========
*/
bool FS_FilenameCompare(const char* s1, const char* s2) {
	int c1, c2;

	do {
		c1 = *s1++;
		c2 = *s2++;

		if(c1 >= 'a' && c1 <= 'z') {
			c1 -= ('a' - 'A');
		}
		if(c2 >= 'a' && c2 <= 'z') {
			c2 -= ('a' - 'A');
		}

		if(c1 == '\\' || c1 == ':') {
			c1 = '/';
		}
		if(c2 == '\\' || c2 == ':') {
			c2 = '/';
		}

		if(c1 != c2) {
			return true;  // strings not equal
		}
	} while(c1);

	return false;  // strings are equal
}

/*
===========
FS_IsExt

Return true if ext matches file extension filename
===========
*/

bool FS_IsExt(const char* filename, const char* ext, int namelen) {
	int extlen;

	extlen = strlen(ext);

	if(extlen > namelen) return false;

	filename += namelen - extlen;

	return !Q_stricmp(filename, ext);
}

/*
===========
FS_IsDemoExt

Return true if filename has a demo extension
===========
*/

bool FS_IsDemoExt(const char* filename, int namelen) {
	char* ext_test;
	int index, protocol;

	ext_test = strrchr(filename, '.');
	if(ext_test && !Q_stricmpn(ext_test + 1, DEMOEXT, ARRAY_LEN(DEMOEXT) - 1)) {
		protocol = atoi(ext_test + ARRAY_LEN(DEMOEXT));

		if(protocol == com_protocol->integer) return true;

#ifdef LEGACY_PROTOCOL
		if(protocol == com_legacyprotocol->integer) return true;
#endif

		for(index = 0; demo_protocols[index]; index++) {
			if(demo_protocols[index] == protocol) return true;
		}
	}

	return false;
}

/*
===========
FS_FOpenFileReadDir

Tries opening file "filename" in searchpath "search"
Returns filesize and an open FILE pointer.
===========
*/
extern bool com_fullyInitialized;

long FS_FOpenFileReadDir(const char* filename, searchpath_t* search, fileHandle_t* file, bool uniqueFILE) {
	long hash;
	pack_t* pak;
	fileInPack_t* pakFile;
	directory_t* dir;
	char* netpath;
	FILE* filep;
	int len;

	if(filename == NULL) Com_Error(ERR_FATAL, "FS_FOpenFileRead: NULL 'filename' parameter passed");

	// qpaths are not supposed to have a leading slash
	if(filename[0] == '/' || filename[0] == '\\') filename++;

	// make absolutely sure that it can't back up the path.
	// The searchpaths do guarantee that something will always
	// be prepended, so we don't need to worry about "c:" or "//limbo"
	if(strstr(filename, "..") || strstr(filename, "::")) {
		if(file == NULL) return false;

		*file = 0;
		return -1;
	}

	// make sure the q3key file is only readable by the quake3.exe at initialization
	// any other time the key should only be accessed in memory using the provided functions
	if(com_fullyInitialized && strstr(filename, "q3key")) {
		if(file == NULL) return false;

		*file = 0;
		return -1;
	}

	if(file == NULL) {
		// just wants to see if file is there

		// is the element a ZIP archive?
		if(search->pack) {
			hash = FS_HashFileName(filename, search->pack->hashSize);

			if(search->pack->hashTable[hash]) {
				// look through all the ZIP archive elements
				pak = search->pack;
				pakFile = pak->hashTable[hash];

				do {
					// case and separator insensitive comparisons
					if(!FS_FilenameCompare(pakFile->name, filename)) {
						// found it!
						if(pakFile->len)
							return pakFile->len;
						else {
							// It's not nice, but legacy code depends
							// on positive value if file exists no matter
							// what size
							return 1;
						}
					}

					pakFile = pakFile->next;
				} while(pakFile != NULL);
			}
		} else if(search->dir) {
			dir = search->dir;

			netpath = FS_BuildOSPath(dir->path, dir->gamedir, filename);
			filep = Sys_FOpen(netpath, "rb");

			if(filep) {
				len = FS_fplength(filep);
				fclose(filep);

				if(len)
					return len;
				else
					return 1;
			}
		}

		return 0;
	}

	*file = FS_HandleForFile();
	fsh[*file].handleFiles.unique = uniqueFILE;

	// is the element a ZIP archive?
	if(search->pack) {
		hash = FS_HashFileName(filename, search->pack->hashSize);

		if(search->pack->hashTable[hash]) {
			// look through all the ZIP archive elements
			pak = search->pack;
			pakFile = pak->hashTable[hash];

			do {
				// case and separator insensitive comparisons
				if(!FS_FilenameCompare(pakFile->name, filename)) {
					// found it!

					// mark the pak as having been referenced and mark specifics on cgame and ui
					// shaders, txt, arena files  by themselves do not count as a reference as
					// these are loaded from all zips
					// from every zip file..
					len = strlen(filename);

					if(!(pak->referenced & FS_GENERAL_REF)) {
						if(!FS_IsExt(filename, ".shader", len) && !FS_IsExt(filename, ".txt", len) && !FS_IsExt(filename, ".cfg", len) && !FS_IsExt(filename, ".config", len) && !FS_IsExt(filename, ".bot", len) && !FS_IsExt(filename, ".arena", len) && !FS_IsExt(filename, ".menu", len) && !strstr(filename, "levelshots")) {
							pak->referenced |= FS_GENERAL_REF;
						}
					}

					if(uniqueFILE) {
						// open a new file on the pakfile
						fsh[*file].handleFiles.file.z = unzOpen(pak->pakFilename);

						if(fsh[*file].handleFiles.file.z == NULL) Com_Error(ERR_FATAL, "Couldn't open %s", pak->pakFilename);
					} else
						fsh[*file].handleFiles.file.z = pak->handle;

					Q_strncpyz(fsh[*file].name, filename, sizeof(fsh[*file].name));
					fsh[*file].zipFile = true;

					// set the file position in the zip file (also sets the current file info)
					unzSetOffset(fsh[*file].handleFiles.file.z, pakFile->pos);

					// open the file in the zip
					unzOpenCurrentFile(fsh[*file].handleFiles.file.z);
					fsh[*file].zipFilePos = pakFile->pos;
					fsh[*file].zipFileLen = pakFile->len;

					if(fs_debug->integer) {
						Com_Printf("FS_FOpenFileRead: %s (found in '%s')\n", filename, pak->pakFilename);
					}

					return pakFile->len;
				}

				pakFile = pakFile->next;
			} while(pakFile != NULL);
		}
	} else if(search->dir) {
		// check a file in the directory tree


		dir = search->dir;

		netpath = FS_BuildOSPath(dir->path, dir->gamedir, filename);
		filep = Sys_FOpen(netpath, "rb");

		if(filep == NULL) {
			*file = 0;
			return -1;
		}

		Q_strncpyz(fsh[*file].name, filename, sizeof(fsh[*file].name));
		fsh[*file].zipFile = false;

		if(fs_debug->integer) {
			Com_Printf("FS_FOpenFileRead: %s (found in '%s%c%s')\n", filename, dir->path, PATH_SEP, dir->gamedir);
		}

		fsh[*file].handleFiles.file.o = filep;
		return FS_fplength(filep);
	}

	*file = 0;
	return -1;
}

/*
===========
FS_FOpenFileRead

Finds the file in the search path.
Returns filesize and an open FILE pointer.
Used for streaming data out of either a
separate file or a ZIP file.
===========
*/
long FS_FOpenFileRead(const char* filename, fileHandle_t* file, bool uniqueFILE) {
	searchpath_t* search;
	long len;
	bool isLocalConfig;

	if(!fs_searchpaths) Com_Error(ERR_FATAL, "Filesystem call made without initialization");

	isLocalConfig = !strcmp(filename, "autoexec.cfg") || !strcmp(filename, Q3CONFIG_CFG);
	for(search = fs_searchpaths; search; search = search->next) {
		// autoexec.cfg and q3config.cfg can only be loaded outside of zip files.
		if(isLocalConfig && search->pack) continue;

		len = FS_FOpenFileReadDir(filename, search, file, uniqueFILE);

		if(file == NULL) {
			if(len > 0) return len;
		} else {
			if(len >= 0 && *file) return len;
		}
	}

#ifdef FS_MISSING
	if(missingFiles) fprintf(missingFiles, "%s\n", filename);
#endif

	if(file) {
		*file = 0;
		return -1;
	} else {
		// When file is NULL, we're querying the existence of the file
		// If we've got here, it doesn't exist
		return 0;
	}
}

int FS_FindVM(void** startSearch, char* found, int foundlen, const char* name) {
	searchpath_t *search, *lastSearch;
	directory_t* dir;
	char* netpath;

	if(!fs_searchpaths) Com_Error(ERR_FATAL, "Filesystem call made without initialization");

	lastSearch = *startSearch;
	if(*startSearch == NULL)
		search = fs_searchpaths;
	else
		search = lastSearch->next;

	while(search) {
		if(search->dir) {
			dir = search->dir;

			const char* dllNameFormats[] = {"%s" DLL_EXT, "%s" ARCH_STRING DLL_EXT};

			for(int i = 0; i < ARRAY_LEN(dllNameFormats); i++) {
				char dllName[MAX_OSPATH];
				Com_sprintf(dllName, sizeof(dllName), dllNameFormats[i], name);
				netpath = FS_BuildOSPath(dir->path, dir->gamedir, dllName);

				if(FS_FileInPathExists(netpath)) {
					Q_strncpyz(found, netpath, foundlen);
					*startSearch = search;

					return VMI_NATIVE;
				}
			}
		}

		search = search->next;
	}

	return -1;
}

/*
=================
FS_Read

Properly handles partial reads
=================
*/
int FS_Read(void* buffer, int len, fileHandle_t f) {
	int block, remaining;
	int read;
	byte* buf;
	int tries;

	if(!fs_searchpaths) {
		Com_Error(ERR_FATAL, "Filesystem call made without initialization");
	}

	if(!f) {
		return 0;
	}

	buf = (byte*)buffer;
	fs_readCount += len;

	if(fsh[f].zipFile == false) {
		remaining = len;
		tries = 0;
		while(remaining) {
			block = remaining;
			read = fread(buf, 1, block, fsh[f].handleFiles.file.o);
			if(read == 0) {
				// we might have been trying to read from a CD, which
				// sometimes returns a 0 read on windows
				if(!tries) {
					tries = 1;
				} else {
					return len - remaining;  // Com_Error (ERR_FATAL, "FS_Read: 0 bytes read");
				}
			}

			if(read == -1) {
				Com_Error(ERR_FATAL, "FS_Read: -1 bytes read");
			}

			remaining -= read;
			buf += read;
		}
		return len;
	} else {
		return unzReadCurrentFile(fsh[f].handleFiles.file.z, buffer, len);
	}
}

/*
=================
FS_Write

Properly handles partial writes
=================
*/
int FS_Write(const void* buffer, int len, fileHandle_t h) {
	int block, remaining;
	int written;
	byte* buf;
	int tries;
	FILE* f;

	if(!fs_searchpaths) {
		Com_Error(ERR_FATAL, "Filesystem call made without initialization");
	}

	if(!h) {
		return 0;
	}

	f = FS_FileForHandle(h);
	buf = (byte*)buffer;

	remaining = len;
	tries = 0;
	while(remaining) {
		block = remaining;
		written = fwrite(buf, 1, block, f);
		if(written == 0) {
			if(!tries) {
				tries = 1;
			} else {
				Com_Printf("FS_Write: 0 bytes written\n");
				return 0;
			}
		}

		if(written == -1) {
			Com_Printf("FS_Write: -1 bytes written\n");
			return 0;
		}

		remaining -= written;
		buf += written;
	}
	if(fsh[h].handleSync) {
		fflush(f);
	}
	return len;
}

void QDECL FS_Printf(fileHandle_t h, const char* fmt, ...) {
	va_list argptr;
	char msg[MAXPRINTMSG];

	va_start(argptr, fmt);
	Q_vsnprintf(msg, sizeof(msg), fmt, argptr);
	va_end(argptr);

	FS_Write(msg, strlen(msg), h);
}

#define ZIP_SEEK_BUFFER_SIZE 65536

/*
=================
FS_Seek

=================
*/
int FS_Seek(fileHandle_t f, long offset, int origin) {
	if(!fs_searchpaths) {
		Com_Error(ERR_FATAL, "Filesystem call made without initialization");
		return -1;
	}

	if(fsh[f].zipFile == true) {
		// FIXME: this is really, really crappy
		//(but better than what was here before)
		byte buffer[ZIP_SEEK_BUFFER_SIZE];
		int remainder;
		int currentPosition = FS_FTell(f);

		// change negative offsets into FS_SEEK_SET
		if(offset < 0) {
			switch(origin) {
				case FS_SEEK_END: remainder = fsh[f].zipFileLen + offset; break;

				case FS_SEEK_CUR: remainder = currentPosition + offset; break;

				case FS_SEEK_SET:
				default: remainder = 0; break;
			}

			if(remainder < 0) {
				remainder = 0;
			}

			origin = FS_SEEK_SET;
		} else {
			if(origin == FS_SEEK_END) {
				remainder = fsh[f].zipFileLen - currentPosition + offset;
			} else {
				remainder = offset;
			}
		}

		switch(origin) {
			case FS_SEEK_SET:
				if(remainder == currentPosition) {
					return offset;
				}
				unzSetOffset(fsh[f].handleFiles.file.z, fsh[f].zipFilePos);
				unzOpenCurrentFile(fsh[f].handleFiles.file.z);
				// fallthrough

			case FS_SEEK_END:
			case FS_SEEK_CUR:
				while(remainder > ZIP_SEEK_BUFFER_SIZE) {
					FS_Read(buffer, ZIP_SEEK_BUFFER_SIZE, f);
					remainder -= ZIP_SEEK_BUFFER_SIZE;
				}
				FS_Read(buffer, remainder, f);
				return offset;

			default: Com_Error(ERR_FATAL, "Bad origin in FS_Seek"); return -1;
		}
	} else {
		FILE* file;
		file = FS_FileForHandle(f);
		int _origin = SEEK_SET;
		switch(origin) {
			case FS_SEEK_CUR: _origin = SEEK_CUR; break;
			case FS_SEEK_END: _origin = SEEK_END; break;
			case FS_SEEK_SET: _origin = SEEK_SET; break;
			default: Com_Error(ERR_FATAL, "Bad origin in FS_Seek"); break;
		}

		return fseek(file, offset, _origin);
	}
}

/*
======================================================================================

CONVENIENCE FUNCTIONS FOR ENTIRE FILES

======================================================================================
*/

int FS_FileIsInPAK(const char* filename, int* pChecksum) {
	searchpath_t* search;
	pack_t* pak;
	fileInPack_t* pakFile;
	long hash = 0;

	if(!fs_searchpaths) {
		Com_Error(ERR_FATAL, "Filesystem call made without initialization");
	}

	if(!filename) {
		Com_Error(ERR_FATAL, "FS_FOpenFileRead: NULL 'filename' parameter passed");
	}

	// qpaths are not supposed to have a leading slash
	if(filename[0] == '/' || filename[0] == '\\') {
		filename++;
	}

	// make absolutely sure that it can't back up the path.
	// The searchpaths do guarantee that something will always
	// be prepended, so we don't need to worry about "c:" or "//limbo"
	if(strstr(filename, "..") || strstr(filename, "::")) {
		return -1;
	}

	//
	// search through the path, one element at a time
	//

	for(search = fs_searchpaths; search; search = search->next) {
		//
		if(search->pack) {
			hash = FS_HashFileName(filename, search->pack->hashSize);
		}
		// is the element a ZIP archive?
		if(search->pack && search->pack->hashTable[hash]) {
			// look through all the ZIP archive elements
			pak = search->pack;
			pakFile = pak->hashTable[hash];
			do {
				// case and separator insensitive comparisons
				if(!FS_FilenameCompare(pakFile->name, filename)) {
					if(pChecksum) {
						*pChecksum = pak->checksum;
					}
					return 1;
				}
				pakFile = pakFile->next;
			} while(pakFile != NULL);
		}
	}
	return -1;
}

/*
============
FS_ReadFileDir

Filename are relative to the quake search path
a null buffer will just return the file length without loading
If searchPath is non-NULL search only in that specific search path
============
*/
long FS_ReadFileDir(const char* qpath, void* searchPath, void** buffer) {
	fileHandle_t h;
	searchpath_t* search;
	byte* buf;
	bool isConfig;
	long len;

	if(!fs_searchpaths) {
		Com_Error(ERR_FATAL, "Filesystem call made without initialization");
	}

	if(!qpath || !qpath[0]) {
		Com_Error(ERR_FATAL, "FS_ReadFile with empty name");
	}

	buf = NULL;  // quiet compiler warning

	// if this is a .cfg file and we are playing back a journal, read
	// it from the journal file
	if(strstr(qpath, ".cfg")) {
		isConfig = true;
		if(com_journal && com_journal->integer == 2) {
			int r;

			Com_DPrintf("Loading %s from journal file.\n", qpath);
			r = FS_Read(&len, sizeof(len), com_journalDataFile);
			if(r != sizeof(len)) {
				if(buffer != NULL) *buffer = NULL;
				return -1;
			}
			// if the file didn't exist when the journal was created
			if(!len) {
				if(buffer == NULL) {
					return 1;  // hack for old journal files
				}
				*buffer = NULL;
				return -1;
			}
			if(buffer == NULL) {
				return len;
			}

			buf = Hunk_AllocateTempMemory(len + 1);
			*buffer = buf;

			r = FS_Read(buf, len, com_journalDataFile);
			if(r != len) {
				Com_Error(ERR_FATAL, "Read from journalDataFile failed");
			}

			fs_loadCount++;
			fs_loadStack++;

			// guarantee that it will have a trailing 0 for string operations
			buf[len] = 0;

			return len;
		}
	} else {
		isConfig = false;
	}

	search = searchPath;

	if(search == NULL) {
		// look for it in the filesystem or pack files
		len = FS_FOpenFileRead(qpath, &h, false);
	} else {
		// look for it in a specific search path only
		len = FS_FOpenFileReadDir(qpath, search, &h, false);
	}

	if(h == 0) {
		if(buffer) {
			*buffer = NULL;
		}
		// if we are journalling and it is a config file, write a zero to the journal file
		if(isConfig && com_journal && com_journal->integer == 1) {
			Com_DPrintf("Writing zero for %s to journal file.\n", qpath);
			len = 0;
			FS_Write(&len, sizeof(len), com_journalDataFile);
			FS_Flush(com_journalDataFile);
		}
		return -1;
	}

	if(!buffer) {
		if(isConfig && com_journal && com_journal->integer == 1) {
			Com_DPrintf("Writing len for %s to journal file.\n", qpath);
			FS_Write(&len, sizeof(len), com_journalDataFile);
			FS_Flush(com_journalDataFile);
		}
		FS_FCloseFile(h);
		return len;
	}

	fs_loadCount++;
	fs_loadStack++;

	buf = Hunk_AllocateTempMemory(len + 1);
	*buffer = buf;

	FS_Read(buf, len, h);

	// guarantee that it will have a trailing 0 for string operations
	buf[len] = 0;
	FS_FCloseFile(h);

	// if we are journalling and it is a config file, write it to the journal file
	if(isConfig && com_journal && com_journal->integer == 1) {
		Com_DPrintf("Writing %s to journal file.\n", qpath);
		FS_Write(&len, sizeof(len), com_journalDataFile);
		FS_Write(buf, len, com_journalDataFile);
		FS_Flush(com_journalDataFile);
	}
	return len;
}

/*
============
FS_ReadFile

Filename are relative to the quake search path
a null buffer will just return the file length without loading
============
*/
long FS_ReadFile(const char* qpath, void** buffer) { return FS_ReadFileDir(qpath, NULL, buffer); }

/*
=============
FS_FreeFile
=============
*/
void FS_FreeFile(void* buffer) {
	if(!fs_searchpaths) {
		Com_Error(ERR_FATAL, "Filesystem call made without initialization");
	}
	if(!buffer) {
		Com_Error(ERR_FATAL, "FS_FreeFile( NULL )");
	}
	fs_loadStack--;

	Hunk_FreeTempMemory(buffer);

	// if all of our temp files are free, clear all of our space
	if(fs_loadStack == 0) {
		Hunk_ClearTempMemory();
	}
}

/*
============
FS_WriteFile

Filename are relative to the quake search path
============
*/
void FS_WriteFile(const char* qpath, const void* buffer, int size) {
	fileHandle_t f;

	if(!fs_searchpaths) {
		Com_Error(ERR_FATAL, "Filesystem call made without initialization");
	}

	if(!qpath || !buffer) {
		Com_Error(ERR_FATAL, "FS_WriteFile: NULL parameter");
	}

	f = FS_FOpenFileWrite_HomeData(qpath);
	if(!f) {
		Com_Printf("Failed to open %s\n", qpath);
		return;
	}

	FS_Write(buffer, size, f);

	FS_FCloseFile(f);
}

/*
==========================================================================

ZIP FILE LOADING

==========================================================================
*/

/*
=================
FS_LoadZipFile

Creates a new pak_t in the search chain for the contents
of a zip file.
=================
*/
static pack_t* FS_LoadZipFile(const char* zipfile, const char* basename) {
	fileInPack_t* buildBuffer;
	pack_t* pack;
	unzFile uf;
	int err;
	unz_global_info gi;
	char filename_inzip[MAX_ZPATH];
	unz_file_info file_info;
	int i, len;
	long hash;
	int fs_numHeaderLongs;
	int* fs_headerLongs;
	char* namePtr;

	fs_numHeaderLongs = 0;

	uf = unzOpen(zipfile);
	err = unzGetGlobalInfo(uf, &gi);

	if(err != UNZ_OK) return NULL;

	len = 0;
	unzGoToFirstFile(uf);
	for(i = 0; i < gi.number_entry; i++) {
		err = unzGetCurrentFileInfo(uf, &file_info, filename_inzip, sizeof(filename_inzip), NULL, 0, NULL, 0);
		if(err != UNZ_OK) {
			break;
		}
		len += strlen(filename_inzip) + 1;
		unzGoToNextFile(uf);
	}

	buildBuffer = Z_Malloc((gi.number_entry * sizeof(fileInPack_t)) + len);
	namePtr = ((char*)buildBuffer) + gi.number_entry * sizeof(fileInPack_t);
	fs_headerLongs = Z_Malloc((gi.number_entry ? gi.number_entry : 1) * sizeof(int));

	// get the hash table size from the number of files in the zip
	// because lots of custom zip files have less than 32 or 64 files
	for(i = 1; i <= MAX_FILEHASH_SIZE; i <<= 1) {
		if(i > gi.number_entry) {
			break;
		}
	}

	pack = Z_Malloc(sizeof(pack_t) + i * sizeof(fileInPack_t*));
	pack->hashSize = i;
	pack->hashTable = (fileInPack_t**)(((char*)pack) + sizeof(pack_t));
	for(i = 0; i < pack->hashSize; i++) {
		pack->hashTable[i] = NULL;
	}

	Q_strncpyz(pack->pakFilename, zipfile, sizeof(pack->pakFilename));
	Q_strncpyz(pack->pakBasename, basename, sizeof(pack->pakBasename));

	// strip .zip if needed
	if(strlen(pack->pakBasename) > 4 && !Q_stricmp(pack->pakBasename + strlen(pack->pakBasename) - 4, ".zip")) {
		pack->pakBasename[strlen(pack->pakBasename) - 4] = 0;
	}

	pack->handle = uf;
	pack->numfiles = gi.number_entry;
	unzGoToFirstFile(uf);

	for(i = 0; i < gi.number_entry; i++) {
		err = unzGetCurrentFileInfo(uf, &file_info, filename_inzip, sizeof(filename_inzip), NULL, 0, NULL, 0);
		if(err != UNZ_OK) {
			break;
		}
		if(file_info.uncompressed_size > 0) {
			fs_headerLongs[fs_numHeaderLongs++] = LittleLong(file_info.crc);
		}
		Q_strlwr(filename_inzip);
		hash = FS_HashFileName(filename_inzip, pack->hashSize);
		buildBuffer[i].name = namePtr;
		strcpy(buildBuffer[i].name, filename_inzip);
		namePtr += strlen(filename_inzip) + 1;
		// store the file position in the zip
		buildBuffer[i].pos = unzGetOffset(uf);
		buildBuffer[i].len = file_info.uncompressed_size;
		buildBuffer[i].next = pack->hashTable[hash];
		pack->hashTable[hash] = &buildBuffer[i];
		unzGoToNextFile(uf);
	}

	pack->checksum = Com_BlockChecksum(&fs_headerLongs[0], sizeof(*fs_headerLongs) * fs_numHeaderLongs);
	pack->checksum = LittleLong(pack->checksum);

	Z_Free(fs_headerLongs);

	pack->buildBuffer = buildBuffer;
	return pack;
}

/*
=================
FS_FreePak

Frees a pak structure and releases all associated resources
=================
*/

static void FS_FreePak(pack_t* thepak) {
	unzClose(thepak->handle);
	Z_Free(thepak->buildBuffer);
	Z_Free(thepak);
}

/*
=================
FS_GetZipChecksum

Compares whether the given ZIP archive matches a referenced checksum
=================
*/
bool FS_CompareZipChecksum(const char* zipfile) {
	pack_t* thepak;
	int index;
	unsigned int checksum;

	thepak = FS_LoadZipFile(zipfile, "");

	if(!thepak) return false;

	checksum = thepak->checksum;
	FS_FreePak(thepak);

	for(index = 0; index < fs_numServerReferencedPaks; index++) {
		if(checksum == fs_serverReferencedPaks[index]) return true;
	}

	return false;
}

/*
=================================================================================

DIRECTORY SCANNING FUNCTIONS

=================================================================================
*/

#define MAX_FOUND_FILES 0x1000

static int FS_ReturnPath(const char* zname, char* zpath, int* depth) {
	int len, at, newdep;

	newdep = 0;
	zpath[0] = 0;
	len = 0;
	at = 0;

	while(zname[at] != 0) {
		if(zname[at] == '/' || zname[at] == '\\') {
			len = at;
			newdep++;
		}
		at++;
	}
	strcpy(zpath, zname);
	zpath[len] = 0;
	*depth = newdep;

	return len;
}

/*
==================
FS_AddFileToList
==================
*/
static int FS_AddFileToList(char* name, char* list[MAX_FOUND_FILES], int nfiles) {
	int i;

	if(nfiles == MAX_FOUND_FILES - 1) {
		return nfiles;
	}
	for(i = 0; i < nfiles; i++) {
		if(!Q_stricmp(name, list[i])) {
			return nfiles;  // already in list
		}
	}
	list[nfiles] = CopyString(name);
	nfiles++;

	return nfiles;
}

/*
===============
FS_ListFilteredFiles

Returns a uniqued list of files that match the given criteria
from all search paths
===============
*/
char** FS_ListFilteredFiles(const char* path, const char* extension, char* filter, int* numfiles, bool stripPath) {
	int nfiles;
	char** listCopy;
	char* list[MAX_FOUND_FILES];
	searchpath_t* search;
	int i;
	int pathLength;
	int extensionLength;
	int length, pathDepth, pathSkip;
	pack_t* pak;
	fileInPack_t* buildBuffer;
	char zpath[MAX_ZPATH];

	if(!fs_searchpaths) {
		Com_Error(ERR_FATAL, "Filesystem call made without initialization");
	}

	if(!path) {
		*numfiles = 0;
		return NULL;
	}
	if(!extension) {
		extension = "";
	}

	pathLength = strlen(path);
	if(pathLength > 0 && (path[pathLength - 1] == '\\' || path[pathLength - 1] == '/')) {
		pathLength--;
	}
	extensionLength = strlen(extension);
	nfiles = 0;
	FS_ReturnPath(path, zpath, &pathDepth);

	//
	// search through the path, one element at a time, adding to list
	//
	for(search = fs_searchpaths; search; search = search->next) {
		// is the element a ZIP archive?
		if(search->pack) {
			// look through all the ZIP archive elements
			pak = search->pack;
			buildBuffer = pak->buildBuffer;
			for(i = 0; i < pak->numfiles; i++) {
				char* name;
				int zpathLen, depth;

				// check for directory match
				name = buildBuffer[i].name;

				if(stripPath) {
					pathSkip = pathLength;
					if(pathLength) {
						pathSkip++;  // include the '/'
					}
				} else {
					pathSkip = 0;
				}

				if(filter) {
					// case insensitive
					if(!Com_FilterPath(filter, name, false)) continue;

					// unique the match
					nfiles = FS_AddFileToList(name + pathSkip, list, nfiles);
				} else {
					zpathLen = FS_ReturnPath(name, zpath, &depth);

					if((depth - pathDepth) > 2 || pathLength > zpathLen || Q_stricmpn(name, path, pathLength)) {
						continue;
					}

					// check for extension match
					length = strlen(name);
					if(length < extensionLength) {
						continue;
					}

					if(Q_stricmp(name + length - extensionLength, extension)) {
						continue;
					}

					// unique the match
					nfiles = FS_AddFileToList(name + pathSkip, list, nfiles);
				}
			}
		} else if(search->dir) {  // scan for files in the filesystem
			char* netpath;
			int numSysFiles;
			char** sysFiles;
			char* name;


				netpath = FS_BuildOSPath(search->dir->path, search->dir->gamedir, path);
				sysFiles = Sys_ListFiles(netpath, extension, filter, &numSysFiles, false);
				for(i = 0; i < numSysFiles; i++) {
					// unique the match
					name = sysFiles[i];
					nfiles = FS_AddFileToList(name, list, nfiles);
				}
				Sys_FreeFileList(sysFiles);
			}
		}

	// return a copy of the list
	*numfiles = nfiles;

	if(!nfiles) {
		return NULL;
	}

	listCopy = Z_Malloc((nfiles + 1) * sizeof(*listCopy));
	for(i = 0; i < nfiles; i++) {
		listCopy[i] = list[i];
	}
	listCopy[i] = NULL;

	return listCopy;
}

/*
=================
FS_ListFiles
=================
*/
char** FS_ListFiles(const char* path, const char* extension, int* numfiles) { return FS_ListFilteredFiles(path, extension, NULL, numfiles, true); }

/*
=================
FS_FreeFileList
=================
*/
void FS_FreeFileList(char** list) {
	int i;

	if(!fs_searchpaths) {
		Com_Error(ERR_FATAL, "Filesystem call made without initialization");
	}

	if(!list) {
		return;
	}

	for(i = 0; list[i]; i++) {
		Z_Free(list[i]);
	}

	Z_Free(list);
}

/*
================
FS_GetFileList
================
*/
int FS_GetFileList(const char* path, const char* extension, char* listbuf, int bufsize) {
	int nFiles, i, nTotal, nLen;
	char** pFiles = NULL;

	*listbuf = 0;
	nFiles = 0;
	nTotal = 0;

	pFiles = FS_ListFiles(path, extension, &nFiles);

	for(i = 0; i < nFiles; i++) {
		nLen = strlen(pFiles[i]) + 1;
		if(nTotal + nLen + 1 < bufsize) {
			strcpy(listbuf, pFiles[i]);
			listbuf += nLen;
			nTotal += nLen;
		} else {
			nFiles = i;
			break;
		}
	}

	FS_FreeFileList(pFiles);

	return nFiles;
}

//============================================================================

/*
================
FS_Dir_f
================
*/
void FS_Dir_f(void) {
	char* path;
	char* extension;
	char** dirnames;
	int ndirs;
	int i;

	if(Cmd_Argc() < 2 || Cmd_Argc() > 3) {
		Com_Printf("usage: dir <directory> [extension]\n");
		return;
	}

	if(Cmd_Argc() == 2) {
		path = Cmd_Argv(1);
		extension = "";
	} else {
		path = Cmd_Argv(1);
		extension = Cmd_Argv(2);
	}

	Com_Printf("Directory of %s %s\n", path, extension);
	Com_Printf("---------------\n");

	dirnames = FS_ListFiles(path, extension, &ndirs);

	for(i = 0; i < ndirs; i++) {
		Com_Printf("%s\n", dirnames[i]);
	}
	FS_FreeFileList(dirnames);
}

/*
===========
FS_ConvertPath
===========
*/
void FS_ConvertPath(char* s) {
	while(*s) {
		if(*s == '\\' || *s == ':') {
			*s = '/';
		}
		s++;
	}
}

/*
===========
FS_PathCmp

Ignore case and seprator char distinctions
===========
*/
int FS_PathCmp(const char* s1, const char* s2) {
	int c1, c2;

	do {
		c1 = *s1++;
		c2 = *s2++;

		if(c1 >= 'a' && c1 <= 'z') {
			c1 -= ('a' - 'A');
		}
		if(c2 >= 'a' && c2 <= 'z') {
			c2 -= ('a' - 'A');
		}

		if(c1 == '\\' || c1 == ':') {
			c1 = '/';
		}
		if(c2 == '\\' || c2 == ':') {
			c2 = '/';
		}

		if(c1 < c2) {
			return -1;  // strings not equal
		}
		if(c1 > c2) {
			return 1;
		}
	} while(c1);

	return 0;  // strings are equal
}

/*
================
FS_SortFileList
================
*/
void FS_SortFileList(char** filelist, int numfiles) {
	int i, j, k, numsortedfiles;
	char** sortedlist;

	sortedlist = Z_Malloc((numfiles + 1) * sizeof(*sortedlist));
	sortedlist[0] = NULL;
	numsortedfiles = 0;
	for(i = 0; i < numfiles; i++) {
		for(j = 0; j < numsortedfiles; j++) {
			if(FS_PathCmp(filelist[i], sortedlist[j]) < 0) {
				break;
			}
		}
		for(k = numsortedfiles; k > j; k--) {
			sortedlist[k] = sortedlist[k - 1];
		}
		sortedlist[j] = filelist[i];
		numsortedfiles++;
	}
	Com_Memcpy(filelist, sortedlist, numfiles * sizeof(*filelist));
	Z_Free(sortedlist);
}

/*
================
FS_NewDir_f
================
*/
void FS_NewDir_f(void) {
	char* filter;
	char** dirnames;
	int ndirs;
	int i;

	if(Cmd_Argc() < 2) {
		Com_Printf("usage: fdir <filter>\n");
		Com_Printf("example: fdir *q3dm*.bsp\n");
		return;
	}

	filter = Cmd_Argv(1);

	Com_Printf("---------------\n");

	dirnames = FS_ListFilteredFiles("", "", filter, &ndirs, false);

	FS_SortFileList(dirnames, ndirs);

	for(i = 0; i < ndirs; i++) {
		FS_ConvertPath(dirnames[i]);
		Com_Printf("%s\n", dirnames[i]);
	}
	Com_Printf("%d files listed\n", ndirs);
	FS_FreeFileList(dirnames);
}

/*
============
FS_Path_f

============
*/
void FS_Path_f(void) {
	searchpath_t* s;
	int i;

	Com_Printf("We are looking in the current search path:\n");
	for(s = fs_searchpaths; s; s = s->next) {
		if(s->pack) {
			Com_Printf("%s (%i files)\n", s->pack->pakFilename, s->pack->numfiles);
		} else {
			Com_Printf("%s%c%s\n", s->dir->path, PATH_SEP, s->dir->gamedir);
		}
	}

	Com_Printf("\n");
	for(i = 1; i < MAX_FILE_HANDLES; i++) {
		if(fsh[i].handleFiles.file.o) {
			Com_Printf("handle %i: %s\n", i, fsh[i].name);
		}
	}
}

/*
============
FS_TouchFile_f
============
*/
void FS_TouchFile_f(void) {
	fileHandle_t f;

	if(Cmd_Argc() != 2) {
		Com_Printf("Usage: touchFile <file>\n");
		return;
	}

	FS_FOpenFileRead(Cmd_Argv(1), &f, false);
	if(f) {
		FS_FCloseFile(f);
	}
}

/*
============
FS_Which
============
*/

bool FS_Which(const char* filename, void* searchPath) {
	searchpath_t* search = searchPath;

	if(FS_FOpenFileReadDir(filename, search, NULL, false) > 0) {
		if(search->pack) {
			Com_Printf("File \"%s\" found in \"%s\"\n", filename, search->pack->pakFilename);
			return true;
		} else if(search->dir) {
			Com_Printf("File \"%s\" found at \"%s\"\n", filename, search->dir->fullpath);
			return true;
		}
	}

	return false;
}

/*
============
FS_Which_f
============
*/
void FS_Which_f(void) {
	searchpath_t* search;
	char* filename;

	filename = Cmd_Argv(1);

	if(!filename[0]) {
		Com_Printf("Usage: which <file>\n");
		return;
	}

	// qpaths are not supposed to have a leading slash
	if(filename[0] == '/' || filename[0] == '\\') {
		filename++;
	}

	// just wants to see if file is there
	for(search = fs_searchpaths; search; search = search->next) {
		if(FS_Which(filename, search)) return;
	}

	Com_Printf("File not found: \"%s\"\n", filename);
}

//===========================================================================

static int QDECL paksort(const void* a, const void* b) {
	char *aa, *bb;

	aa = *(char**)a;
	bb = *(char**)b;

	return FS_PathCmp(aa, bb);
}

/*
================
FS_AddGameDirectory

Adds the directory to the head of the path,
then loads the zip headers
================
*/
static void FS_AddGameDirectory(const char* path, const char* dir) {
	searchpath_t* sp;
	searchpath_t* search;
	pack_t* pak;
	char curpath[MAX_OSPATH];
	int numfiles = 0;
	char** zipfiles;
	int i;

	for(sp = fs_searchpaths; sp; sp = sp->next) {
		if(sp->dir && !Q_stricmp(sp->dir->path, path) && !Q_stricmp(sp->dir->gamedir, dir)) return;
	}

	Q_strncpyz(curpath, FS_BaseDir_BuildOSPath(path, dir), sizeof(curpath));
	zipfiles = Sys_ListFiles(curpath, ".zip", NULL, &numfiles, false);
	if(zipfiles && numfiles > 1) qsort(zipfiles, numfiles, sizeof(char*), paksort);

	/* ZIP names are sorted ascending and inserted at the head; the highest sorts first. */
	for(i = 0; zipfiles && i < numfiles; ++i) {
		char zipPath[MAX_OSPATH];
		Q_strncpyz(zipPath, FS_BaseDir_BuildOSPath(curpath, zipfiles[i]), sizeof(zipPath));
		pak = FS_LoadZipFile(zipPath, zipfiles[i]);
		if(!pak) continue;
		Q_strncpyz(pak->pakPathname, curpath, sizeof(pak->pakPathname));
		Q_strncpyz(pak->pakGamename, dir, sizeof(pak->pakGamename));
		fs_packFiles += pak->numfiles;
		search = Z_Malloc(sizeof(*search));
		search->pack = pak;
		search->dir = NULL;
		search->next = fs_searchpaths;
		fs_searchpaths = search;
	}
	Sys_FreeFileList(zipfiles);

	/* The loose directory is placed before its ZIPs. */
	search = Z_Malloc(sizeof(*search));
	search->pack = NULL;
	search->dir = Z_Malloc(sizeof(*search->dir));
	Q_strncpyz(search->dir->path, path, sizeof(search->dir->path));
	Q_strncpyz(search->dir->fullpath, curpath, sizeof(search->dir->fullpath));
	Q_strncpyz(search->dir->gamedir, dir, sizeof(search->dir->gamedir));
	search->next = fs_searchpaths;
	fs_searchpaths = search;
}


static bool FS_IsValidAddonName(const char* name) {
	const unsigned char* p = (const unsigned char*)name;
	/* Reserve room for the VFS path "addons/<id>/mod.json". */
	if(!name || !*name || strlen(name) >= MAX_QPATH - 16) return false;
	while(*p) {
		if(!((*p >= 'a' && *p <= 'z') || (*p >= 'A' && *p <= 'Z') ||
		     (*p >= '0' && *p <= '9') || *p == '_' || *p == '-')) return false;
		++p;
	}
	return true;
}

static int QDECL FS_AddonNameSort(const void* a, const void* b) {
	const char* aa = *(const char**)a;
	const char* bb = *(const char**)b;
	int result = Q_stricmp(aa, bb);
	return result ? result : strcmp(aa, bb);
}

static int QDECL FS_AddonMountSort(const void* a, const void* b) {
	const addonConfig_t* aa = (const addonConfig_t*)a;
	const addonConfig_t* bb = (const addonConfig_t*)b;
	/* Mount the bottom of the sidebar first: FS_AddGameDirectory prepends paths,
	 * so the first sidebar item ends up at the head and wins file overrides. */
	if(aa->order < bb->order) return 1;
	if(aa->order > bb->order) return -1;
	return -strcmp(aa->name, bb->name);
}

static void FS_AddDirectorySearchPath(const char* path, const char* dir, bool prepend) {
	searchpath_t* search;
	searchpath_t** tail;
	search = Z_Malloc(sizeof(*search));
	search->pack = NULL;
	search->dir = Z_Malloc(sizeof(*search->dir));
	Q_strncpyz(search->dir->path, path, sizeof(search->dir->path));
	Q_strncpyz(search->dir->gamedir, dir, sizeof(search->dir->gamedir));
	Q_strncpyz(search->dir->fullpath, FS_BaseDir_BuildOSPath(path, dir), sizeof(search->dir->fullpath));
	if(prepend || !fs_searchpaths) {
		search->next = fs_searchpaths;
		fs_searchpaths = search;
		return;
	}
	tail = &fs_searchpaths;
	while(*tail) tail = &(*tail)->next;
	search->next = NULL;
	*tail = search;
}

static void FS_RemoveAddonSearchPaths(void) {
	searchpath_t** link = &fs_searchpaths;
	while(*link) {
		searchpath_t* current = *link;
		const char* name = current->dir ? current->dir->gamedir : (current->pack ? current->pack->pakGamename : "");
		if(!Q_stricmpn(name, "addons/", 7)) {
			*link = current->next;
			if(current->pack) {
				fs_packFiles -= current->pack->numfiles;
				if(fs_packFiles < 0) fs_packFiles = 0;
				FS_FreePak(current->pack);
			}
			if(current->dir) Z_Free(current->dir);
			Z_Free(current);
			continue;
		}
		link = &current->next;
	}
}

void FS_LoadAddons(void) {
	addonConfig_t* oldList;
	addonConfig_t* newList;
	char addonsPath[MAX_OSPATH];
	char manifestPath[MAX_OSPATH];
	char addonPath[MAX_QPATH];
	char cvarName[MAX_QPATH];
	char cvarValue[32];
	char** folders;
	int folderCount = 0, oldCount = 0, newCount = 0, maxOrder = 0;
	int i, j;
	bool hadOldList = false;

	if(!fs_searchpaths) return;
	oldList = Z_Malloc(sizeof(*oldList) * MAX_ADDONS);
	newList = Z_Malloc(sizeof(*newList) * MAX_ADDONS);
	memset(oldList, 0, sizeof(*oldList) * MAX_ADDONS);
	memset(newList, 0, sizeof(*newList) * MAX_ADDONS);

	/* Read previous cvar records before reindexing. */
	for(i = 1; i <= MAX_ADDONS; ++i) {
		cvar_t* nameVar;
		cvar_t* enabledVar;
		cvar_t* orderVar;
		Com_sprintf(cvarName, sizeof(cvarName), "addons.%d.name", i);
		nameVar = Cvar_FindVar(cvarName);
		if(!nameVar || !FS_IsValidAddonName(nameVar->string)) continue;
		Q_strncpyz(oldList[oldCount].name, nameVar->string, sizeof(oldList[oldCount].name));
		Com_sprintf(cvarName, sizeof(cvarName), "addons.%d.enabled", i);
		enabledVar = Cvar_FindVar(cvarName);
		oldList[oldCount].enabled = enabledVar ? (enabledVar->integer != 0) : 1;
		Com_sprintf(cvarName, sizeof(cvarName), "addons.%d.order", i);
		orderVar = Cvar_FindVar(cvarName);
		oldList[oldCount].order = orderVar ? orderVar->integer : i * 10;
		oldList[oldCount].hasOrder = true;
		oldCount++;
		hadOldList = true;
	}

	Q_strncpyz(addonsPath, FS_BaseDir_BuildOSPath(fs_installPath, "addons"), sizeof(addonsPath));
	folders = Sys_ListFiles(addonsPath, "/", NULL, &folderCount, true);
	if(folders && folderCount > 1) qsort(folders, folderCount, sizeof(char*), FS_AddonNameSort);

	for(i = 0; folders && i < folderCount; ++i) {
		FILE* manifest;
		if(!FS_IsValidAddonName(folders[i])) continue;
		if(newCount >= MAX_ADDONS) {
			Com_Printf(S_COLOR_YELLOW "Addon limit (%d) reached; remaining folders ignored\n", MAX_ADDONS);
			break;
		}
		Com_sprintf(manifestPath, sizeof(manifestPath), "%s%c%s%cmod.json", addonsPath, PATH_SEP, folders[i], PATH_SEP);
		manifest = Sys_FOpen(manifestPath, "rb");
		if(!manifest) {
			Com_Printf(S_COLOR_YELLOW "Skipping addon '%s': mod.json is missing\n", folders[i]);
			continue;
		}
		fclose(manifest);
		Q_strncpyz(newList[newCount].name, folders[i], sizeof(newList[newCount].name));
		newList[newCount].enabled = 1;
		newList[newCount].order = 0;
		newList[newCount].hasOrder = false;
		for(j = 0; j < oldCount; ++j) {
			if(oldList[j].name[0] && !strcmp(oldList[j].name, newList[newCount].name)) {
				newList[newCount].enabled = oldList[j].enabled;
				newList[newCount].order = oldList[j].order;
				newList[newCount].hasOrder = oldList[j].hasOrder;
				oldList[j].name[0] = '\0';
				break;
			}
		}
		if(newList[newCount].hasOrder && newList[newCount].order > maxOrder) maxOrder = newList[newCount].order;
		newCount++;
	}
	Sys_FreeFileList(folders);

	/* New addons start enabled. On first run they get alphabetical order; later they append. */
	for(i = 0; i < newCount; ++i) {
		if(!newList[i].hasOrder) {
			if(!hadOldList && maxOrder == 0) maxOrder = i * 10;
			if(maxOrder <= INT_MAX - 10) maxOrder += 10;
			else maxOrder = INT_MAX; /* Saturate rather than wrapping to highest priority. */
			newList[i].order = maxOrder;
			newList[i].hasOrder = true;
		}
	}

	/* Clear the old index space, then write a compact alphabetical list. */
	for(i = 1; i <= MAX_ADDONS; ++i) {
		const char* fields[] = {"name", "enabled", "order"};
		for(j = 0; j < ARRAY_LEN(fields); ++j) {
			cvar_t* cv;
			Com_sprintf(cvarName, sizeof(cvarName), "addons.%d.%s", i, fields[j]);
			cv = Cvar_FindVar(cvarName);
			if(cv) Cvar_Unset(cv);
		}
	}
	for(i = 0; i < newCount; ++i) {
		Com_sprintf(cvarName, sizeof(cvarName), "addons.%d.name", i + 1);
		Cvar_Get(cvarName, newList[i].name, CVAR_ARCHIVE);
		Com_sprintf(cvarName, sizeof(cvarName), "addons.%d.enabled", i + 1);
		Com_sprintf(cvarValue, sizeof(cvarValue), "%d", newList[i].enabled ? 1 : 0);
		Cvar_Get(cvarName, cvarValue, CVAR_ARCHIVE);
		Com_sprintf(cvarName, sizeof(cvarName), "addons.%d.order", i + 1);
		Com_sprintf(cvarValue, sizeof(cvarValue), "%d", newList[i].order);
		Cvar_Get(cvarName, cvarValue, CVAR_ARCHIVE);
	}

	/* Mount bottom-to-top. The sidebar's first item (lowest order) wins overrides. */
	FS_RemoveAddonSearchPaths();
	qsort(newList, newCount, sizeof(*newList), FS_AddonMountSort);
	for(i = 0; i < newCount; ++i) {
		if(!newList[i].enabled) continue;
		Com_sprintf(addonPath, sizeof(addonPath), "addons/%s", newList[i].name);
		FS_AddGameDirectory(fs_installPath, addonPath);
	}
	Com_Printf("Registered %d local addons (limit %d).\n", newCount, MAX_ADDONS);
	Z_Free(oldList);
	Z_Free(newList);
}

/*
================
FS_idPak
================
*/
bool FS_idPak(char* pak, char* base, int numPaks) {
	int i;

	for(i = 0; i < NUM_ID_PAKS; i++) {
		if(!FS_FilenameCompare(pak, va("%s/pak%d", base, i))) {
			break;
		}
	}
	if(i < numPaks) {
		return true;
	}
	return false;
}

/*
================
FS_CheckDirTraversal

Check whether the string contains stuff like "../" to prevent directory traversal bugs
and return true if it does.
================
*/

bool FS_CheckDirTraversal(const char* checkdir) {
	if(!checkdir || !*checkdir || checkdir[0] == '/' || strchr(checkdir, '\\') || strchr(checkdir, ':')) return true;
	if(strstr(checkdir, "..") || strstr(checkdir, "//")) return true;
	return false;
}

/*
================
FS_InvalidGameDir

return true if path is a reference to current directory or directory traversal
or a sub-directory
================
*/
bool FS_InvalidGameDir(const char* gamedir) {
	if(!strcmp(gamedir, ".") || !strcmp(gamedir, "..") || strchr(gamedir, '/') || strchr(gamedir, '\\')) {
		return true;
	}

	return false;
}

/*
==========================
FS_SetServerReferencedPaks

Stores the server's optional ZIP autodownload manifest. This list does not
restrict local file access and never contains client addon state.
==========================
*/
void FS_SetServerReferencedPaks(const char* pakSums, const char* pakNames) {
	int i, checksumCount, nameCount = 0;

	for(i = 0; i < MAX_SEARCH_PATHS; ++i) {
		fs_serverReferencedPaks[i] = 0;
		if(fs_serverReferencedPakNames[i]) {
			Z_Free(fs_serverReferencedPakNames[i]);
			fs_serverReferencedPakNames[i] = NULL;
		}
	}

	Cmd_TokenizeString(pakSums ? pakSums : "");
	checksumCount = Cmd_Argc();
	if(checksumCount > MAX_SEARCH_PATHS) checksumCount = MAX_SEARCH_PATHS;
	for(i = 0; i < checksumCount; ++i) {
		fs_serverReferencedPaks[i] = (unsigned int)strtoul(Cmd_Argv(i), NULL, 10);
	}

	if(pakNames && *pakNames) {
		Cmd_TokenizeString(pakNames);
		nameCount = Cmd_Argc();
		if(nameCount > checksumCount) nameCount = checksumCount;
		for(i = 0; i < nameCount; ++i) {
			fs_serverReferencedPakNames[i] = CopyString(Cmd_Argv(i));
		}
	}

	fs_numServerReferencedPaks = nameCount;
}

/*
================
FS_ComparePaks

----------------
dlstring == true

Returns a list of base-game ZIP archives that may be downloaded from the server.
They are stored under userdata/downloads/ and mounted after the filesystem restarts.

The string is the format:

@remotename@localname [repeat]

static int		fs_numServerReferencedPaks;
static int		fs_serverReferencedPaks[MAX_SEARCH_PATHS];
static char		*fs_serverReferencedPakNames[MAX_SEARCH_PATHS];

----------------
dlstring == false

we are not interested in a download string format, we want something human-readable
(this is used for diagnostics while comparing server-referenced ZIPs)

================
*/
bool FS_ComparePaks(char* neededpaks, int len, bool dlstring) {
	searchpath_t* sp;
	bool havepak;
	char* origpos = neededpaks;
	int i;

	if(!fs_numServerReferencedPaks) return false;  // Server didn't send any pack information along

	*neededpaks = 0;

	for(i = 0; i < fs_numServerReferencedPaks; i++) {
		char localPakName[MAX_ZPATH];
		char* basename;

		// The server uses game/<archive>, while the client stores downloads flat.
		Q_strncpyz(localPakName, fs_serverReferencedPakNames[i], sizeof(localPakName));
		basename = COM_SkipPath(localPakName);

		// Ok, see if we have this ZIP archive
		havepak = false;

		// never autodownload any of the id paks
		if(FS_idPak(fs_serverReferencedPakNames[i], NOIRE_GAME_DIR, NUM_ID_PAKS)) {
			continue;
		}

		// Make sure the server cannot make us write to non-quake3 directories.
		if(FS_CheckDirTraversal(fs_serverReferencedPakNames[i])) {
			Com_Printf("WARNING: Invalid download name %s\n", fs_serverReferencedPakNames[i]);
			continue;
		}

		for(sp = fs_searchpaths; sp; sp = sp->next) {
			if(sp->pack && sp->pack->checksum == fs_serverReferencedPaks[i]) {
				havepak = true;  // This is it!
				break;
			}
		}

		if(!havepak && fs_serverReferencedPakNames[i] && *fs_serverReferencedPakNames[i]) {
			// Don't got it

			if(dlstring) {
				// We need this to make sure we won't hit the end of the buffer or the server could
				// overwrite non-zip files on clients by writing so much crap into neededpaks that
				// Q_strcat cuts off the .zip extension.

				origpos += strlen(origpos);

				// Remote name
				Q_strcat(neededpaks, len, "@");
				Q_strcat(neededpaks, len, fs_serverReferencedPakNames[i]);
				Q_strcat(neededpaks, len, ".zip");

				// Local name
				Q_strcat(neededpaks, len, "@");
				// Do we have one with the same name?
				if(FS_BaseDir_FileExists_HomeData(va("downloads/%s.zip", basename))) {
					char st[MAX_ZPATH];
					// We already have one called this, we need to download it to another name
					// Make something up with the checksum in it
					Com_sprintf(st, sizeof(st), "downloads/%s.%08x.zip", basename, fs_serverReferencedPaks[i]);
					Q_strcat(neededpaks, len, st);
				} else {
					Q_strcat(neededpaks, len, "downloads/");
					Q_strcat(neededpaks, len, basename);
					Q_strcat(neededpaks, len, ".zip");
				}

				// Find out whether it might have overflowed the buffer and don't add this file to the
				// list if that is the case.
				if(strlen(origpos) + (origpos - neededpaks) >= len - 1) {
					*origpos = '\0';
					break;
				}
			} else {
				Q_strcat(neededpaks, len, fs_serverReferencedPakNames[i]);
				Q_strcat(neededpaks, len, ".zip");
				// Do we have one with the same name?
				if(FS_BaseDir_FileExists_HomeData(va("downloads/%s.zip", basename))) {
					Q_strcat(neededpaks, len, " (local file exists with wrong checksum)");
				}
				Q_strcat(neededpaks, len, "\n");
			}
		}
	}

	if(*neededpaks) {
		return true;
	}

	return false;  // We have them all
}

/*
================
FS_Shutdown

Frees all resources.
================
*/
void FS_Shutdown(bool closemfp) {
	searchpath_t *p, *next;
	int i;

	for(i = 0; i < MAX_FILE_HANDLES; i++) {
		if(fsh[i].handleFiles.file.o) {
			FS_FCloseFile(i);
		}
	}

	// free everything
	for(p = fs_searchpaths; p; p = next) {
		next = p->next;

		if(p->pack) FS_FreePak(p->pack);
		if(p->dir) Z_Free(p->dir);

		Z_Free(p);
	}

	// any FS_ calls will now be an error until reinitialized
	fs_searchpaths = NULL;
	for(i = 0; i < MAX_SEARCH_PATHS; ++i) {
		fs_serverReferencedPaks[i] = 0;
		if(fs_serverReferencedPakNames[i]) {
			Z_Free(fs_serverReferencedPakNames[i]);
			fs_serverReferencedPakNames[i] = NULL;
		}
	}
	fs_numServerReferencedPaks = 0;

	Cmd_RemoveCommand("path");
	Cmd_RemoveCommand("dir");
	Cmd_RemoveCommand("fdir");
	Cmd_RemoveCommand("touchFile");
	Cmd_RemoveCommand("which");

#ifdef FS_MISSING
	if(closemfp) {
		fclose(missingFiles);
	}
#endif
}

#ifndef STANDALONE
void Com_AppendCDKey(const char* filename);
void Com_ReadCDKey(const char* filename);
#endif


static void FS_Startup(void) {
	Com_Printf("----- FS_Startup -----\n");
	fs_packFiles = 0;
	fs_debug = Cvar_Get("fs_debug", "0", 0);

	Q_strncpyz(fs_installPath, Sys_DefaultInstallPath(), sizeof(fs_installPath));
	Q_strncpyz(fs_userdataPath, FS_BaseDir_BuildOSPath(fs_installPath, "userdata"), sizeof(fs_userdataPath));
	Q_strncpyz(fs_downloadPath, FS_BaseDir_BuildOSPath(fs_userdataPath, "downloads"), sizeof(fs_downloadPath));
	Q_strncpyz(fs_configPath, FS_BaseDir_BuildOSPath(fs_userdataPath, "config"), sizeof(fs_configPath));
	Q_strncpyz(fs_defaultGameDir, NOIRE_GAME_DIR, sizeof(fs_defaultGameDir));

	FS_CreatePath(FS_BaseDir_BuildOSPath(fs_userdataPath, "placeholder"));
	FS_CreatePath(FS_BaseDir_BuildOSPath(fs_downloadPath, "placeholder"));
	FS_CreatePath(FS_BaseDir_BuildOSPath(fs_configPath, "placeholder"));
	Sys_Mkdir(FS_BaseDir_BuildOSPath(fs_installPath, "addons"));

	FS_AddGameDirectory(fs_userdataPath, "downloads");
	FS_AddGameDirectory(fs_installPath, NOIRE_GAME_DIR);
	/* Config overrides the game defaults; userdata and install root remain read-only VFS roots. */
	FS_AddDirectorySearchPath(fs_userdataPath, "config", true);
	FS_AddDirectorySearchPath(fs_userdataPath, ".", false);
	FS_AddDirectorySearchPath(fs_installPath, ".", false);

	Cmd_AddCommand("path", FS_Path_f);
	Cmd_AddCommand("dir", FS_Dir_f);
	Cmd_AddCommand("fdir", FS_NewDir_f);
	Cmd_AddCommand("touchFile", FS_TouchFile_f);
	Cmd_AddCommand("which", FS_Which_f);
	Q_strncpyz(fs_defaultGameDir, NOIRE_GAME_DIR, sizeof(fs_defaultGameDir));
	FS_Path_f();
	Com_Printf("----------------------\n");
	Com_Printf("%d files in ZIP archives\n", fs_packFiles);
}


/*
=====================
FS_ReferencedPakChecksums

Returns a space separated string containing the checksums of all referenced zip files.
The server will send this to the clients so they can check which files should be auto-downloaded.
=====================
*/
const char* FS_ReferencedPakChecksums(void) {
	static char info[BIG_INFO_STRING];
	searchpath_t* search;

	info[0] = 0;

	for(search = fs_searchpaths; search; search = search->next) {
		// is the element a ZIP archive?
		if(search->pack && !Q_stricmp(search->pack->pakGamename, NOIRE_GAME_DIR)) {
			if(search->pack->referenced) {
				Q_strcat(info, sizeof(info), va("%i ", search->pack->checksum));
			}
		}
	}

	return info;
}

/*
=====================
FS_ReferencedPakNames

Returns a space separated string containing the names of all referenced zip files.
The server will send this to the clients so they can check which files should be auto-downloaded.
=====================
*/
const char* FS_ReferencedPakNames(void) {
	static char info[BIG_INFO_STRING];
	searchpath_t* search;

	info[0] = 0;

	/* Only base game ZIPs can be announced for multiplayer downloads. */
	for(search = fs_searchpaths; search; search = search->next) {
		// is the element a ZIP archive?
		if(search->pack && !Q_stricmp(search->pack->pakGamename, NOIRE_GAME_DIR)) {
			if(search->pack->referenced) {
				if(*info) {
					Q_strcat(info, sizeof(info), " ");
				}
				Q_strcat(info, sizeof(info), search->pack->pakGamename);
				Q_strcat(info, sizeof(info), "/");
				Q_strcat(info, sizeof(info), search->pack->pakBasename);
			}
		}
	}

	return info;
}

/*
=====================
FS_ClearPakReferences
=====================
*/
void FS_ClearPakReferences(int flags) {
	searchpath_t* search;

	if(!flags) {
		flags = -1;
	}
	for(search = fs_searchpaths; search; search = search->next) {
		// is the element a ZIP archive and has it been referenced?
		if(search->pack) {
			search->pack->referenced &= ~flags;
		}
	}
}

/*
================
FS_InitFilesystem

Called only at initial startup, not when the filesystem
is resetting due to a game change
================
*/
void FS_InitFilesystem(void) {
	FS_Startup();
	if(FS_ReadFile("default.cfg", NULL) <= 0) Com_Error(ERR_FATAL, "Couldn't load game/default.cfg");
}

void FS_Restart(void) {
	FS_Shutdown(false);
	FS_Startup();
	if(FS_ReadFile("default.cfg", NULL) <= 0) Com_Error(ERR_FATAL, "Couldn't load game/default.cfg");
	FS_LoadAddons();
}

/*
========================================================================================

Handle based file calls for virtual machines

========================================================================================
*/

int FS_FOpenFileByMode(const char* qpath, fileHandle_t* f, fsMode_t mode) {
	int r;
	bool sync;

	sync = false;

	switch(mode) {
		case FS_READ: r = FS_FOpenFileRead(qpath, f, true); break;
		case FS_WRITE:
			*f = FS_FOpenFileWrite_HomeData(qpath);
			r = 0;
			if(*f == 0) {
				r = -1;
			}
			break;
		case FS_APPEND_SYNC: sync = true;
		case FS_APPEND:
			*f = FS_FOpenFileAppend_HomeData(qpath);
			r = 0;
			if(*f == 0) {
				r = -1;
			}
			break;
		default: Com_Error(ERR_FATAL, "FS_FOpenFileByMode: bad mode"); return -1;
	}

	if(!f) {
		return r;
	}

	if(*f) {
		fsh[*f].fileSize = r;
	}
	fsh[*f].handleSync = sync;

	return r;
}

int FS_FTell(fileHandle_t f) {
	int pos;
	if(fsh[f].zipFile == true) {
		pos = unztell(fsh[f].handleFiles.file.z);
	} else {
		pos = ftell(fsh[f].handleFiles.file.o);
	}
	return pos;
}

void FS_Flush(fileHandle_t f) { fflush(fsh[f].handleFiles.file.o); }

void FS_FilenameCompletion(const char* dir, const char* ext, char* filter, bool stripExt, void (*callback)(const char* s)) {
	char** filenames;
	int nfiles;
	int i;
	char filename[MAX_STRING_CHARS];

	filenames = FS_ListFilteredFiles(dir, ext, filter, &nfiles, true);

	FS_SortFileList(filenames, nfiles);

	for(i = 0; i < nfiles; i++) {
		FS_ConvertPath(filenames[i]);
		Q_strncpyz(filename, filenames[i], MAX_STRING_CHARS);

		if(stripExt) {
			COM_StripExtension(filename, filename, sizeof(filename));
		}

		callback(filename);
	}
	FS_FreeFileList(filenames);
}

const char* FS_GetCurrentGameDir(void) {
	return NOIRE_GAME_DIR;
}
