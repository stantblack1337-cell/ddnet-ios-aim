#ifndef GAME_CLIENT_COMPONENTS_COMPANION_H
#define GAME_CLIENT_COMPONENTS_COMPANION_H
#include <base/vmath.h>

#include <generated/protocol.h>
class CGameWorld;
namespace Companion
{
	constexpr int MaxTicks = 20, MaxEntities = 192;
	struct CSettings
	{
		int m_Distance = 56, m_Ticks = 16;
		bool m_Hook = true, m_Jump = true, m_Hammer = true, m_Boost = false;
		bool m_TargetMode = false;
		vec2 m_Goal{};
		int m_Reserve = 128;
		bool m_Hover = false;
	};
	struct CPlan
	{
		bool m_Valid = false;
		CNetObj_PlayerInput m_Input{};
		int m_OwnUnsafe = 0, m_LeaderUnsafe = 0;
		float m_Score = 0;
	};
	CPlan Find(CGameWorld &Source, int Helper, int Leader, CNetObj_PlayerInput Previous, const CSettings &Settings);
}
#endif
