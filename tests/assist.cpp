#include <game/client/components/aim_math.h>
#include <game/client/components/avoid_helpers.h>
#include <cassert>
#include <limits>

int main()
{
	for(int Degrees = 0; Degrees < 360; ++Degrees)
	{
		const float Radians = Degrees * Aim::PI / 180.0f;
		const vec2 Target(std::cos(Radians), std::sin(Radians));
		assert(Aim::InFov(vec2(1, 0), Target, 360));
		if(Degrees < 29 || Degrees > 331)
			assert(Aim::InFov(vec2(1, 0), Target, 60));
		if(Degrees > 31 && Degrees < 329)
			assert(!Aim::InFov(vec2(1, 0), Target, 60));
	}
	assert(Aim::InFov(vec2(-1, 0.001f), vec2(-1, -0.001f), 1));
	assert(!Aim::InFov(vec2(1, 0), vec2(-1, 0), 180));
	assert(!Aim::InFov(vec2(1, 0), vec2(1, 0), 0));
	assert(!Aim::InFov(vec2(1, 0), vec2(std::numeric_limits<float>::infinity(), 0), 360));
	assert(!Aim::InFov(vec2(1, 0), vec2(1, 0), std::numeric_limits<float>::quiet_NaN()));

	constexpr int Horizon = 6;
	const Assist::CMovementChoice Manual{1, 0, 1, 0};
	const Assist::CMovementChoice Brake{0, 0, 6, 1};
	const Assist::CMovementChoice Reverse{-1, 0, 6, 2};
	const Assist::CMovementChoice Jump{1, 1, 6, 3};
	assert(Assist::PreferMovement(Brake, Manual, Horizon));
	assert(!Assist::PreferMovement(Reverse, Brake, Horizon));
	assert(!Assist::PreferMovement(Jump, Brake, Horizon));
	assert(Assist::ImprovesMovement(Brake, Manual.m_SafeTicks, Horizon));
	assert(!Assist::ImprovesMovement({0, 0, 2, 1}, Manual.m_SafeTicks, Horizon));
	assert(Assist::ImprovesMovement({-1, 0, 3, 2}, Manual.m_SafeTicks, Horizon));
	assert(!Assist::PreferMovement({0, 0, 5, 1}, Jump, Horizon));
	const Assist::CMovementChoice SafeManual{1, 0, 6, 0};
	assert(!Assist::PreferMovement(Brake, SafeManual, Horizon));
}
