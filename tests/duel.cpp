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
	assert(distance(Duel::HookAim(Origin, vec2(200, 0), vec2(30, 0), 80), vec2(320, 0)) < 0.01f);
	for(vec2 Velocity : {vec2(30, 0), vec2(-20, 5), vec2(0, 30), vec2(10, -20)})
	{
		const vec2 Intercept = Duel::HookAim(Origin, vec2(200, 0), Velocity, 80);
		const float Time = length(Intercept) / 80;
		assert(distance(Intercept, vec2(200, 0) + Velocity * Time) < 0.02f);
	}
	for(vec2 Velocity : {vec2(30, 0), vec2(0, 60), vec2(-20, -30)})
	{
		const vec2 Intercept = Duel::HookAim(Origin, vec2(200, 0), Velocity, 80, 42);
		const float Time = (length(Intercept) - 42) / 80;
		assert(distance(Intercept, vec2(200, 0) + Velocity * Time) < 0.02f);
	}
	assert(Duel::Better({20, -1000, 0, true, 15}, {20, 1000, 3, true, 0}));
	assert(!Duel::Better({19, 1000, 3, true, 20}, {20, -1000, 0, true, 0}));
	assert(Duel::FrozenPushSpacing < Duel::StandOff);
	assert(!Duel::MayStrike(true, true, Origin, Enemy, Trap));
}
