char const * const CategoryKeys[ACH_CAT_COUNT] = {
	"CampaignGDI", "CampaignNod", "Firestorm", "Skirmish", "GameModes",
	"WorldDomination", "Multiplayer", "CombatEconomy", "ExplorationEggs", "Mastery"
};
char const * const CategoryNames[ACH_CAT_COUNT] = {
	"CAMPAIGN: GDI", "CAMPAIGN: NOD", "FIRESTORM", "SKIRMISH", "GAME MODES",
	"WORLD DOMINATION", "MULTIPLAYER", "COMBAT & ECONOMY", "EXPLORATION", "MASTERY"
};
char const * const CategoryShort[ACH_CAT_COUNT] = {
	"GDI", "NOD", "FIRESTORM", "SKIRMISH", "GAME MODES",
	"WORLD TOUR", "MULTIPLAYER", "COMBAT", "EXPLORATION", "MASTERY"
};
char const * const TierKeys[ACH_TIER_COUNT] = {"Bronze", "Silver", "Gold", "Single"};


std::string Trim(std::string text)
{
	size_t first = text.find_first_not_of(" \t\r\n");
	if (first == std::string::npos) return(std::string());
	size_t last = text.find_last_not_of(" \t\r\n");
	return(text.substr(first, last - first + 1));
}


std::string Upper(std::string text)
{
	for (char & c : text) c = (char)toupper((unsigned char)c);
	return(text);
}


std::vector<std::string> Split(std::string const & text)
{
	std::vector<std::string> parts;
	size_t start = 0;
	while (start <= text.size()) {
		size_t end = text.find(',', start);
		if (end == std::string::npos) end = text.size();
		parts.push_back(Trim(text.substr(start, end - start)));
		start = end + 1;
	}
	return(parts);
}


bool Is_Yes(std::string const & text)
{
	return(_stricmp(text.c_str(), "yes") == 0 || _stricmp(text.c_str(), "true") == 0 || text == "1");
}


int Parse_Key(char const * const * keys, int count, std::string const & text, int fallback)
{
	for (int index = 0; index < count; index++) {
		if (_stricmp(keys[index], text.c_str()) == 0) return(index);
	}
	return(fallback);
}


int Parse_Int(std::string const & text, int fallback)
{
	char const * start = text.c_str();
	char * end = nullptr;
	long value = strtol(start, &end, 10);
	if (end == start) return(fallback);
	return((int)std::clamp(value, -2000000000L, 2000000000L));
}


bool Is_Date(std::string const & text)
{
	if (text.size() < 10 || text.size() > 24) return(false);
	for (char c : text) {
		if ((unsigned char)c < 0x20 || (unsigned char)c > 0x7E) return(false);
	}
	return(true);
}


void Load_Catalog(void)
{
	Catalog.clear();
	CatalogVersion = CATALOG_VERSION_DEFAULT;

	CCFileClass file("ACHIEVEMENTS.INI");
	if (!file.Is_Available()) {
		DebugString("Achievements: ACHIEVEMENTS.INI not found\n");
		return;
	}
	INIClass ini;
	ini.Load(file);
	file.Close();

	CatalogVersion = std::max(1, ini.Get_Int("Catalog", "Version", CATALOG_VERSION_DEFAULT));

	int const listed = ini.Entry_Count("Achievements");
	for (int row = 0; row < listed && row < 1000; row++) {
		char const * key = ini.Get_Entry("Achievements", row);
		if (key == nullptr) continue;
		std::string id = Trim(ini.Get_String("Achievements", key));
		if (id.empty() || !ini.Section_Present(id.c_str())) {
			DebugString("Achievements: %s is listed but has no section\n", id.c_str());
			continue;
		}
		bool duplicate = false;
		for (AchievementDefType const & seen : Catalog) {
			if (_stricmp(seen.Id.c_str(), id.c_str()) == 0) duplicate = true;
		}
		if (duplicate) continue;

		AchievementDefType def;
		def.Id = id;
		def.Name = Trim(ini.Get_String(id.c_str(), "Name"));
		def.Description = Trim(ini.Get_String(id.c_str(), "Description"));
		if (def.Name.empty()) {
			DebugString("Achievements: %s has no Name\n", id.c_str());
			continue;
		}
		int category = Parse_Key(CategoryKeys, ACH_CAT_COUNT, ini.Get_String(id.c_str(), "Category"), -1);
		if (category < 0) {
			DebugString("Achievements: %s has an unknown Category\n", id.c_str());
			continue;
		}
		def.Category = category;
		def.Tier = Parse_Key(TierKeys, ACH_TIER_COUNT, ini.Get_String(id.c_str(), "Tier"), ACH_TIER_BRONZE);
		def.Order = ini.Get_Int(id.c_str(), "Order", row + 1);
		def.Hidden = Is_Yes(ini.Get_String(id.c_str(), "Hidden"));
		def.Counter = _stricmp(ini.Get_String(id.c_str(), "Type").c_str(), "Counter") == 0;
		def.Goal = def.Counter ? std::clamp(ini.Get_Int(id.c_str(), "Goal", 1), 1, 100000000) : 1;
		def.Event = Trim(ini.Get_String(id.c_str(), "Event"));
		def.Glyph = Upper(Trim(ini.Get_String(id.c_str(), "Glyph")));
		def.Group = Trim(ini.Get_String(id.c_str(), "Group"));
		def.Retroactive = Is_Yes(ini.Get_String(id.c_str(), "Retroactive"));

		int const entries = ini.Entry_Count(id.c_str());
		for (int entry = 0; entry < entries && entry < 200; entry++) {
			char const * name = ini.Get_Entry(id.c_str(), entry);
			if (name != nullptr && _strnicmp(name, "Condition.", 10) == 0) {
				def.Conditions.push_back({name + 10, Trim(ini.Get_String(id.c_str(), name))});
			}
		}
		Catalog.push_back(def);
	}

	std::stable_sort(Catalog.begin(), Catalog.end(), [](AchievementDefType const & a, AchievementDefType const & b) {
		return(a.Category != b.Category ? a.Category < b.Category : a.Order < b.Order);
	});
	DebugString("Achievements: %d entries read from ACHIEVEMENTS.INI\n", (int)Catalog.size());
}


void Reset_State(void)
{
	State.assign(Catalog.size(), AchievementProgressType());
	Sets.assign(Catalog.size(), std::vector<std::string>());
}


void Load_State(void)
{
	Reset_State();
	INIClass ini;
	if (!Profiles.Load_Achievements(ini)) {
		return;
	}

	for (int index = 0; index < (int)Catalog.size(); index++) {
		AchievementDefType const & def = Catalog[index];
		AchievementProgressType & progress = State[index];

		if (ini.Is_Present("Progress", def.Id.c_str())) {
			std::vector<std::string> fields = Split(ini.Get_String("Progress", def.Id.c_str()));
			progress.Unlocked = fields.size() > 0 && Parse_Int(fields[0], 0) != 0;
			progress.Progress = fields.size() > 1 ? Parse_Int(fields[1], 0) : 0;
			if (fields.size() > 3 && Is_Date(fields[3])) progress.Date = fields[3];
			progress.Retroactive = fields.size() > 4 && fields[4] == "R";

			progress.Progress = std::clamp(progress.Progress, 0, def.Goal);
			if (progress.Progress >= def.Goal) progress.Unlocked = true;
			if (progress.Unlocked) progress.Progress = def.Goal;
		}

		if (ini.Is_Present("Sets", def.Id.c_str())) {
			for (std::string const & item : Split(ini.Get_String("Sets", def.Id.c_str()))) {
				bool legal = !item.empty() && item.size() <= 40;
				for (char c : item) {
					if (!isalnum((unsigned char)c) && c != '_') legal = false;
				}
				std::string name = Upper(item);
				if (legal && (int)Sets[index].size() < SET_MAX
					&& std::find(Sets[index].begin(), Sets[index].end(), name) == Sets[index].end()) {
					Sets[index].push_back(name);
				}
			}
		}
	}
}


