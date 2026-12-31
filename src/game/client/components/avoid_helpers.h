#ifndef GAME_CLIENT_COMPONENTS_AVOID_HELPERS_H
#define GAME_CLIENT_COMPONENTS_AVOID_HELPERS_H

#include <algorithm>
#include <cmath>

namespace Assist
{
constexpr int MaxFreezeTicks = 40;
constexpr int MaxAvoidCandidates = 24;
constexpr int MinAvoidGainTicks = 2;
constexpr int MaxCrossedTiles = 32;
constexpr int MaxSimulatedEntities = 256;
constexpr float TileSize = 32.0f;
constexpr float MaxHazardSearch = 512.0f;

inline int FreezeHorizonTicks(int Milliseconds, int TickSpeed)
{
	return std::clamp((std::clamp(Milliseconds, 0, 800) * TickSpeed + 999) / 1000, 2, MaxFreezeTicks);
}

constexpr int RescueRays = 12;
constexpr int MaxRescueCandidates = 6;
inline int BrakeDirection(float Velocity)
{
	if(!std::isfinite(Velocity) || std::abs(Velocity) <= 0.75f) return 0;
	return Velocity > 0.0f ? -1 : 1;
}
inline int DefensiveHorizon(int Configured, bool Pvp, float Speed, bool Hooked, bool NearbyOpponent = false)
{
	return Pvp && (Hooked || NearbyOpponent || Speed > 8.0f) ? std::max(Configured, 600) : Configured;
}

struct CMovementChoice
{
	int m_Direction = 0;
	int m_Jump = 0;
	int m_SafeTicks = 0;
	int m_Cost = 0;
	int m_Hook = 1;
};

inline bool PreferMovement(const CMovementChoice &Candidate, const CMovementChoice &Best, int Horizon)
{
	const bool Safe = Candidate.m_SafeTicks >= Horizon;
	const bool BestSafe = Best.m_SafeTicks >= Horizon;
	if(Safe != BestSafe)
		return Safe;
	if(Safe)
		return Candidate.m_Cost < Best.m_Cost;
	return Candidate.m_SafeTicks > Best.m_SafeTicks || (Candidate.m_SafeTicks == Best.m_SafeTicks && Candidate.m_Cost < Best.m_Cost);
}

inline bool ImprovesMovement(const CMovementChoice &Candidate, int BaselineTicks, int Horizon, int MinGain = MinAvoidGainTicks)
{
	return Candidate.m_SafeTicks >= Horizon || Candidate.m_SafeTicks >= BaselineTicks + MinGain;
}
}
#endif
