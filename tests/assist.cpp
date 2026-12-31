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
	assert(Assist::FreezeHorizonTicks(320, 50) == 16);
	assert(Assist::FreezeHorizonTicks(800, 50) == 40);
	assert(Assist::FreezeHorizonTicks(10000, 50) == 40);
	assert(Assist::FreezeHorizonTicks(-100, 50) == 2);
	assert(Assist::ImprovesMovement({-1, 0, 2, 2}, 1, 16, 1));
	assert(!Assist::ImprovesMovement({-1, 0, 2, 2}, 1, 16, 2));
	const Assist::CMovementChoice HookRelease{0, 0, 16, 7, 0};
	const Assist::CMovementChoice Steering{-1, 0, 16, 2, 1};
	assert(Assist::PreferMovement(Steering, HookRelease, 16));
	assert(!Assist::PreferMovement(HookRelease, Steering, 16));
	assert(Assist::PreferMovement({0, 0, 8, 1, 1}, {-1, 1, 8, 5, 1}, 16));
	assert(Assist::BrakeDirection(15.0f) == -1);
	assert(Assist::BrakeDirection(-15.0f) == 1);
	assert(Assist::BrakeDirection(0.5f) == 0);
	assert(Assist::BrakeDirection(std::numeric_limits<float>::quiet_NaN()) == 0);
	assert(Assist::DefensiveHorizon(320, true, 12, false) == 600);
	assert(Assist::DefensiveHorizon(320, true, 0, true) == 600);
	assert(Assist::DefensiveHorizon(320, false, 12, true) == 320);
	assert(Assist::DefensiveHorizon(800, true, 12, true) == 800);
	assert(Assist::DefensiveHorizon(320, true, 0, false, true) == 600);
	assert(Assist::DefensiveHorizon(180, false, 0, false, true) == 180);

}
