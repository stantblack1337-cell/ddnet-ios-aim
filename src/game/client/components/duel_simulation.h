#ifndef GAME_CLIENT_COMPONENTS_DUEL_SIMULATION_H
#define GAME_CLIENT_COMPONENTS_DUEL_SIMULATION_H
#include "duel_helpers.h"

#include <generated/protocol.h>

#include <span>
class CGameWorld;
class CCharacter;
namespace Duel
{
	bool TerrainAnchor(CGameWorld &World, int Player, vec2 Goal, float Reach, vec2 &Anchor);
	int NearestOpponent(CGameWorld &World, int Player, int OtherLocal, float Range, std::span<const int> Excluded = {});
	bool Hazard(CGameWorld &World, int Index, int Team, bool IncludeDeath = true);
	COutcome Simulate(CGameWorld &Source, int Local, int Enemy, CNetObj_PlayerInput Input, vec2 Goal, bool HasHazard, vec2 Trap, int Ticks, CPattern Pattern, bool Contain, bool Guarding, bool TransferStrike, const std::array<int, MaxThreats> &Threats);
}
#endif
