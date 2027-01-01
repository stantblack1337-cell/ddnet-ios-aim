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
		int m_BrakeAfter = 0, m_TurnAfter = 0, m_ReleaseAfter = 0;
		int m_RehookAfter = 0;
		bool m_TrackTarget = false;
		int m_JumpAfter = 0;
	};
	constexpr std::array<CPattern, 4> Patterns = {CPattern{0, 0, 0}, {3, 0, 0}, {0, 5, 0}, {0, 0, 3}};
	constexpr int SequenceTicks = 24;
	constexpr int ElitePlans = 4;
	constexpr int MomentumTicks = 28;
	constexpr float MomentumSpeed = 8.0f;
	constexpr std::array<CPattern, 10> HookTimings = {CPattern{0, 0, 1, 0, true}, {0, 0, 2, 0, true}, {0, 0, 4, 0, true}, {0, 0, 6, 0, true}, {0, 0, 9, 0, true}, {0, 0, 12, 0, true}, {0, 0, 16, 0, true}, {0, 0, 20, 0, true}, {0, 0, 2, 4, true}, {0, 0, 4, 6, true}};
	constexpr int MaxRefinements = ElitePlans * HookTimings.size();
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
		vec2 m_TargetOrigin{};
		bool Usable(int Tick, int Target, bool Frozen, bool Pressure, vec2 Goal, vec2 TargetPosition = vec2(0, 0)) const
		{
			return m_Start >= 0 && Tick >= m_Start && Tick - m_Start < std::min(SequenceTicks, std::max({m_Pattern.m_BrakeAfter, m_Pattern.m_TurnAfter, m_Pattern.m_ReleaseAfter, m_Pattern.m_RehookAfter, m_Pattern.m_JumpAfter}) + 3) && Target == m_Target &&
			       Frozen == m_Frozen && Pressure == m_Pressure && (distance(Goal, m_Goal) <= SequenceGoalTolerance || distance(Goal - TargetPosition, m_Goal - m_TargetOrigin) <= SequenceGoalTolerance);
		}
		int Direction(int Tick, int BrakeDirection) const
		{
			const int Elapsed = Tick - m_Start;
			if(m_Pattern.m_BrakeAfter && Elapsed >= m_Pattern.m_BrakeAfter)
				return BrakeDirection;
			return m_Pattern.m_TurnAfter && Elapsed >= m_Pattern.m_TurnAfter ? -m_Direction : m_Direction;
		}
		int Hook(int Tick) const
		{
			const int Elapsed = Tick - m_Start;
			if(m_Pattern.m_RehookAfter && Elapsed >= m_Pattern.m_RehookAfter)
				return 1;
			return m_Pattern.m_ReleaseAfter && Elapsed >= m_Pattern.m_ReleaseAfter ? 0 : m_Hook;
		}
		int Jump(int Tick) const { return Tick == m_Start ? m_Jump : (m_Pattern.m_JumpAfter > 0 && Tick - m_Start == m_Pattern.m_JumpAfter ? 1 : 0); }
		CPattern Remaining(int Tick) const
		{
			const int Elapsed = Tick - m_Start;
			return {m_Pattern.m_BrakeAfter ? std::max(1, m_Pattern.m_BrakeAfter - Elapsed) : 0,
				m_Pattern.m_TurnAfter > Elapsed ? m_Pattern.m_TurnAfter - Elapsed : 0,
				m_Pattern.m_ReleaseAfter > Elapsed ? m_Pattern.m_ReleaseAfter - Elapsed : 0,
				m_Pattern.m_RehookAfter > Elapsed ? m_Pattern.m_RehookAfter - Elapsed : 0, m_Pattern.m_TrackTarget, m_Pattern.m_JumpAfter > Elapsed ? m_Pattern.m_JumpAfter - Elapsed : 0};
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

	constexpr int MotionReviewTicks = 4;
	constexpr int MotionHorizon = 24;
	constexpr float CombatReach = 360.0f;
	constexpr float CombatHeight = 48.0f;
	constexpr float CombatHeightWeight = 0.65f;
	struct CAction
	{
		int m_Direction = 0, m_Jump = 0, m_Hook = 0;
		bool m_Strike = false, m_Wall = false;
		CPattern m_Pattern{};
	};
	struct CActionBatch
	{
		std::array<CAction, MaxCandidates> m_Actions{};
		int m_Count = 0;
	};
	inline CActionBatch CombatActions(bool Terrain, bool Jump, bool Pull, bool Strike, bool Active)
	{
		CActionBatch Result;
		const int EnemyBudget = Terrain ? MaxCandidates - 24 : MaxCandidates;
		// Directions are the innermost loop so budget truncation cannot starve one side.
		for(const auto Pattern : Patterns)
			for(int Shot = 0; Shot <= (Strike ? 1 : 0); ++Shot)
				for(int Hook = 0; Hook <= (Pull ? 1 : 0); ++Hook)
					for(int Hop = 0; Hop <= (Jump ? 1 : 0); ++Hop)
						for(int Direction : {-1, 0, 1})
						{
							if((Pattern.m_ReleaseAfter && !Hook) || (Pattern.m_TurnAfter && !Direction) || Result.m_Count >= EnemyBudget)
								continue;
							auto Plan = Pattern;
							Plan.m_TrackTarget = Active;
							if(Active && Hop && (Pattern.m_BrakeAfter || Pattern.m_TurnAfter))
								Plan.m_JumpAfter = Pattern.m_TurnAfter ? 8 : 5;
							Result.m_Actions[Result.m_Count++] = {Direction, Hop, Hook, Shot != 0, false, Plan};
						}
		if(Terrain)
			for(const auto Pattern : Patterns)
				for(int Hop = 0; Hop <= (Jump ? 1 : 0); ++Hop)
					for(int Direction : {-1, 0, 1})
					{
						if(Result.m_Count >= MaxCandidates)
							continue;
						auto Plan = Pattern;
						if(Active && Hop)
							Plan.m_JumpAfter = 7;
						Result.m_Actions[Result.m_Count++] = {Direction, Hop, 1, false, true, Plan};
					}
		return Result;
	}
	inline float CombatValue(vec2 Hero, vec2 Velocity, vec2 Enemy)
	{
		if(distance(Hero, Enemy) > CombatReach)
			return 0;
		const float Height = std::clamp(Enemy.y - Hero.y, -CombatHeight, CombatHeight * 3);
		return (CombatHeight - std::abs(Height - CombatHeight)) * CombatHeightWeight - std::max(0.0f, std::abs(Velocity.y) - 12.0f);
	}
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
	constexpr float HookHammerReward = 24.0f;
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
		vec2 m_EnemyPosition{}, m_EnemyVelocity{};
		int m_OtherCaptures = 0;
		vec2 m_LocalPosition{}, m_LocalVelocity{};
		bool m_ControlledEnemy = false, m_BodyContact = false;
		bool m_HookedEnemy = false, m_HammeredEnemy = false;
	};
	inline bool TechniqueAccepted(const COutcome &Outcome, bool Enabled)
	{
		return !Enabled || !Outcome.m_FrozeEnemy || !Outcome.m_BodyContact || Outcome.m_ControlledEnemy;
	}
	inline bool Better(COutcome Candidate, COutcome Best)
	{
		if(Candidate.m_SafeTicks != Best.m_SafeTicks)
			return Candidate.m_SafeTicks > Best.m_SafeTicks;
		if(Candidate.m_OtherCaptures != Best.m_OtherCaptures)
			return Candidate.m_OtherCaptures > Best.m_OtherCaptures;
		if(Candidate.m_FrozeEnemy != Best.m_FrozeEnemy)
			return Candidate.m_FrozeEnemy;
		if(Candidate.m_EndsInsideFreeze != Best.m_EndsInsideFreeze)
			return Candidate.m_EndsInsideFreeze;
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
	inline float ApproachValue(vec2 Position, vec2 Velocity, vec2 Goal)
	{
		const vec2 Delta = Goal - Position;
		const float Span = length(Delta);
		if(Span < 28)
			return -VelocityWeight * length(Velocity);
		const vec2 Direction = Delta / Span;
		const float Forward = dot(Velocity, Direction);
		return Forward * 1.25f - length(Velocity - Direction * Forward) * 0.1f;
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
