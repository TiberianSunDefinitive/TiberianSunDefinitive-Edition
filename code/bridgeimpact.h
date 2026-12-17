#pragma once

namespace BridgeImpact {

constexpr int Damage(bool infantry, int health, int strength)
{
	return infantry ? health : strength - strength / 4;
}


constexpr int Delay_Tenths(bool steel, int distance)
{
	return distance * (steel ? 6 : 20);
}


constexpr int Landing_Frame(int drop, bool steel, int distance)
{
	return drop + (Delay_Tenths(steel, distance) + 9) / 10;
}


constexpr bool Same_Blast_Group(int x, int y, int other_x, int other_y)
{
	return x / 3 == other_x / 3 && y / 3 == other_y / 3;
}


constexpr bool Share_Splash(int count, int distance, int cell_width, float delay_difference)
{
	return count > 0 && count < 3 && distance <= (count + 1) * cell_width / 2 && delay_difference <= 4.0f;
}

}
