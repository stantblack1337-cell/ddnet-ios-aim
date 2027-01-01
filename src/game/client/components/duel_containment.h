#ifndef GAME_CLIENT_COMPONENTS_DUEL_CONTAINMENT_H
#define GAME_CLIENT_COMPONENTS_DUEL_CONTAINMENT_H
#include <base/vmath.h>

#include <algorithm>
#include <array>
#include <cmath>

namespace Duel
{
	constexpr int CaptureLatchTicks = 6;
	constexpr int HoldGraceTicks = 75;
	constexpr float HoldReleaseDistance = 128.0f;
	constexpr int GuardGridRadius = 8;
	constexpr int GuardGridSide = GuardGridRadius * 2 + 1;
	constexpr int MaxGuardCells = 256;
	constexpr float GuardTileSize = 32.0f;
	constexpr float GuardClearance = 16.0f;
	constexpr float UnsupportedExitCost = 96.0f;
	constexpr int GuardTangentSteps = 2;
	constexpr int GuardClearanceSamples = 4;
	constexpr float GuardMotionHorizon = 6.0f;
	constexpr float MaxExitMotionBias = 96.0f;
	constexpr float HeroReachWeight = 0.15f;
	constexpr float GuardShiftWeight = 0.5f;

	struct CContainment
	{
		int m_Target = -1;
		int m_LastTick = -1;
		int m_LastCapture = -1;
		int m_NoHitUntil = -1;
		bool m_Active = false;
		vec2 m_Anchor{};
		void Reset() { *this = {}; }
		void Observe(int Target, int Tick, bool Frozen, bool Inside, vec2 Position, bool HasTrap, vec2 Trap)
		{
			if(Target != m_Target || Tick < m_LastTick)
				Reset();
			m_Target = Target;
			m_LastTick = Tick;
			if(Frozen || Inside)
			{
				if(Inside || !m_Active)
					m_Anchor = HasTrap ? Trap : Position;
				m_Active = true;
				m_LastCapture = Tick;
				m_NoHitUntil = Tick + CaptureLatchTicks;
			}
			else if(m_Active && Tick - m_LastCapture > HoldGraceTicks && distance(Position, m_Anchor) > HoldReleaseDistance)
				Reset();
		}
		bool Protect(int Tick, bool Frozen, bool Inside) const
		{
			return Frozen || Inside || (m_Active && Tick < m_NoHitUntil);
		}
	};

	struct CGuardExit
	{
		bool m_Found = false;
		vec2 m_Exit{};
		vec2 m_Guard{};
		int m_Visited = 0;
		float m_Cost = 1e20f;
	};

	// Search the connected freeze region, rather than choosing an arbitrary side
	// of its centre. Predicate arguments keep map and switch state in the caller.
	template<class TFreeze, class TSolid, class TSafe, class TSupported>
	CGuardExit FindGuardExit(vec2 Hero, vec2 Enemy, vec2 Anchor, vec2 Velocity,
		TFreeze IsFreeze, TSolid IsSolid, TSafe IsSafe, TSupported IsSupported)
	{
		CGuardExit Best;
		const vec2 Seed((std::floor(Anchor.x / GuardTileSize) + 0.5f) * GuardTileSize,
			(std::floor(Anchor.y / GuardTileSize) + 0.5f) * GuardTileSize);
		if(!IsFreeze(Seed) || IsSolid(Seed))
			return Best;
		struct CCell
		{
			int m_X;
			int m_Y;
		};
		std::array<CCell, MaxGuardCells> Queue{};
		std::array<bool, GuardGridSide * GuardGridSide> Visited{};
		auto Index = [](int X, int Y) { return (Y + GuardGridRadius) * GuardGridSide + X + GuardGridRadius; };
		int Head = 0, Count = 1;
		Visited[Index(0, 0)] = true;
		constexpr std::array<CCell, 4> Directions = {CCell{-1, 0}, CCell{1, 0}, CCell{0, -1}, CCell{0, 1}};
		while(Head < Count)
		{
			const auto Cell = Queue[Head++];
			const vec2 Centre = Seed + vec2(Cell.m_X * GuardTileSize, Cell.m_Y * GuardTileSize);
			for(const auto Direction : Directions)
			{
				const int X = Cell.m_X + Direction.m_X, Y = Cell.m_Y + Direction.m_Y;
				if(std::abs(X) > GuardGridRadius || std::abs(Y) > GuardGridRadius)
					continue;
				const vec2 Normal(Direction.m_X, Direction.m_Y);
				const vec2 Next = Centre + Normal * GuardTileSize;
				if(IsSolid(Next))
					continue;
				if(IsFreeze(Next))
				{
					const int Id = Index(X, Y);
					if(!Visited[Id] && Count < MaxGuardCells)
					{
						Visited[Id] = true;
						Queue[Count++] = {X, Y};
					}
					continue;
				}
				const vec2 Exit = Centre + Normal * (GuardTileSize * 0.5f);
				const vec2 Escape = Exit - Enemy;
				const float Span = length(Escape);
				const float MotionBias = Span > 0.01f ? std::clamp(dot(Velocity, Escape / Span) * GuardMotionHorizon, -MaxExitMotionBias, MaxExitMotionBias) : 0.0f;
				const vec2 Tangent(-Normal.y, Normal.x);
				for(int Shift = -GuardTangentSteps; Shift <= GuardTangentSteps; ++Shift)
				{
					const vec2 Guard = Exit + Normal * GuardClearance + Tangent * (Shift * GuardTileSize);
					if(!IsSafe(Guard))
						continue;
					bool Clear = true;
					for(int Sample = 1; Sample <= GuardClearanceSamples; ++Sample)
						if(IsSolid(Exit + (Guard - Exit) * (static_cast<float>(Sample) / GuardClearanceSamples)))
						{
							Clear = false;
							break;
						}
					if(!Clear)
						continue;
					const float Cost = Span - MotionBias + distance(Hero, Guard) * HeroReachWeight + std::abs(Shift) * GuardTileSize * GuardShiftWeight +
							   (IsSupported(Guard) ? 0.0f : UnsupportedExitCost);
					if(Cost < Best.m_Cost)
					{
						Best.m_Found = true;
						Best.m_Exit = Exit;
						Best.m_Guard = Guard;
						Best.m_Cost = Cost;
					}
				}
			}
		}
		Best.m_Visited = Head;
		return Best;
	}
}
#endif
