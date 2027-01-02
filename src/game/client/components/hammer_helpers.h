#ifndef GAME_CLIENT_COMPONENTS_HAMMER_HELPERS_H
#define GAME_CLIENT_COMPONENTS_HAMMER_HELPERS_H

#include "aim_math.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace Assist
{
	constexpr float HammerMuzzleScale = 0.75f;
	constexpr float HammerSearchScale = 0.5f;
	constexpr float TargetVectorLength = 1000.0f;
	constexpr int CircleSegments = 64;

	// Server hammer queries a half-tee-radius sphere around its forward muzzle;
	// entity proximity adds the target's full radius to this query.
	inline bool HammerTarget(vec2 Origin, vec2 Target, float Radius, float PhysicalSize, vec2 &Direction)
	{
		const vec2 Delta = Target - Origin;
		const float Distance = length(Delta);
		if(!std::isfinite(Distance) || !std::isfinite(Radius) || Radius <= 0.0f || PhysicalSize <= 0.0f || Distance > Radius)
			return false;
		Direction = Distance > Aim::MinDistance ? Delta / Distance : vec2(1.0f, 0.0f);
		const vec2 Muzzle = Origin + Direction * (PhysicalSize * HammerMuzzleScale);
		return distance(Target, Muzzle) < PhysicalSize * (1.0f + HammerSearchScale);
	}

	class CRareHammerCadence
	{
		int64_t m_Next = 0, m_Last = 0;
		int m_Min = 0, m_Max = 0;
		bool m_Armed = false;
		int Sample(float Noise) const
		{
			if(!std::isfinite(Noise))
				Noise = 0.5f;
			return m_Min + static_cast<int>(std::round(std::clamp(Noise, 0.0f, 1.0f) * (m_Max - m_Min)));
		}

	public:
		void Reset() { m_Armed = false; }
		bool Ready(int64_t Now, int Min, int Max, float Noise)
		{
			Min = std::clamp(Min, 100, 10000);
			Max = std::clamp(Max, 100, 10000);
			if(Min > Max)
				std::swap(Min, Max);
			if(!m_Armed || Min != m_Min || Max != m_Max || Now < m_Last)
			{
				m_Min = Min;
				m_Max = Max;
				m_Armed = true;
				m_Next = Now + Sample(Noise);
			}
			m_Last = Now;
			return Now >= m_Next;
		}
		void Fired(int64_t Now, float Noise)
		{
			if(m_Armed)
				m_Next = Now + Sample(Noise);
		}
		int64_t Next() const { return m_Next; }
	};

	// Compose automatic press/release edges onto the manual modulo counter, without
	// writing artificial button states back into the touch/key event source.
	class CFireComposer
	{
		int m_LastManual = 0;
		int m_Counter = 0;
		bool m_ReleaseAuto = false;

	public:
		void Reset(int Manual)
		{
			m_LastManual = m_Counter = Manual;
			m_ReleaseAuto = false;
		}
		void Rebase(int Manual, int LastOutput, bool Pressed, int Mask)
		{
			m_LastManual = Manual;
			m_Counter = LastOutput & Mask;
			if((m_Counter & 1) != static_cast<int>(Pressed))
				m_Counter = (m_Counter + 1) & Mask;
			m_ReleaseAuto = false;
		}
		void Begin(int Manual, int Mask)
		{
			if(m_ReleaseAuto)
				m_Counter = (m_Counter + 1) & Mask;
			m_ReleaseAuto = false;
			m_Counter = (m_Counter + ((Manual - m_LastManual) & Mask)) & Mask;
			m_LastManual = Manual;
		}
		int Counter() const { return m_Counter; }
		void Pulse(int Mask)
		{
			m_Counter = (m_Counter + ((m_Counter & 1) ? 2 : 1)) & Mask;
			m_ReleaseAuto = (m_LastManual & 1) == 0;
		}
	};
}
#endif
