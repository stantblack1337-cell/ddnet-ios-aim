#ifndef GAME_CLIENT_COMPONENTS_AVOID_HELPERS_H
#define GAME_CLIENT_COMPONENTS_AVOID_HELPERS_H

namespace Assist
{
constexpr int MaxFreezeTicks = 12;
constexpr int MaxAvoidCandidates = 6;
constexpr int MinAvoidGainTicks = 2;
constexpr int MaxCrossedTiles = 32;
constexpr int MaxSimulatedEntities = 256;
constexpr float TileSize = 32.0f;
constexpr float MaxHazardSearch = 512.0f;

struct CMovementChoice
{
	int m_Direction = 0;
	int m_Jump = 0;
	int m_SafeTicks = 0;
	int m_Cost = 0;
};

inline bool PreferMovement(const CMovementChoice &Candidate, const CMovementChoice &Best, int Horizon)
{
	const bool Safe = Candidate.m_SafeTicks >= Horizon;
	const bool BestSafe = Best.m_SafeTicks >= Horizon;
	if(Safe != BestSafe)
		return Safe;
	if(Safe)
		return Candidate.m_Cost < Best.m_Cost;
	return Candidate.m_SafeTicks > Best.m_SafeTicks;
}

inline bool ImprovesMovement(const CMovementChoice &Candidate, int BaselineTicks, int Horizon)
{
	return Candidate.m_SafeTicks >= Horizon || Candidate.m_SafeTicks >= BaselineTicks + MinAvoidGainTicks;
}
}
#endif
