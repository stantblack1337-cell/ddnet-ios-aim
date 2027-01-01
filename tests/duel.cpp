#include <game/client/components/duel_helpers.h>

#include <cassert>
int main()
{
	const vec2 Origin(0, 0), Enemy(60, 0), Trap(120, 0);
	assert(Duel::MayStrike(false, true, Origin, Enemy, Trap));
	assert(!Duel::MayStrike(true, true, Origin, Enemy, Trap));
	assert(!Duel::MayStrike(false, true, Trap, Enemy, Trap));
	assert(!Duel::MayPull(true, true, Origin, Enemy, Trap));
	assert(Duel::MayPull(true, true, Trap, Enemy, Trap));
	assert(!Duel::MayPull(true, false, Trap, Enemy, Trap));
	assert(Duel::Stance(Origin, Enemy, true, Trap).x < Enemy.x);
	assert(Duel::Stance(Trap, Enemy, true, Origin).x > Enemy.x);
	assert(Duel::Better({20, -10000}, {19, 10000}));
	assert(!Duel::Better({19, 10000}, {20, -10000}));
	assert(Duel::Better({20, 10}, {20, 0}));
	assert(distance(Duel::Stance(Origin, Enemy, true, Trap), Enemy) < Duel::StrikeRange);
	assert(Duel::FrozenStandOff >= Duel::StandOff);
	assert(Duel::MaxCandidates == 3 * 2 * 2 * 2 * 2);
	assert(Duel::HookCommand(true, false, false));
	assert(!Duel::HookCommand(true, true, false));
	assert(!Duel::HookCommand(true, false, true));
	assert(!Duel::HookCommand(false, false, false));
	const vec2 Lead = Duel::HookAim(Origin, vec2(320, 0), vec2(5, -2), 80);
	assert(Lead.x > 320 && Lead.y < 0);
	assert(Duel::HookAim(Origin, vec2(320, 0), vec2(0, 0), 80) == vec2(320, 0));
	// Engagement wins among equally safe plans; capture wins over merely attacking.
	assert(Duel::Better({20, -1000, 1}, {20, 1000, 0}));
	assert(!Duel::Better({19, 1000, 3}, {20, -1000, 0}));
	assert(Duel::Better({20, -1000, 0, true}, {20, 1000, 3, false}));
}
