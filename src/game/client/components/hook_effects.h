#ifndef GAME_CLIENT_COMPONENTS_HOOK_EFFECTS_H
#define GAME_CLIENT_COMPONENTS_HOOK_EFFECTS_H

#include <base/color.h>
#include <base/vmath.h>
#include <algorithm>
#include <cmath>

class IGraphics;
namespace HookEffects
{
constexpr int MaxPulses = 12;
constexpr int RingSegments = 32;
constexpr int CurveSegments = 96;
inline vec2 StrandPoint(vec2 From, vec2 To, float T, float Time, int Style, float Width, float Speed, int Strand)
{
	const vec2 Delta = To - From;
	const float Distance = length(Delta);
	if(!std::isfinite(Distance) || !std::isfinite(Time) || Distance < 0.01f) return From;
	T = std::clamp(T, 0.0f, 1.0f);
	const vec2 Normal(-Delta.y / Distance, Delta.x / Distance);
	const float Envelope = std::sin(T * pi);
	const float Phase = Time * Speed * 0.035f;
	const float Offset = Strand * pi;
	const float Frequency = Style == 3 ? 2.0f : Style == 7 ? 12.0f : Style == 6 ? 8.0f : 6.0f;
	float Wave = std::sin(T * Frequency * pi - Phase + Offset);
	if(Style == 1) Wave = Wave * 0.65f + std::sin(T * 9.0f * pi + Phase * 0.6f) * 0.25f;
	if(Style == 4) Wave = std::sin(T * 3.0f * pi + Phase * 0.5f + Offset) * (0.5f + 0.5f * std::cos(T * 9.0f * pi - Phase));
	if(Style == 3) Wave *= T;
	if(Style == 5) Wave *= 0.5f + 0.5f * std::sin(Phase * 0.6f);
	if(Style == 6) Wave *= std::sin(T * pi);
	if(Style == 8) Wave *= (1.0f - T) * std::cos(Phase * 0.5f);

	if(Style == 9)
		Wave = std::sin(T * 18.0f * pi - Phase * 1.8f + Offset) * 0.6f;
	if(Style == 10)
		Wave = std::sin(T * 4.0f * pi + Phase + Offset) * std::cos(T * 11.0f * pi - Phase * 0.4f);
	if(Style == 11)
		Wave = std::sin(T * 10.0f * pi - Phase + Offset) * (0.25f + 0.75f * T);
	if(Style == 12)
		Wave = (std::sin(T * 2.0f * pi + Phase + Offset) + std::sin(T * 7.0f * pi - Phase * 0.7f)) * 0.45f;
	return From + Delta * T + Normal * (Envelope * Wave * (3.0f + std::clamp(Width, 1.0f, 10.0f) * 1.6f));
}
// Coordinates are bounded to the effect volume before perspective division.
inline vec2 ImpactProjection(vec2 Center, vec3 Point, float Radius, float Progress)
{
 if(!std::isfinite(Point.x) || !std::isfinite(Point.y) || !std::isfinite(Point.z) || !std::isfinite(Radius) || !std::isfinite(Progress)) return Center;
 const float Scale = std::clamp(Radius, 8.0f, 64.0f) * (0.18f + 0.95f * std::sqrt(std::clamp(Progress, 0.0f, 1.0f))) / (1.0f + std::clamp(Point.z, -1.0f, 1.0f) * 0.28f);
 return Center + vec2(std::clamp(Point.x, -1.5f, 1.5f), std::clamp(Point.y, -1.5f, 1.5f)) * Scale;
}
struct CWallImpact
{
	bool m_Initialized = false;
	bool m_Attached = false;
	int m_LastTick = -1;
	int m_LastHookTick = -1;
	float m_Start = -100.0f;
	vec2 m_Pos{};
	void Observe(bool Active, bool Wall, int Tick, vec2 Pos, float Time, int HookTick = -1)
	{
		if(!Active || Tick < m_LastTick) { *this = {}; return; }
		if(!m_Initialized)
			m_Pos = Pos;
		if(m_Initialized && Wall && (!m_Attached || (HookTick >= 0 && m_LastHookTick >= 0 && HookTick < m_LastHookTick) || distance(Pos, m_Pos) > 8.0f))
		{
			m_Start = Time;
			m_Pos = Pos;
		}
		m_Initialized = true;
		m_Attached = Wall;
		m_LastTick = Tick;
		m_LastHookTick = HookTick;
	}
};
void RenderImpact(IGraphics *pGraphics, vec2 Pos, ColorRGBA Color, float Age, int Style, float Size, float Duration, int Mode = 0);
ColorRGBA ChainColor(ColorRGBA Base, float Time, int Style, float Speed);
void Render(IGraphics *pGraphics, vec2 From, vec2 To, ColorRGBA Color, float Time, int Style, float Width, float Speed);
}
#endif
