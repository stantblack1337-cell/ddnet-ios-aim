#ifndef GAME_CLIENT_COMPONENTS_FLIGHT_VIEW_H
#define GAME_CLIENT_COMPONENTS_FLIGHT_VIEW_H
#include <base/vmath.h>

#include <algorithm>
#include <cmath>
namespace PairFlight
{
	class CView
	{
		bool m_Active = false;
		vec2 m_Center{}, m_Target{};

	public:
		void Reset() { m_Active = false; }
		bool Active() const { return m_Active; }
		vec2 Center() const { return m_Center; }
		void Pan(vec2 Delta, float Width, float Height)
		{
			if(!m_Active || !std::isfinite(Delta.x) || !std::isfinite(Delta.y))
				return;
			m_Target.x = std::clamp(m_Target.x + Delta.x, 0.0f, std::max(0.0f, Width - 1));
			m_Target.y = std::clamp(m_Target.y + Delta.y, 0.0f, std::max(0.0f, Height - 1));
		}
		vec2 Update(bool Active, vec2 Normal, float Dt)
		{
			if(!Active)
			{
				Reset();
				return Normal;
			}
			if(!m_Active)
			{
				m_Center = m_Target = Normal;
				m_Active = true;
			}
			const float Alpha = 1 - std::exp(-12 * std::clamp(Dt, 0.0f, 0.1f));
			m_Center += (m_Target - m_Center) * Alpha;
			return m_Center;
		}
	};
}
#endif
