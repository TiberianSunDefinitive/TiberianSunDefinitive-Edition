std::string AchievementDefType::Condition(char const * key) const
{
	for (auto const & condition : Conditions) {
		if (_stricmp(condition.first.c_str(), key) == 0) return(condition.second);
	}
	return(std::string());
}


AchievementDefType const * Achievements_Def(int index)
{
	return(index >= 0 && index < (int)Catalog.size() ? &Catalog[index] : nullptr);
}


AchievementProgressType Achievements_Progress(int index)
{
	if (index >= 0 && index < (int)State.size() && ProfileLoaded) return(State[index]);
	return(AchievementProgressType());
}


int Achievements_Unlocked_Count(void)
{
	int count = 0;
	if (ProfileLoaded) {
		for (AchievementProgressType const & progress : State) {
			if (progress.Unlocked) count++;
		}
	}
	return(count);
}


int Achievements_Category_Count(int category, int * unlocked)
{
	int total = 0;
	int done = 0;
	for (int index = 0; index < (int)Catalog.size(); index++) {
		if (Catalog[index].Category == category) {
			total++;
			if (ProfileLoaded && State[index].Unlocked) done++;
		}
	}
	if (unlocked != nullptr) *unlocked = done;
	return(total);
}


int Achievements_Tier_Count(int tier, int * unlocked)
{
	int total = 0;
	int done = 0;
	for (int index = 0; index < (int)Catalog.size(); index++) {
		if (Catalog[index].Tier == tier) {
			total++;
			if (ProfileLoaded && State[index].Unlocked) done++;
		}
	}
	if (unlocked != nullptr) *unlocked = done;
	return(total);
}


char const * Achievements_Category_Name(int category)
{
	return(category >= 0 && category < ACH_CAT_COUNT ? CategoryNames[category] : "");
}


char const * Achievements_Category_Short(int category)
{
	return(category >= 0 && category < ACH_CAT_COUNT ? CategoryShort[category] : "");
}


char const * Achievements_Tier_Name(int tier)
{
	static char const * const names[ACH_TIER_COUNT] = {"BRONZE", "SILVER", "GOLD", "SINGLE"};
	return(tier >= 0 && tier < ACH_TIER_COUNT ? names[tier] : "");
}


