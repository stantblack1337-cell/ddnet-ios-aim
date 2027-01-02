#ifndef GAME_CLIENT_COMPONENTS_DUEL_AGENT_H
#define GAME_CLIENT_COMPONENTS_DUEL_AGENT_H
#include "duel_arena.h"
#include "duel_simulation.h"
#include "freeze_transit.h"

#include <array>
namespace Duel
{
	struct CAgentSettings
	{
		int m_Range = 4000;
		int m_FireBase = -1;
		bool m_Jump = true, m_Hook = true, m_Transit = true, m_Roam = true, m_Technique = true, m_Transfer = true;
		unsigned m_Seed = 1;
	};
	class CAgent
	{
		CNetObj_PlayerInput m_Input{};
		CSequence m_Sequence;
		int m_Player = -1, m_LastTick = -1, m_PlanTick = -1, m_Target = -2;
		vec2 m_Goal{}, m_Previous{};
		bool m_HasPatrol = false, m_Wall = false;
		unsigned m_Serial = 0;
		int m_PatrolStart = -1, m_PatrolScan = -1, m_Stuck = 0, m_RecentCount = 0, m_RecentNext = 0;
		std::array<int, 8> m_Recent{};
		FreezeTransit::CSoloPlan m_Transit;
		int m_TransitTick = -1, m_TransitScan = -1;

	public:
		void Reset() { *this = CAgent(); }
		int Target() const { return m_Target; }
		CNetObj_PlayerInput Think(CGameWorld &World, int Local, const std::array<int, 6> &Owned, const CArena &Arena, const CAgentSettings &Settings);
	};
}
#endif
