#ifndef GAME_CLIENT_COMPONENTS_PAIR_FLIGHT_H
#define GAME_CLIENT_COMPONENTS_PAIR_FLIGHT_H
#include "companion.h"

#include <array>
namespace PairFlight
{
	constexpr int MaxTicks = 24, MaxCandidates = 96;
	struct CPlan
	{
		bool m_Valid = false;
		std::array<CNetObj_PlayerInput, 2> m_Inputs{};
		int m_Unsafe = 0;
		float m_Score = -1e30f;
	};
	CPlan Find(CGameWorld &Source, std::array<int, 2> Players, std::array<CNetObj_PlayerInput, 2> Previous, vec2 Goal, const Companion::CSettings &Settings);
}
#endif
