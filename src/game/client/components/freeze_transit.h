#ifndef GAME_CLIENT_COMPONENTS_FREEZE_TRANSIT_H
#define GAME_CLIENT_COMPONENTS_FREEZE_TRANSIT_H
#include "companion.h"

#include <array>
class CGameWorld;
namespace FreezeTransit
{
	constexpr int MaxTicks = 192, MaxEntities = 192;
	struct CPlan
	{
		bool m_Valid = false;
		int m_Count = 0, m_FrozenTicks = 0;
		std::array<std::array<CNetObj_PlayerInput, 2>, MaxTicks> m_Inputs{};
		std::array<std::array<vec2, 2>, MaxTicks> m_Positions{};
		std::array<std::array<bool, 2>, MaxTicks> m_Frozen{};
	};
	struct CSoloPlan
	{
		bool m_Valid = false;
		int m_Count = 0;
		std::array<CNetObj_PlayerInput, MaxTicks> m_Inputs{};
		std::array<vec2, MaxTicks> m_Positions{};
		std::array<bool, MaxTicks> m_Frozen{};
	};
	CSoloPlan FindSolo(CGameWorld &Source, int Player, CNetObj_PlayerInput Previous, vec2 Goal, bool Jump);
	CPlan Find(CGameWorld &Source, std::array<int, 2> Players, std::array<CNetObj_PlayerInput, 2> Previous, vec2 Goal, bool Jump, bool Hammer, bool Hook = true);
}
#endif
