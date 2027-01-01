#ifndef GAME_CLIENT_COMPONENTS_PAIR_FLIGHT_H
#define GAME_CLIENT_COMPONENTS_PAIR_FLIGHT_H
#include "companion.h"
#include "duel_arena.h"

#include <array>
namespace PairFlight
{
	constexpr int MaxTicks = 32, MaxCandidates = 96, CommitTicks = 8;
	struct CPlan
	{
		bool m_Valid = false;
		std::array<CNetObj_PlayerInput, 2> m_Inputs{};
		std::array<std::array<CNetObj_PlayerInput, 2>, MaxTicks> m_Sequence{};
		std::array<std::array<vec2, 2>, MaxTicks> m_Positions{};
		std::array<std::array<bool, 2>, MaxTicks> m_Frozen{};
		int m_Unsafe = 0;
		float m_Score = -1e30f;
	};
	vec2 Waypoint(CGameWorld &World, const Duel::CArena &Arena, Duel::CArena::CRoute &Route, std::array<int, 2> Players, vec2 Goal);
	CPlan Find(CGameWorld &Source, std::array<int, 2> Players, std::array<CNetObj_PlayerInput, 2> Previous, vec2 Goal, const Companion::CSettings &Settings);
}
#endif
