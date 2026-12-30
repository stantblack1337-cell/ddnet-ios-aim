#include <game/client/components/aim_math.h>
#include <cassert>
#include <limits>

int main()
{
	vec2 Direction;
	float Flight = 0.0f;
	assert(Aim::Intercept(vec2(500, 0), vec2(0, 0), 2200, 1.25f, 2, Aim::MuzzleOffset, Direction, Flight));
	const vec2 Bullet = Direction * (Aim::MuzzleOffset + 2200 * Flight) + vec2(0, 1.25f / 10000 * 2200 * 2200 * Flight * Flight);
	assert(distance(Bullet, vec2(500, 0)) < 0.01f);
	assert(Direction.y < 0);
	assert(Aim::Intercept(vec2(300, 30), vec2(50, -20), 1000, 7, 2, Aim::MuzzleOffset, Direction, Flight));
	const vec2 Grenade = Direction * (Aim::MuzzleOffset + 1000 * Flight) + vec2(0, 7.0f / 10000 * 1000 * 1000 * Flight * Flight);
	assert(distance(Grenade, vec2(300, 30) + vec2(50, -20) * Flight) < 0.01f);
	assert(Aim::Intercept(vec2(300, 0), vec2(0, 50), 4000, 0, (380.0f - 42.0f) / 4000, 42, Direction, Flight));
	assert(distance(Direction * (42 + 4000 * Flight), vec2(300, 0) + vec2(0, 50) * Flight) < 0.01f);
	assert(!Aim::Intercept(vec2(500, 0), vec2(3000, 0), 1000, 0, 2, 0, Direction, Flight));
	assert(!Aim::Intercept(vec2(500, 0), vec2(0, 0), 0, 0, 2, 0, Direction, Flight));
	assert(!Aim::Intercept(vec2(500, 0), vec2(0, 0), 1000, 0, 0.1f, 0, Direction, Flight));
	assert(!Aim::Intercept(vec2(0, 0), vec2(0, 0), 1000, 0, 2, 0, Direction, Flight));
	assert(!Aim::Intercept(vec2(std::numeric_limits<float>::quiet_NaN(), 0), vec2(0, 0), 1000, 0, 2, 0, Direction, Flight));
	assert(Aim::AngularDistance(vec2(-1, 0.001f), vec2(-1, -0.001f)) < 0.003f);
	assert(Aim::AngularDistance(vec2(1, 0), vec2(0, 1)) > Aim::PI / 3);
}
