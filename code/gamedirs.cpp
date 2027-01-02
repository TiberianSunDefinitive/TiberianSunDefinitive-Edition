/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "gamedirs.h"

#include "cdfile.h"
#include "dbgprint.h"
#include "deploybrand.h"
#include "ini.h"
#include "profile.h"
#include "rawfile.h"
#include "savedirconfig.h"

#include <algorithm>

/*
 * The directories the command line named. Empty means the game's own directory, so an
 * installation that names neither resolves every file exactly as it always did.
 */
static std::string DataDirectory;
static std::string UserDirectory;
static std::string DeploymentProjectName;
static std::string DeploymentProjectVersion;
static std::string ConfiguredSavedGamesFolder;
static std::string DeploymentMoviesDirectory;
static std::string DeploymentUpdaterFeedUrl;
static std::string DeploymentUpdaterChannel;
static std::string DeploymentUpdaterDismissedVersion;
static bool DeploymentUpdaterHasAutoCheck = false;
static bool DeploymentUpdaterAutoCheck = true;

/*
 * The folders a deployment's files are looked for in when no configuration names any. A
 * configuration's list replaces this rather than adding to it.
 */
static char const * const DefaultSearchFolders = "INI,MIX,Maps";

static char const * const ConfigName = "OPENTS.INI";

/*
 * The folder saved games are kept in, under whichever directory the player's own files go.
 */
static char const * const SavedGamesFolder = "Saved Games";

/*
 * The folders the configuration itself is looked for in, relative to the data directory.
 */
static char const * const ConfigProbes[] = {"", "INI\\", "MIX\\"};


static std::string Trim_Path(std::string const & path)
{
	std::string::size_type first = path.find_first_not_of(" \t");
	if (first == std::string::npos) {
		return(std::string());
	}

	std::string::size_type last = path.find_last_not_of(" \t");
	return(path.substr(first, last - first + 1));
}


/// <summary>
/// Puts a directory in the form a file name can simply be appended to, which is what the
/// search chain has always expected of one.
/// </summary>
/// <param name="path">The directory to terminate.</param>
/// <returns>The directory, ending in a separator.</returns>
static std::string Terminate_Path(std::string const & path)
{
	if (path.empty()) {
		return(path);
	}

	switch (path[path.length() - 1]) {
		case '\\':
		case '/':
		case ':':
			return(path);

		default:
			return(path + '\\');
	}
}


static bool Is_Same_Path(std::string const & left, std::string const & right)
{
	return(_stricmp(left.c_str(), right.c_str()) == 0);
}


static bool Is_Registered(std::string const & path)
{
	for (int index = 0; ; index++) {
		char const * registered = CDFileClass::Search_Path(index);
		if (registered == NULL) {
			return(false);
		}

		if (Is_Same_Path(registered, path)) {
			return(true);
		}
	}
}


static std::string Data_Home(void)
{
	return(DataDirectory);
}


/*
 * What went wrong with the directories, kept for whoever is in a position to tell the
 * player. Reporting it is not this module's business, since it has no window to report in.
 */
static std::string DirectoryError;


static void Report_Directory_Error(char const * what, std::string const & path)
{
	char message[MAX_PATH + 128];

	sprintf(message, "The %s directory cannot be used:\n\n%s", what, path.c_str());
	DirectoryError = message;

	DebugString("[GameDirs] %s directory unusable: %s.\n", what, path.c_str());
	printf("The %s directory cannot be used: %s\n", what, path.c_str());
}


char const * Game_Directory_Error(void)
{
	return(DirectoryError.c_str());
}


static bool Is_Directory(std::string const & path)
{
	DWORD attributes = GetFileAttributes(path.c_str());

	return(attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_DIRECTORY) != 0);
}


void Set_Data_Directory(char const * path)
{
	DataDirectory = Terminate_Path(Trim_Path(path != NULL ? path : ""));
}


void Set_User_Directory(char const * path)
{
	UserDirectory = Terminate_Path(Trim_Path(path != NULL ? path : ""));

	// The file layer places and finds the player's own files; this is the only thing that
	// tells it where they go.
	CDFileClass::Set_User_Path(UserDirectory.c_str());
}


/// <summary>
/// Splits a configured folder list into the folders it names.
/// Folders are separated by commas, since a semicolon opens a comment in the file the list
/// is written in. They are returned in the order written, with the whitespace around them
/// dropped and a trailing separator supplied, and a folder named twice is kept once.
/// </summary>
/// <param name="list">The comma separated list of folders.</param>
/// <returns>The folders named, in the order they were written.</returns>
std::vector<std::string> Parse_Search_Folders(char const * list)
{
	std::vector<std::string> folders;

	if (list == NULL) {
		return(folders);
	}

	std::string const text = list;
	std::string::size_type start = 0;

	while (start <= text.length()) {
		std::string::size_type end = text.find(',', start);
		if (end == std::string::npos) {
			end = text.length();
		}

		/*
		 * Comparing the folders only once they are in the form they will be searched in
		 * keeps the same folder written two ways from being searched twice.
		 */
		std::string const folder = Terminate_Path(Trim_Path(text.substr(start, end - start)));

		/*
		 * The game's own directory is examined before any of these, so naming it adds
		 * nothing. Naming only it is how a deployment asks for no other folder, an entry
		 * with nothing after the equals sign being one an INI file cannot carry.
		 */
		if (folder == ".\\" || folder == "./") {
			if (end == text.length()) {
				break;
			}
			start = end + 1;
			continue;
		}

		if (!folder.empty()) {
			bool present = false;
			for (std::string const & existing : folders) {
				if (Is_Same_Path(existing, folder)) {
					present = true;
					break;
				}
			}

			if (!present) {
				folders.push_back(folder);
			}
		}

		if (end == text.length()) {
			break;
		}
		start = end + 1;
	}

	return(folders);
}


/// <summary>
/// Makes the directories the command line named usable.
/// The user directory is created when it is not there yet, because it is the game's own to
/// write. A named data directory must already exist, a missing one being reported here
/// rather than as the missing files it would become later.
/// </summary>
/// <returns>bool; Can the game run with the directories it was given?</returns>
bool Apply_Game_Directories(void)
{
	if (!UserDirectory.empty()) {
		if (!Is_Directory(UserDirectory) && !CreateDirectory(UserDirectory.c_str(), NULL)) {
			Report_Directory_Error("user", UserDirectory);
			return(false);
		}

		DebugString("[GameDirs] User directory is %s.\n", UserDirectory.c_str());
	}

	if (!DataDirectory.empty()) {
		if (!Is_Directory(DataDirectory)) {
			Report_Directory_Error("data", DataDirectory);
			return(false);
		}

		CDFileClass::Add_Search_Drive(DataDirectory.c_str());
		DebugString("[GameDirs] Data directory is %s.\n", DataDirectory.c_str());
	}

	return(true);
}


/// <summary>
/// Reads the deployment's configuration and installs the folders it searches.
/// The file is read from the disk rather than through the game's file system, so a
/// deployment cannot hide the description of its own layout inside an archive.
/// </summary>
void Init_Search_Folders(void)
{
	std::string const home = Data_Home();
	std::string list = DefaultSearchFolders;
	DeploymentProjectName.clear();
	DeploymentProjectVersion.clear();
	ConfiguredSavedGamesFolder.clear();
	DeploymentMoviesDirectory.clear();
	DeploymentUpdaterFeedUrl.clear();
	DeploymentUpdaterChannel.clear();
	DeploymentUpdaterDismissedVersion.clear();
	DeploymentUpdaterHasAutoCheck = false;
	DeploymentUpdaterAutoCheck = true;

	for (char const * probe : ConfigProbes) {
		std::string const name = home + probe + ConfigName;
		RawFileClass file(name.c_str());

		if (!file.Is_Available()) {
			continue;
		}

		INIClass ini;
		ini.Load(file);

		if (ini.Is_Present("Paths", "SearchPaths")) {
			list = ini.Get_String("Paths", "SearchPaths");
		}
		if (ini.Is_Present("Paths", "SavedGamesDirectory") || ini.Is_Present("Paths", "SavedGamesFolder")) {
			char const * key = ini.Is_Present("Paths", "SavedGamesDirectory") ? "SavedGamesDirectory" : "SavedGamesFolder";
			std::string const raw_save_dir = ini.Get_String("Paths", key);
			std::string const sanitized = SaveDirConfig::Sanitize_Relative_Folder(raw_save_dir.c_str());
			if (!sanitized.empty()) {
				ConfiguredSavedGamesFolder = sanitized;
			} else {
				DebugString("[GameDirs] Ignoring invalid %s value: %s.\n", key, raw_save_dir.c_str());
			}
		}
		if (ini.Is_Present("Directories", "Movies")) {
			DeploymentMoviesDirectory = Trim_Path(ini.Get_String("Directories", "Movies"));
		}
		if (ini.Is_Present("Deployment", "ProjectName")) {
			DeploymentProjectName = DeployBrand::Sanitize_Field(
				ini.Get_String("Deployment", "ProjectName").c_str(),
				DeployBrand::MAX_NAME_LEN);
		}
		if (ini.Is_Present("Deployment", "ProjectVersion")) {
			DeploymentProjectVersion = DeployBrand::Sanitize_Field(
				ini.Get_String("Deployment", "ProjectVersion").c_str(),
				DeployBrand::MAX_VERSION_LEN);
		}
		auto read_updater_key = [&](char const * key, char const * & sec) -> bool {
			if (ini.Is_Present("Updater", key)) {
				sec = "Updater";
				return(true);
			}
			if (ini.Is_Present("Update", key)) {
				sec = "Update";
				return(true);
			}
			return(false);
		};
		char const * updater_section = nullptr;
		if (read_updater_key("UpdateFeedURL", updater_section)) {
			DeploymentUpdaterFeedUrl = ini.Get_String(updater_section, "UpdateFeedURL");
		}
		if (read_updater_key("UpdateChannel", updater_section)) {
			DeploymentUpdaterChannel = ini.Get_String(updater_section, "UpdateChannel");
		}
		if (read_updater_key("DismissedUpdateVersion", updater_section)) {
			DeploymentUpdaterDismissedVersion = ini.Get_String(updater_section, "DismissedUpdateVersion");
		}
		if (read_updater_key("AutoCheckUpdates", updater_section)) {
			DeploymentUpdaterHasAutoCheck = true;
			DeploymentUpdaterAutoCheck = ini.Get_Bool(updater_section, "AutoCheckUpdates", true);
		}
		std::string const brand = DeployBrand::Format_Diagnostic_Label(DeploymentProjectName, DeploymentProjectVersion);
		if (!brand.empty()) {
			DebugString("[GameDirs] Deployment: %s.\n", brand.c_str());
		}

		DebugString("[GameDirs] Read %s.\n", name.c_str());
		break;
	}

	for (std::string const & folder : Parse_Search_Folders(list.c_str())) {
		std::string const path = home + folder;

		if (!Is_Registered(path)) {
			CDFileClass::Add_Search_Drive(path.c_str());
			DebugString("[GameDirs] Searching %s.\n", path.c_str());
		}
	}
}


std::string User_File_Write_Name(char const * filename)
{
	if (UserDirectory.empty()) {
		return(filename);
	}

	return(UserDirectory + filename);
}


std::string const & Deployment_Project_Name(void)
{
	return(DeploymentProjectName);
}


std::string const & Deployment_Project_Version(void)
{
	return(DeploymentProjectVersion);
}


std::string const & Deployment_Saved_Games_Folder(void)
{
	return(ConfiguredSavedGamesFolder);
}


std::string const & Deployment_Movies_Directory(void)
{
	return(DeploymentMoviesDirectory);
}


std::string Deployment_Window_Title(void)
{
	return(DeployBrand::Format_Window_Title(DeploymentProjectName, DeploymentProjectVersion));
}


std::string const & Deployment_Updater_Feed_Url(void)
{
	return(DeploymentUpdaterFeedUrl);
}


std::string const & Deployment_Updater_Channel(void)
{
	return(DeploymentUpdaterChannel);
}


std::string const & Deployment_Updater_Dismissed_Version(void)
{
	return(DeploymentUpdaterDismissedVersion);
}


bool Deployment_Updater_Has_Auto_Check(void)
{
	return(DeploymentUpdaterHasAutoCheck);
}


bool Deployment_Updater_Auto_Check(void)
{
	return(DeploymentUpdaterAutoCheck);
}


std::string Data_Directory_Name(void)
{
	return(DataDirectory);
}


std::string User_Directory_Name(void)
{
	return(UserDirectory);
}


static std::string ProfileRequest;


void Set_Profile_Request(char const * name)
{
	ProfileRequest = name != NULL ? name : "";
}


char const * Profile_Request(void)
{
	return(ProfileRequest.c_str());
}


/// <summary>
/// Names a saved game inside the folder they are kept in. The folder is not one of the
/// searched ones and is created here, so a launcher can browse it before the first save is
/// written.
/// </summary>
/// <returns>The name to open, delete or scan for.</returns>
static void Ensure_Directory_Tree(std::string const & folder)
{
	if (folder.empty()) {
		return;
	}
	std::size_t pos = 0;
	if (folder.size() >= 2 && folder[1] == ':') {
		pos = (folder.size() >= 3 && (folder[2] == '\\' || folder[2] == '/')) ? 3 : 2;
	} else if (folder[0] == '\\' || folder[0] == '/') {
		pos = 1;
	}
	while (pos <= folder.size()) {
		std::size_t next = folder.find_first_of("\\/", pos);
		std::string const partial = (next == std::string::npos) ? folder : folder.substr(0, next);
		if (!partial.empty() && !Is_Directory(partial)) {
			CreateDirectory(partial.c_str(), NULL);
		}
		if (next == std::string::npos) {
			break;
		}
		pos = next + 1;
	}
}


std::string Saved_Game_Name(char const * filename)
{
	std::string const folder = SaveDirConfig::Build_Save_Directory(
		UserDirectory,
		Profile_Saves_Folder(),
		!Profiles.Name().empty(),
		ConfiguredSavedGamesFolder);
	Ensure_Directory_Tree(folder);
	return(folder + '\\' + filename);
}


static void Scan_Folder(char const * prefix, char const * pattern, std::vector<std::string> & names)
{
	std::string const search = std::string(prefix) + pattern;

	WIN32_FIND_DATA block;
	HANDLE handle = FindFirstFile(search.c_str(), &block);
	if (handle == INVALID_HANDLE_VALUE) {
		return;
	}

	do {
		if ((block.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_HIDDEN|FILE_ATTRIBUTE_SYSTEM|FILE_ATTRIBUTE_TEMPORARY)) != 0) {
			continue;
		}

		bool present = false;
		for (std::string const & existing : names) {
			if (Is_Same_Path(existing, block.cFileName)) {
				present = true;
				break;
			}
		}

		if (!present) {
			names.push_back(block.cFileName);
		}
	} while (FindNextFile(handle, &block));

	FindClose(handle);
}


/// <summary>
/// Finds the files matching a pattern in every directory the game reads from.
/// A name held by more than one directory is reported once, and opening that name afterwards
/// lands on the same file this scan saw, because both walk the directories in the same order.
/// The names come back sorted, so the order does not depend on the file system.
/// </summary>
/// <param name="pattern">The wildcard pattern to match, with no directory attached.</param>
/// <returns>The matching file names, without the directory they were found in.</returns>
std::vector<std::string> Search_Files(char const * pattern)
{
	std::vector<std::string> names;

	/*
	 * Asked of the file layer rather than kept here, so that a scan and an open are reading
	 * the very same directory.
	 */
	char const * user = CDFileClass::User_Path();
	if (user != NULL) {
		Scan_Folder(user, pattern, names);
	}

	Scan_Folder("", pattern, names);

	for (int index = 0; ; index++) {
		char const * path = CDFileClass::Search_Path(index);
		if (path == NULL) {
			break;
		}

		Scan_Folder(path, pattern, names);
	}

	std::sort(names.begin(), names.end(), [](std::string const & left, std::string const & right) {
		return(_stricmp(left.c_str(), right.c_str()) < 0);
	});

	return(names);
}
