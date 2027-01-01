#include "duel_simulation.h"
#include "pair_flight.h"

#include <game/client/prediction/entities/character.h>
#include <game/client/prediction/gameworld.h>
#include <game/collision.h>

#include <algorithm>
namespace PairFlight
{
	vec2 Waypoint(CGameWorld &World, const Duel::CArena &Arena, Duel::CArena::CRoute &Route, std::array<int, 2> Players, vec2 Goal)
	{
		auto *a = World.GetCharacterById(Players[0]);
		auto *b = World.GetCharacterById(Players[1]);
		if(!a || !b || !World.Collision())
			return Goal;
		const vec2 Center = (a->Core()->m_Pos + b->Core()->m_Pos) * 0.5f;
		Duel::CArena::Advance(Route.m_Points, Center);
		if(Route.m_Points.empty())
			return Goal;
		vec2 Result = Route.m_Points.front();
		for(size_t n = 1; n < std::min<size_t>(Route.m_Points.size(), 9); ++n)
		{
			const vec2 Next = Route.m_Points[n];
			if(!Arena.LineSafe(Center, Next))
				break;
			bool Clear = true;
			const int Steps = std::max(1, static_cast<int>(distance(Center, Next) / 12));
			for(int s = 0; s <= Steps && Clear; ++s)
				for(auto *p : {a, b})
				{
					const vec2 q = Center + (Next - Center) * (static_cast<float>(s) / Steps) + (p->Core()->m_Pos - Center);
					if(World.Collision()->TestBox(q, vec2(28, 28)))
					{
						Clear = false;
						break;
					}
					for(vec2 d : {vec2(0, 0), vec2(-14, -14), vec2(14, -14), vec2(-14, 14), vec2(14, 14)})
						if(Duel::Hazard(World, World.Collision()->GetPureMapIndex(q + d), p->Team()))
						{
							Clear = false;
							break;
						}
				}
			if(!Clear)
				break;
			Result = Next;
		}
		return Result;
	}
}
