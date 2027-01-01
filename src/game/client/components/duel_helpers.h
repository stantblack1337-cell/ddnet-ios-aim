#ifndef GAME_CLIENT_COMPONENTS_DUEL_HELPERS_H
#define GAME_CLIENT_COMPONENTS_DUEL_HELPERS_H
#include <base/vmath.h>

#include <algorithm>
#include <cmath>
namespace Duel
{
	constexpr int MaxEntities = 192;
	constexpr int MaxTicks = 20;
	constexpr int MaxCandidates = 12;
	constexpr float HazardSearch = 192.0f;
	constexpr float StandOff = 48.0f;
	constexpr float FrozenStandOff = 84.0f;
	constexpr int TrapGridRadius = 6;
	constexpr float TileSize = 32.0f;
	constexpr float SafetyPadding = 8.0f;
	constexpr float StrikeRange = 63.0f;
	constexpr float HookMinDistance = 48.0f;
	constexpr float FrozenReward = 1200.0f;
	constexpr float HazardDistanceWeight = 0.4f;
	constexpr float VelocityWeight = 0.25f;
	constexpr float TargetLockBias = 0.8f;
	constexpr float JumpCost = 5.0f;
	constexpr float HookCost = 1.0f;
	constexpr float SteeringCost = 1.0f;
	struct COutcome
	{
		int m_SafeTicks = -1;
		float m_Value = -1e20f;
	};
	inline bool Better(COutcome Candidate, COutcome Best)
	{
		return Candidate.m_SafeTicks > Best.m_SafeTicks || (Candidate.m_SafeTicks == Best.m_SafeTicks && Candidate.m_Value > Best.m_Value);
	}
	inline bool MayStrike(bool Frozen, bool HasHazard, vec2 Origin, vec2 Enemy, vec2 Hazard)
	{
		if(Frozen)
			return false;
		return !HasHazard || dot(Enemy - Origin, Hazard - Enemy) > 0.0f;
	}
	inline bool MayPull(bool Frozen, bool HasHazard, vec2 Origin, vec2 Enemy, vec2 Hazard)
	{
		if(!Frozen)
			return true;
		// A hook from the safe side would rescue a frozen opponent.
		return HasHazard && dot(Origin - Enemy, Hazard - Enemy) > 32.0f;
	}
	inline vec2 Stance(vec2 Origin, vec2 Enemy, bool HasHazard, vec2 Hazard, float Spacing = StandOff)
	{
		vec2 Delta = HasHazard ? Enemy - Hazard : Origin - Enemy;
		if(length(Delta) < 0.01f)
			Delta = vec2(Origin.x < Enemy.x ? -1.0f : 1.0f, 0);
		return Enemy + normalize(Delta) * Spacing;
	}
}
#endif
