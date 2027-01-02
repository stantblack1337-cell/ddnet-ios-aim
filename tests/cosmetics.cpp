#include <game/client/components/cosmetic_math.h>

#include <cassert>
#include <cmath>
int main()
{
	Cosmetics::CCursor A, B;
	A.Update(vec2(0, 0), 0, 50);
	B.Update(vec2(0, 0), 0, 50);
	vec2 P{}, Q{};
	for(int I = 0; I < 60; ++I)
		P = A.Update(vec2(100, 50), 1.0f / 60, 50);
	for(int I = 0; I < 120; ++I)
		Q = B.Update(vec2(100, 50), 1.0f / 120, 50);
	assert(distance(P, Q) < 0.001f);
	assert(A.Update(vec2(200, 100), 0.016f, 0) == vec2(200, 100));
	assert(A.Update(vec2(2000, 100), 0.016f, 50) == vec2(2000, 100));
	A.Reset();
	assert(A.Update(vec2(30, 40), 0.016f, 50) == vec2(30, 40));
	Cosmetics::CTrail Trail;
	for(int I = 0; I < 400; ++I)
		Trail.Update(vec2(I * 4, 0), I * 0.02f, 10);
	assert(Trail.m_Count == Cosmetics::CTrail::Capacity);
	Trail.Update(vec2(1596, 0), 10, 0.2f);
	assert(Trail.m_Count == 1);
	Trail.Update(vec2(3000, 0), 10.02f, 1);
	assert(Trail.m_Count == 1);
	Trail.Update(vec2(3004, 0), 1, 1);
	assert(Trail.m_Count == 1);
	Trail.Reset();
	assert(Trail.m_Count == 0);
}
