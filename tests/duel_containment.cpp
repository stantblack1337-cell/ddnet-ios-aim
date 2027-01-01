#include <game/client/components/duel_containment.h>

#include <cassert>

int main()
{
	Duel::CContainment Hold;
	const vec2 Captive(48, 48), Trap(48, 48);
	Hold.Observe(3, 100, false, false, Captive, true, Trap);
	assert(!Hold.m_Active && !Hold.Protect(100, false, false));
	Hold.Observe(3, 101, true, true, Captive, true, Trap);
	assert(Hold.m_Active && Hold.m_Target == 3 && Hold.Protect(101, true, true));
	Hold.Observe(3, 102, true, false, vec2(100, 48), true, vec2(100, 48));
	Hold.Observe(3, 102, false, false, vec2(100, 48), true, vec2(100, 48));
	assert(Hold.m_Anchor == Trap && Hold.Protect(102, false, false));
	Hold.Observe(3, 108, false, false, vec2(100, 48), true, Trap);
	assert(Hold.m_Active && !Hold.Protect(108, false, false));
	Hold.Observe(3, 200, false, false, vec2(300, 48), true, Trap);
	assert(!Hold.m_Active);
	Hold.Observe(3, 201, true, true, Captive, true, Trap);
	Hold.Observe(4, 202, false, false, Captive, true, Trap);
	assert(!Hold.m_Active && Hold.m_Target == 4);
	Hold.Observe(4, 203, true, true, Captive, true, Trap);
	Hold.Observe(4, 190, false, false, Captive, true, Trap);
	assert(!Hold.m_Active);
	auto Frozen = [](vec2 P) { return P.x >= 0 && P.x < 96 && P.y >= 0 && P.y < 96; };
	auto Empty = [](vec2) { return false; };
	auto Safe = [&](vec2 P) { return !Frozen(P); };
	auto Floor = [](vec2) { return true; };
	auto Exit = Duel::FindGuardExit(vec2(140, 48), Captive, Trap, vec2(8, 0), Frozen, Empty, Safe, Floor);
	assert(Exit.m_Found && Exit.m_Exit.x == 96 && Exit.m_Guard.x > Exit.m_Exit.x);
	assert(Safe(Exit.m_Guard) && Exit.m_Visited <= Duel::MaxGuardCells);
	auto Wall = [](vec2 P) { return P.x >= 96 && P.y >= 0 && P.y < 96; };
	auto SafeWithWall = [&](vec2 P) { return Safe(P) && !Wall(P); };
	Exit = Duel::FindGuardExit(vec2(140, 48), Captive, Trap, vec2(8, 0), Frozen, Wall, SafeWithWall, Floor);
	assert(Exit.m_Found && SafeWithWall(Exit.m_Guard));
	auto AllFrozen = [](vec2) { return true; };
	auto NeverSafe = [](vec2) { return false; };
	Exit = Duel::FindGuardExit(Captive, Captive, Trap, vec2(0, 0), AllFrozen, Empty, NeverSafe, Floor);
	assert(!Exit.m_Found && Exit.m_Visited == Duel::MaxGuardCells);
	Exit = Duel::FindGuardExit(Captive, Captive, Trap, vec2(0, 0), Empty, Empty, Safe, Floor);
	assert(!Exit.m_Found && Exit.m_Visited == 0);
}
