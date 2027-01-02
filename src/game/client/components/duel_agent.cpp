#include "duel_agent.h"

#include "avoid_helpers.h"
#include "hammer_helpers.h"

#include <game/client/prediction/entities/character.h>
#include <game/client/prediction/gameworld.h>
#include <game/collision.h>

#include <algorithm>
#include <cmath>

CNetObj_PlayerInput Duel::CAgent::Think(CGameWorld &World, int Local, const std::array<int, 6> &Owned, const CArena &Arena, const CAgentSettings &Settings)
{
	const int Tick = World.m_GameTick;
	if(Local != m_Player || Tick < m_LastTick)
	{
		Reset();
		m_Player = Local;
	}
	if(Tick == m_LastTick)
		return m_Input;
	if(Settings.m_FireBase >= 0)
		m_Input.m_Fire = Settings.m_FireBase & INPUT_STATE_MASK;
	const int Elapsed = m_LastTick >= 0 ? Tick - m_LastTick : 1;
	m_LastTick = Tick;
	auto *p = World.GetCharacterById(Local);
	auto Quiet = [&] {
		m_Input.m_Direction = m_Input.m_Jump = m_Input.m_Hook = 0;
		m_Input.m_Fire = (m_Input.m_Fire + (m_Input.m_Fire & 1)) & INPUT_STATE_MASK;
		m_Input.m_WantedWeapon = WEAPON_HAMMER + 1;
		m_Input.m_PlayerFlags = PLAYERFLAG_PLAYING;
		m_Input.m_NextWeapon = m_Input.m_PrevWeapon = 0;
		if(!m_Input.m_TargetX && !m_Input.m_TargetY)
			m_Input.m_TargetY = -1;
	};
	Quiet();
	if(!p || !World.Collision() || p->Core()->m_DeepFrozen || p->Core()->m_LiveFrozen)
	{
		m_Transit.m_Valid = false;
		return m_Input;
	}
	const vec2 Origin = p->Core()->m_Pos;
	int Enemy = -1;
	float Span = Settings.m_Range;
	std::array<int, MaxThreats> Threats;
	Threats.fill(-1);
	std::array<float, MaxThreats> Distances;
	Distances.fill(ThreatRange);
	for(int Id = 0; Id < MAX_CLIENTS; ++Id)
	{
		if(Id == Local || std::find(Owned.begin(), Owned.end(), Id) != Owned.end() || !p->CanCollide(Id))
			continue;
		auto *e = World.GetCharacterById(Id);
		if(!e || e->Core()->m_Super || e->Core()->m_Invincible)
			continue;
		const float D = distance(Origin, e->Core()->m_Pos);
		if(!std::isfinite(D))
			continue;
		if(D < Span)
		{
			Span = D;
			Enemy = Id;
		}
		if(e->m_FreezeTime || e->Core()->m_DeepFrozen || e->Core()->m_LiveFrozen)
			continue;
		for(int I = 0; I < MaxThreats; ++I)
			if(D < Distances[I])
			{
				for(int K = MaxThreats - 1; K > I; --K)
				{
					Threats[K] = Threats[K - 1];
					Distances[K] = Distances[K - 1];
				}
				Threats[I] = Id;
				Distances[I] = D;
				break;
			}
	}
	if(Enemy != m_Target)
	{
		m_Target = Enemy;
		m_PlanTick = -1;
		m_Sequence = {};
		m_Transit.m_Valid = false;
		m_TransitScan = -1;
	}
	vec2 Goal{};
	auto *e = World.GetCharacterById(Enemy);
	bool Frozen = false, Inside = false, HasTrap = false;
	vec2 Trap{};
	if(e)
	{
		m_HasPatrol = false;
		Frozen = e->m_FreezeTime || e->Core()->m_DeepFrozen || e->Core()->m_LiveFrozen;
		Inside = Hazard(World, World.Collision()->GetPureMapIndex(e->Core()->m_Pos), p->Team(), false);
		float BestTrap = HazardSearch;
		for(int Y = -TrapGridRadius; Y <= TrapGridRadius; ++Y)
			for(int X = -TrapGridRadius; X <= TrapGridRadius; ++X)
			{
				const vec2 P = e->Core()->m_Pos + vec2(X * TileSize, Y * TileSize);
				if(P.x < 0 || P.y < 0 || P.x >= World.Collision()->GetWidth() * TileSize || P.y >= World.Collision()->GetHeight() * TileSize)
					continue;
				const float D = distance(P, e->Core()->m_Pos);
				if(D < BestTrap && Hazard(World, World.Collision()->GetPureMapIndex(P), p->Team(), false) && !World.Collision()->IntersectLine(e->Core()->m_Pos, P, nullptr, nullptr))
				{
					BestTrap = D;
					Trap = World.Collision()->GetPos(World.Collision()->GetPureMapIndex(P));
					HasTrap = true;
				}
			}
		Goal = Stance(Origin, e->Core()->m_Pos, HasTrap, Trap, Frozen ? FrozenStandOff : StandOff);
	}
	else
	{
		if(!Settings.m_Roam || !Arena.Ready())
			return m_Input;
		m_Stuck = m_HasPatrol && distance(Origin, m_Previous) < 1.5f ? m_Stuck + Elapsed : 0;
		m_Previous = Origin;
		if(m_HasPatrol && (distance(Origin, m_Goal) < 56 || Tick - m_PatrolStart > 400 || m_Stuck > 50))
		{
			m_Recent[m_RecentNext] = Arena.Cell(m_Goal);
			m_RecentNext = (m_RecentNext + 1) % 8;
			m_RecentCount = std::min(m_RecentCount + 1, 8);
			m_HasPatrol = false;
			m_PatrolScan = -1;
		}
		if(!m_HasPatrol && (m_PatrolScan < 0 || Tick - m_PatrolScan >= 50))
		{
			const int Reach = Settings.m_Hook ? std::clamp(static_cast<int>(static_cast<float>(p->Core()->m_Tuning.m_HookLength) / 32), 0, 16) : 0;
			m_HasPatrol = Arena.PatrolGoal(Origin, ++m_Serial + Settings.m_Seed, m_Recent, m_RecentCount, Reach, Settings.m_Jump, m_Goal);
			m_PatrolScan = m_PatrolStart = Tick;
			m_Stuck = 0;
			m_PlanTick = -1;
		}
		if(!m_HasPatrol)
			return m_Input;
		Goal = m_Goal;
	}
	const vec2 Destination = e ? e->Core()->m_Pos : Goal;
	if(!Settings.m_Transit)
		m_Transit.m_Valid = false;
	if(m_Transit.m_Valid)
	{
		const int Offset = Tick - m_TransitTick;
		if(Offset < 0 || Offset >= m_Transit.m_Count || distance(Origin, m_Transit.m_Positions[Offset]) > 24 || (p->m_FreezeTime > 0) != m_Transit.m_Frozen[Offset])
			m_Transit.m_Valid = false;
	}
	if(Settings.m_Transit && !m_Transit.m_Valid && (!e || Span > 160 || p->m_FreezeTime) && (m_TransitScan < 0 || Tick - m_TransitScan >= 25))
	{
		const vec2 Delta = Destination - Origin;
		bool Band = p->m_FreezeTime > 0;
		if(length(Delta) > 1)
			for(float D = 0; D < std::min(length(Delta), 192.0f); D += 16)
				Band |= Hazard(World, World.Collision()->GetPureMapIndex(Origin + normalize(Delta) * D), p->Team(), false);
		if(Band)
		{
			m_Transit = FreezeTransit::FindSolo(World, Local, m_Input, Destination, Settings.m_Jump);
			m_TransitTick = Tick;
		}
		m_TransitScan = Tick;
	}
	if(m_Transit.m_Valid)
	{
		m_Input = m_Transit.m_Inputs[Tick - m_TransitTick];
		return m_Input;
	}
	if(p->m_FreezeTime)
		return m_Input;
	const bool Routing = Arena.Ready() && distance(Origin, Goal) > 64 && !Arena.LineSafe(Origin, Goal);
	if(Routing)
	{
		const int Reach = Settings.m_Hook ? std::clamp(static_cast<int>(static_cast<float>(p->Core()->m_Tuning.m_HookLength) / 32), 0, 16) : 0;
		auto Path = Arena.Route(Origin, Goal, Reach, -1, Settings.m_Jump);
		CArena::Advance(Path.m_Points, Origin);
		if(!Path.m_Points.empty())
			Goal = Path.m_Points.front();
	}
	vec2 HammerAim{};
	const bool Transfer = Settings.m_Transfer && Frozen && !Inside && HasTrap && MayStrike(false, true, Origin, e->Core()->m_Pos, Trap);
	const bool Strike = e && (!Frozen || Transfer) && p->GetActiveWeapon() == WEAPON_HAMMER && p->GetReloadTimer() == 0 && !p->HammerHitDisabled() &&
			    Assist::HammerTarget(Origin + p->Core()->m_Vel, e->Core()->m_Pos + e->Core()->m_Vel, StrikeRange, CCharacterCore::PhysicalSize(), HammerAim);
	const bool Clear = e && !World.Collision()->IntersectLine(Origin, e->Core()->m_Pos, nullptr, nullptr);
	const bool Allowed = Settings.m_Hook && e && Clear && Span < static_cast<float>(p->Core()->m_Tuning.m_HookLength) &&
			     (Span > HookMinDistance || p->Core()->HookedPlayer() == Enemy) && MayPull(Frozen, HasTrap, Origin, e->Core()->m_Pos, Trap) &&
			     !(HasTrap && ReleaseThrow(Origin, e->Core()->m_Pos, e->Core()->m_Vel, Trap));
	const bool Pull = HookCommand(Allowed, p->Core()->m_HookState == HOOK_RETRACTED, p->Core()->m_HookState == HOOK_GRABBED && p->Core()->HookedPlayer() != Enemy);
	vec2 Anchor{};
	const vec2 Mobility = e && !Frozen && !Routing ? Origin + vec2(e->Core()->m_Pos.x > Origin.x ? 72 : -72, -192) : Goal;
	const bool Wall = Settings.m_Hook && !Strike && TerrainAnchor(World, Local, Mobility, static_cast<float>(p->Core()->m_Tuning.m_HookLength), Anchor);
	const vec2 Aim = e ? (Strike ? HammerAim : HookAim(Origin, e->Core()->m_Pos, e->Core()->m_Vel, static_cast<float>(p->Core()->m_Tuning.m_HookFireSpeed), CCharacterCore::PhysicalSize() * HookMuzzleScale)) : Goal - Origin;
	if(length(Aim) > 1)
	{
		m_Input.m_TargetX = static_cast<int>(normalize(Aim).x * 1000);
		m_Input.m_TargetY = static_cast<int>(normalize(Aim).y * 1000);
	}
	if(m_PlanTick >= 0 && Tick - m_PlanTick < MotionReviewTicks && m_Sequence.Usable(Tick, Enemy, Frozen, false, Goal, e ? e->Core()->m_Pos : Goal) && (!m_Wall || Wall))
	{
		m_Input.m_Direction = m_Sequence.Direction(Tick, Assist::BrakeDirection(p->Core()->m_Vel.x));
		m_Input.m_Jump = Settings.m_Jump && m_Sequence.Jump(Tick);
		m_Input.m_Hook = Settings.m_Hook && m_Sequence.Hook(Tick);
		if(m_Wall && m_Input.m_Hook)
		{
			const vec2 D = normalize(Anchor - Origin);
			m_Input.m_TargetX = D.x * 1000;
			m_Input.m_TargetY = D.y * 1000;
		}
		return m_Input;
	}
	const bool Jump = Settings.m_Jump && (p->IsGrounded() || !(p->Core()->m_Jumped & 2));
	const auto Actions = CombatActions(Wall, Jump, Pull, Strike, e && !Frozen);
	COutcome Best;
	CNetObj_PlayerInput Chosen = m_Input;
	CPattern Pattern;
	bool ChosenWall = false;
	struct CElite
	{
		CNetObj_PlayerInput m_Input{};
		CPattern m_Pattern{};
		COutcome m_Outcome;
		bool m_Wall = false;
	};
	std::array<CElite, ElitePlans> Elites;
	auto Consider = [&](CNetObj_PlayerInput Candidate, CPattern Plan, bool IsWall) {
		const bool Shot = (Candidate.m_Fire & 1) != 0;
		auto Out = Simulate(World, Local, Enemy, Candidate, Goal, HasTrap, Trap, MotionHorizon, Plan, Settings.m_Technique || (Transfer && Shot), !e || Routing || Frozen, Transfer && Shot, Threats);
		if(!TechniqueAccepted(Out, Settings.m_Technique) || (Transfer && Shot && !TransferStrikeAccepted(Out, MotionHorizon)))
			return;
		Out.m_Value += Shot * AttackReward - Candidate.m_Jump * JumpCost - Candidate.m_Hook * HookCost;
		if(!IsWall)
			for(int K = 0; K < ElitePlans; ++K)
				if(Better(Out, Elites[K].m_Outcome))
				{
					for(int J = ElitePlans - 1; J > K; --J)
						Elites[J] = Elites[J - 1];
					Elites[K] = {Candidate, Plan, Out, false};
					break;
				}
		if(Better(Out, Best))
		{
			Best = Out;
			Chosen = Candidate;
			Pattern = Plan;
			ChosenWall = IsWall;
		}
	};
	for(int I = 0; I < Actions.m_Count; ++I)
	{
		const auto &A = Actions.m_Actions[I];
		auto Candidate = m_Input;
		Candidate.m_Direction = A.m_Direction;
		Candidate.m_Jump = A.m_Jump;
		Candidate.m_Hook = A.m_Hook;
		if(A.m_Strike)
			Candidate.m_Fire = (Candidate.m_Fire + 1) & INPUT_STATE_MASK;
		if(A.m_Wall)
		{
			const vec2 D = normalize(Anchor - Origin);
			Candidate.m_TargetX = D.x * 1000;
			Candidate.m_TargetY = D.y * 1000;
		}
		Consider(Candidate, A.m_Pattern, A.m_Wall);
	}
	if(Allowed)
	{
		const auto BaseElites = Elites;
		for(const auto &Elite : BaseElites)
			if(Elite.m_Outcome.m_SafeTicks >= 0)
				for(const auto Timing : HookTimings)
				{
					auto Candidate = Elite.m_Input;
					auto Plan = Elite.m_Pattern;
					Plan.m_ReleaseAfter = Timing.m_ReleaseAfter;
					Plan.m_RehookAfter = Timing.m_RehookAfter;
					Plan.m_TrackTarget = true;
					Candidate.m_Hook = p->Core()->m_HookState == HOOK_RETRACTED ? 0 : 1;
					if(!Candidate.m_Hook)
					{
						Plan.m_ReleaseAfter = 0;
						Plan.m_RehookAfter = 1;
					}
					Consider(Candidate, Plan, false);
				}
	}
	m_PlanTick = Tick;
	m_Wall = ChosenWall;
	if(Best.m_SafeTicks > 0)
		m_Input = Chosen;
	m_Sequence = {Tick, Enemy, m_Input.m_Direction, m_Input.m_Jump, m_Input.m_Hook, Frozen, false, m_Wall, Goal, Pattern, e ? e->Core()->m_Pos : Goal};
	return m_Input;
}
