#pragma once

class BuildingClass;
class FootClass;
class HouseClass;
class TechnoClass;

/*
**	Announcements for the local player about enemies seen by their sensors and lights, and
**	thin-ice hazards triggered by their own vehicles. Presentation only: these read synced
**	state and never write it, and each kind is rate limited in real time.
*/
namespace AnnounceWatch
{
	// Call once per logic frame: speaks when enemy units enter the range of the player's sensor arrays,
	// and when a Tiberium lifeform comes into view.
	void Sensor_AI(void);

	// A light tower's beam has started following target.
	void Light_Caught(TechnoClass const * tower, TechnoClass const * target);

	// A vehicle cracked or broke through snow ice (local player alerts only).
	void Ice_Cracked(FootClass const * mover);
	void Ice_Broken(FootClass const * mover);
}
