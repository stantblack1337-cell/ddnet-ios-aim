#ifndef GAME_CLIENT_COMPONENTS_COSMETIC_MATH_H
#define GAME_CLIENT_COMPONENTS_COSMETIC_MATH_H
#include <base/vmath.h>

#include <algorithm>
#include <array>
#include <cmath>

namespace Cosmetics
{
	inline float FollowFactor(float Dt, int Milliseconds)
	{
		return Milliseconds <= 0 ? 1.0f : 1.0f - std::exp(-std::clamp(Dt, 0.0f, 0.1f) * 1000.0f / Milliseconds);
	}
	class CCursor
	{
		vec2 m_Pos{};
		bool m_Valid = false;

	public:
		void Reset() { m_Valid = false; }
		vec2 Update(vec2 Target, float Dt, int Milliseconds)
		{
			if(!m_Valid || Dt > 0.25f || distance(Target, m_Pos) > 800.0f)
				m_Pos = Target;
			else
				m_Pos = mix(m_Pos, Target, FollowFactor(Dt, Milliseconds));
			m_Valid = true;
			return m_Pos;
		}
	};
	class CTrail
	{
	public:
		struct CPoint
		{
			vec2 m_Pos;
			float m_Time;
		};
		static constexpr int Capacity = 128;
		std::array<CPoint, Capacity> m_aPoints{};
		int m_Count = 0;
		void Reset() { m_Count = 0; }
		void Update(vec2 Pos, float Time, float Lifetime)
		{
			if(m_Count && (Time < m_aPoints[m_Count - 1].m_Time || distance(Pos, m_aPoints[m_Count - 1].m_Pos) > 160.0f))
				Reset();
			int Remove = 0;
			while(Remove < m_Count && Time - m_aPoints[Remove].m_Time > Lifetime)
				++Remove;
			if(Remove)
			{
				std::move(m_aPoints.begin() + Remove, m_aPoints.begin() + m_Count, m_aPoints.begin());
				m_Count -= Remove;
			}
			if(m_Count && (Time - m_aPoints[m_Count - 1].m_Time < 0.015f || distance(Pos, m_aPoints[m_Count - 1].m_Pos) < 2.0f))
				return;
			if(m_Count == Capacity)
			{
				std::move(m_aPoints.begin() + 1, m_aPoints.end(), m_aPoints.begin());
				--m_Count;
			}
			m_aPoints[m_Count++] = {Pos, Time};
		}
	};
}
#endif
