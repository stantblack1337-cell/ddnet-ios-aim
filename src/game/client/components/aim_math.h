#ifndef GAME_CLIENT_COMPONENTS_AIM_MATH_H
#define GAME_CLIENT_COMPONENTS_AIM_MATH_H

#include <base/vmath.h>
#include <cmath>

namespace Aim
{
constexpr float PI = 3.14159265358979323846f;
constexpr float MinDistance = 0.001f;
constexpr float MuzzleOffset = 21.0f;
constexpr int FlightSteps = 256;
constexpr int RootSteps = 20;
constexpr int PathSteps = 32;
constexpr int ConeSteps = 48;

inline float AngularDistance(vec2 A, vec2 B)
{
	return std::abs(std::atan2(A.x * B.y - A.y * B.x, dot(A, B)));
}

inline bool InFov(vec2 Reference, vec2 Candidate, float Degrees)
{
	if(!std::isfinite(Degrees) || Degrees <= 0.0f || !std::isfinite(length(Candidate)))
		return false;
	if(Degrees >= 360.0f || length(Candidate) < MinDistance)
		return true;
	if(length(Reference) < MinDistance)
		Reference = vec2(1.0f, 0.0f);
	return AngularDistance(Reference, Candidate) <= Degrees * PI / 360.0f;
}

// Solve |target(t) - gravity(t)| = muzzle offset + speed*t.
// The first sign change selects the faster, lower ballistic arc.
inline bool Intercept(vec2 Delta, vec2 Velocity, float Speed, float Curvature,
	float Lifetime, float Offset, vec2 &Direction, float &Flight)
{
	if(Speed <= 0.0f || Lifetime <= 0.0f || !std::isfinite(Speed) || !std::isfinite(Lifetime))
		return false;
	auto Required = [&](float Time) {
		return Delta + Velocity * Time - vec2(0.0f, Curvature / 10000.0f * Speed * Speed * Time * Time);
	};
	auto Error = [&](float Time) { return length(Required(Time)) - Offset - Speed * Time; };
	float Low = 0.0f;
	if(Error(Low) <= MinDistance)
		return false;
	for(int Step = 1; Step <= FlightSteps; ++Step)
	{
		float High = Lifetime * static_cast<float>(Step) / FlightSteps;
		if(Error(High) <= 0.0f)
		{
			for(int Iteration = 0; Iteration < RootSteps; ++Iteration)
			{
				const float Mid = (Low + High) * 0.5f;
				if(Error(Mid) > 0.0f)
					Low = Mid;
				else
					High = Mid;
			}
			Flight = (Low + High) * 0.5f;
			const vec2 RequiredVector = Required(Flight);
			const float Magnitude = length(RequiredVector);
			if(!std::isfinite(Magnitude) || Magnitude < MinDistance)
				return false;
			Direction = RequiredVector / Magnitude;
			return true;
		}
		Low = High;
	}
	return false;
}
}
#endif
