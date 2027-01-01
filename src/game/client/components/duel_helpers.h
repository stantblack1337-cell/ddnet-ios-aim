#ifndef GAME_CLIENT_COMPONENTS_DUEL_HELPERS_H
#define GAME_CLIENT_COMPONENTS_DUEL_HELPERS_H
#include "aim_math.h"

#include <base/vmath.h>

#include <algorithm>
#include <array>
#include <cmath>
namespace Duel
{
	constexpr int MaxEntities = 192;
	constexpr int MaxTicks = 20;
	constexpr int TransferTicks = 32;
	struct CPattern
	{
		int m_BrakeAfter, m_TurnAfter, m_ReleaseAfter;
	};
	constexpr std::array<CPattern, 4> Patterns = {CPattern{0, 0, 0}, {3, 0, 0}, {0, 5, 0}, {0, 0, 3}};
	constexpr int SequenceTicks = 6;
	constexpr float SequenceGoalTolerance = 128.0f;
	constexpr float PullSetupSpacing = 96.0f;
	constexpr float PullSetupClearance = 64.0f;
	struct CSequence
	{
		int m_Start = -1, m_Target = -1;
		int m_Direction = 0, m_Jump = 0, m_Hook = 0;
		bool m_Frozen = false, m_Pressure = false, m_Wall = false;
		vec2 m_Goal{};
		CPattern m_Pattern{};
		bool Usable(int Tick, int Target, bool Frozen, bool Pressure, vec2 Goal) const
		{
			return m_Start >= 0 && Tick >= m_Start && Tick - m_Start < SequenceTicks && Target == m_Target &&
			       Frozen == m_Frozen && Pressure == m_Pressure && distance(Goal, m_Goal) <= SequenceGoalTolerance;
		}
		int Direction(int Tick, int BrakeDirection) const
		{
			const int Elapsed = Tick - m_Start;
			if(m_Pattern.m_BrakeAfter && Elapsed >= m_Pattern.m_BrakeAfter)
				return BrakeDirection;
			return m_Pattern.m_TurnAfter && Elapsed >= m_Pattern.m_TurnAfter ? -m_Direction : m_Direction;
		}
		int Hook(int Tick) const { return m_Pattern.m_ReleaseAfter && Tick - m_Start >= m_Pattern.m_ReleaseAfter ? 0 : m_Hook; }
		int Jump(int Tick) const { return Tick == m_Start ? m_Jump : 0; }
		CPattern Remaining(int Tick) const
		{
			const int Elapsed = Tick - m_Start;
			return {m_Pattern.m_BrakeAfter ? std::max(1, m_Pattern.m_BrakeAfter - Elapsed) : 0,
				m_Pattern.m_TurnAfter > Elapsed ? m_Pattern.m_TurnAfter - Elapsed : 0,
				m_Pattern.m_ReleaseAfter > Elapsed ? m_Pattern.m_ReleaseAfter - Elapsed : 0};
		}
	};
	inline bool PullAligned(vec2 Origin, vec2 Enemy, vec2 Trap)
	{
		const vec2 Pull = Origin - Enemy, Delta = Trap - Enemy;
		const float Span = length(Delta);
		if(Span < 1 || length(Pull) < 1)
			return false;
		return dot(Pull, Delta / Span) >= std::min(PullSetupClearance, Span * 0.5f) && dot(normalize(Pull), Delta / Span) >= 0.5f;
	}
	inline bool PullSetup(vec2 Enemy, vec2 Trap, vec2 &Result)
	{
		const vec2 Delta = Trap - Enemy;
		const float Span = length(Delta);
		if(!std::isfinite(Span) || Span <= PullSetupSpacing + PullSetupClearance)
			return false;
		Result = Enemy + Delta / Span * PullSetupSpacing;
		return true;
	}
	constexpr int MaxCandidates = 96;
	constexpr int MaxThreats = 4;
	constexpr float ThreatRange = 480.0f;
	constexpr float PressureRange = 240.0f;
	constexpr float ThreatClearance = 110.0f;
	constexpr float ThreatWeight = 0.8f;
	constexpr float TransferDistanceWeight = 4.0f;
	constexpr float TransferVelocityWeight = 8.0f;
	constexpr float ThrowReleaseSpeed = 2.0f;
	constexpr float ThrowReleaseRange = 224.0f;
	constexpr int TransferSettleTicks = 4;
	constexpr float HazardSearch = 384.0f;
	constexpr float StandOff = 48.0f;
	constexpr float FrozenStandOff = 60.0f;
	constexpr float FrozenPushSpacing = 24.0f;
	constexpr int TrapGridRadius = 12;
	constexpr float TileSize = 32.0f;
	constexpr float SafetyPadding = 8.0f;
	constexpr float StrikeRange = 63.0f;
	constexpr float HookMuzzleScale = 1.5f;
	constexpr float HookMinDistance = 48.0f;
	constexpr float FrozenReward = 1200.0f;
	constexpr float HazardDistanceWeight = 1.2f;
	constexpr float VelocityWeight = 0.25f;
	constexpr float TargetLockBias = 0.8f;
	constexpr float OccludedTargetPenalty = 1.25f;
	constexpr float PositionWeight = 0.35f;
	constexpr int BrakeStartTicks = 3;
	constexpr float AttackReward = 12.0f;
	constexpr float JumpCost = 5.0f;
	constexpr float HookCost = 1.0f;
	constexpr float SteeringCost = 1.0f;
	struct COutcome
	{
		int m_SafeTicks = -1;
		float m_Value = -1e20f;
		int m_ActionPriority = 0;
		bool m_FrozeEnemy = false;
		int m_ContainedTicks = 0;
		bool m_EndsInsideFreeze = false;
	};
	inline bool Better(COutcome Candidate, COutcome Best)
	{
		if(Candidate.m_SafeTicks != Best.m_SafeTicks)
			return Candidate.m_SafeTicks > Best.m_SafeTicks;
		if(Candidate.m_FrozeEnemy != Best.m_FrozeEnemy)
			return Candidate.m_FrozeEnemy;
		if(Candidate.m_ContainedTicks != Best.m_ContainedTicks)
			return Candidate.m_ContainedTicks > Best.m_ContainedTicks;
		if(Candidate.m_ActionPriority != Best.m_ActionPriority)
			return Candidate.m_ActionPriority > Best.m_ActionPriority;
		return Candidate.m_Value > Best.m_Value;
	}
	inline bool TransferStrikeAccepted(COutcome Outcome, int Horizon)
	{
		return Outcome.m_SafeTicks == Horizon && Outcome.m_FrozeEnemy && Outcome.m_EndsInsideFreeze && Outcome.m_ContainedTicks >= TransferSettleTicks;
	}
	inline bool ReleaseThrow(vec2 Origin, vec2 Enemy, vec2 Velocity, vec2 Trap)
	{
		const vec2 ToTrap = Trap - Enemy, Pull = Origin - Enemy;
		if(length(ToTrap) < 1 || length(Pull) < 1 || length(ToTrap) > ThrowReleaseRange)
			return false;
		const vec2 Direction = normalize(ToTrap);
		return dot(Velocity, Direction) >= ThrowReleaseSpeed && dot(normalize(Pull), Direction) < -0.15f;
	}
	inline float TransferValue(vec2 Initial, vec2 Position, vec2 Velocity, vec2 Trap)
	{
		const vec2 Delta = Trap - Position;
		return (distance(Initial, Trap) - length(Delta)) * TransferDistanceWeight +
		       (length(Delta) > 1 ? dot(Velocity, normalize(Delta)) * TransferVelocityWeight : 0.0f);
	}
	inline float TargetScore(float Distance, bool Frozen, bool Locked, bool Pressure, bool HookingHero)
	{
		return (Frozen && Pressure ? PressureRange : 0.0f) + Distance * (Frozen ? (Pressure ? 2.5f : 0.65f) : (Pressure ? 0.55f : 1.0f)) *
									     (Locked && !Pressure ? TargetLockBias : 1.0f) * (HookingHero ? 0.25f : 1.0f);
	}
	inline bool HookCommand(bool Allowed, bool Retracted, bool WrongAttachment)
	{
		return Allowed && !Retracted && !WrongAttachment;
	}
	inline vec2 HookAim(vec2 Origin, vec2 Enemy, vec2 EnemyVelocity, float FireSpeed, float LaunchOffset = 0.0f)
	{
		vec2 Direction;
		float Flight = 0;
		if(Aim::Intercept(Enemy - Origin, EnemyVelocity, FireSpeed, 0.0f, 12.0f, LaunchOffset, Direction, Flight))
			return Enemy + EnemyVelocity * Flight - Origin;
		return Enemy - Origin;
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
