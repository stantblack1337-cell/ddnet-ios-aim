#include <game/client/components/hammer_helpers.h>

#include <cassert>
#include <limits>

int main()
{
	constexpr int Mask = 63;
	Assist::CFireComposer Fire;
	Fire.Begin(0, Mask);
	Fire.Pulse(Mask);
	assert(Fire.Counter() == 1);
	Fire.Begin(1, Mask); // A manual press arrives while the automatic press is held.
	assert(Fire.Counter() == 3);
	Fire.Pulse(Mask); // Repeat while manual fire stays held: release + press.
	assert(Fire.Counter() == 5);
	Fire.Begin(2, Mask);
	assert(Fire.Counter() == 6);
	Fire.Pulse(Mask);
	assert(Fire.Counter() == 7);
	Fire.Begin(2, Mask); // No new target / feature disabled: release automatic fire.
	assert(Fire.Counter() == 8);
	Fire.Reset(62);
	Fire.Begin(63, Mask);
	Fire.Pulse(Mask);
	assert(Fire.Counter() == 1);
	Fire.Begin(0, Mask);
	assert(Fire.Counter() == 2);
	for(int Initial = 0; Initial <= Mask; ++Initial)
	{
		Fire.Reset(Initial);
		int Manual = Initial;
		for(int Frame = 0; Frame < 200; ++Frame)
		{
			if(Frame % 7 == 0)
				Manual = (Manual + 1) & Mask;
			Fire.Begin(Manual, Mask);
			assert((Fire.Counter() & 1) == (Manual & 1));
			if(Frame % 3 == 0)
			{
				const int Before = Fire.Counter();
				Fire.Pulse(Mask);
				assert((Fire.Counter() & 1) == 1);
				assert(((Fire.Counter() - Before) & Mask) == ((Before & 1) ? 2 : 1));
			}
		}
		Fire.Begin(Manual, Mask);
		assert((Fire.Counter() & 1) == (Manual & 1));
	}

	// Switching ownership must emit at most one edge, never a modulo counter burst.
	for(int Previous = 0; Previous <= Mask; ++Previous)
		for(int Raw = 0; Raw <= Mask; ++Raw)
		{
			Fire.Rebase(0, Previous, false, Mask);
			assert(((Fire.Counter() - Previous) & Mask) == (Previous & 1));
			const int Released = Fire.Counter();
			Fire.Begin(0, Mask);
			assert(Fire.Counter() == Released);
			Fire.Pulse(Mask);
			const int AutoPressed = Fire.Counter();
			Fire.Rebase(Raw, AutoPressed, (Raw & 1) != 0, Mask);
			assert(((Fire.Counter() - AutoPressed) & Mask) <= 1);
			assert((Fire.Counter() & 1) == (Raw & 1));
			const int Before = Fire.Counter();
			Fire.Begin(Raw, Mask);
			assert(Fire.Counter() == Before);
		}

	// A rescue shot replaces a combat pulse that has not been sent yet.
	for(int Last = 0; Last <= Mask; ++Last)
		for(int Raw = 0; Raw <= Mask; ++Raw)
		{
			Fire.Reset(Last);
			Fire.Begin(Raw, Mask);
			Fire.Pulse(Mask);
			Fire.Rebase(Raw, Last, false, Mask);
			Fire.Pulse(Mask);
			int presses = 0;
			for(int Count = (Last + 1) & Mask; Count != ((Fire.Counter() + 1) & Mask); Count = (Count + 1) & Mask)
				presses += (Count & 1);
			assert(presses == 1);
			const int Rescue = Fire.Counter();
			Fire.Rebase(Raw, Rescue, false, Mask);
			assert(((Fire.Counter() - Rescue) & Mask) <= 1);
		}
	vec2 Direction;
	const vec2 Origin(123.0f, -87.0f);
	for(int Angle = 0; Angle < 360; ++Angle)
	{
		const float Radians = Angle * Aim::PI / 180.0f;
		const vec2 Unit(std::cos(Radians), std::sin(Radians));
		assert(Assist::HammerTarget(Origin, Origin + Unit * 60.0f, 60.1f, 28.0f, Direction));
		assert(dot(Direction, Unit) > 0.999f);
		assert(!Assist::HammerTarget(Origin, Origin + Unit * 64.0f, 100.0f, 28.0f, Direction));
		assert(!Assist::HammerTarget(Origin, Origin + Unit * 40.0f, 30.0f, 28.0f, Direction));
	}
	assert(Assist::HammerTarget(Origin, Origin, 60.0f, 28.0f, Direction));
	assert(!Assist::HammerTarget(Origin, Origin + vec2(63.0f, 0.0f), 63.0f, 28.0f, Direction));
	assert(!Assist::HammerTarget(Origin, Origin, -1.0f, 28.0f, Direction));
	assert(!Assist::HammerTarget(Origin, vec2(std::numeric_limits<float>::quiet_NaN(), 0.0f), 60.0f, 28.0f, Direction));
}
