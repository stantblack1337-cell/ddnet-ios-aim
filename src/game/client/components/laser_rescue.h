#ifndef GAME_CLIENT_COMPONENTS_LASER_RESCUE_H
#define GAME_CLIENT_COMPONENTS_LASER_RESCUE_H
#include <base/vmath.h>

#include <generated/protocol.h>

#include <array>
class CGameWorld;
namespace LaserRescue
{
	constexpr int MaxTicks = 48, MaxEntities = 192, Rays = 96, Candidates = 12;
	struct CForecast
	{
		bool m_Valid = false, m_FinalFrozen = false;
		int m_FirstFreeze = -1, m_FrozenTicks = 0, m_SelfHit = -1;
		std::array<vec2, MaxTicks + 1> m_Path{};
	};
	struct CPlan
	{
		bool m_Found = false, m_Shoot = false, m_SwitchFirst = false, m_Jump = false;
		vec2 m_Aim{};
		int m_HitTick = -1, m_ExitDirection = 0, m_Gain = 0;
		CForecast m_Baseline{}, m_Outcome{};
	};
	CForecast Forecast(CGameWorld &Source, int Local, CNetObj_PlayerInput Input, int Ticks, vec2 Aim, bool Shoot, int FireDelay, bool Jump, int ExitDirection);
	CPlan Find(CGameWorld &Source, int Local, CNetObj_PlayerInput Input, int Ticks, bool AllowJump);
}
#endif
