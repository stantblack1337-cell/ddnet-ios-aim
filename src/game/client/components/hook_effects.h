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
	const float Wave = Style == 5 ? std::sin(T * 6.0f * pi - Phase + Strand * pi) :
		std::sin(T * 4.0f * pi - Phase + Strand * pi) * 0.65f + std::sin(T * 9.0f * pi + Phase * 0.6f) * 0.25f;
	return From + Delta * T + Normal * (Envelope * Wave * (3.0f + std::clamp(Width, 1.0f, 10.0f) * 1.6f));
}
ColorRGBA ChainColor(ColorRGBA Base, float Time, int Style, float Speed);
void Render(IGraphics *pGraphics, vec2 From, vec2 To, ColorRGBA Color, float Time, int Style, float Width, float Speed);
}
#endif
