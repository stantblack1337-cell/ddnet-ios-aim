#include <game/client/components/hook_effects.h>

#include <cassert>
#include <limits>

int main()
{
	const vec2 From(10, 20), To(450, 55);
	for(int Style = 1; Style <= 12; ++Style)
		for(int Strand : {0, 1})
		{
			assert(distance(HookEffects::StrandPoint(From, To, 0, 1, Style, 3, 70, Strand), From) < 0.001f);
			assert(distance(HookEffects::StrandPoint(From, To, 1, 1, Style, 3, 70, Strand), To) < 0.001f);
			for(int Index = 1; Index < 100; ++Index)
			{
				const float T = Index / 100.0f;
				const vec2 A = HookEffects::StrandPoint(From, To, T, 1, Style, 3, 70, Strand);
				const vec2 B = HookEffects::StrandPoint(From, To, T, 1.001f, Style, 3, 70, Strand);
				assert(distance(A, From + (To - From) * T) < 10);
				assert(distance(A, B) < 0.1f);
			}
		}
	for(int Step = 0; Step <= 100; ++Step)
		for(int Z = -1; Z <= 1; ++Z)
		{
			const vec2 P = HookEffects::ImpactProjection(From, vec3(1.5f, -1.5f, Z), 64, Step / 100.0f);
			assert(std::isfinite(P.x) && std::isfinite(P.y));
			assert(distance(P, From) < 214);
		}
	assert(length(HookEffects::ImpactProjection({}, vec3(1, 0, -1), 30, 0.5f)) > length(HookEffects::ImpactProjection({}, vec3(1, 0, 1), 30, 0.5f)));
	assert(HookEffects::ImpactProjection(From, vec3(1, 0, 0), std::numeric_limits<float>::quiet_NaN(), 0.5f) == From);
	HookEffects::CWallImpact Impact;
	Impact.Observe(true, true, 10, To, 1);
	assert(Impact.m_Start < 0); // Attaching mid-session must not manufacture a burst.
	Impact.Observe(true, false, 11, To, 1.1f);
	Impact.Observe(true, true, 12, To, 1.2f);
	assert(Impact.m_Start == 1.2f);
	Impact.Observe(true, true, 13, To, 1.3f);
	assert(Impact.m_Start == 1.2f);
	Impact.Observe(false, false, 14, To, 1.4f);
	assert(!Impact.m_Initialized && Impact.m_Start < 0);
	Impact.Observe(true, false, 15, To, 1.5f);
	Impact.Observe(true, true, 14, To, 1.6f);
	assert(!Impact.m_Initialized);
	Impact.Observe(true, false, 20, To, 2.0f, 0);
	Impact.Observe(true, true, 21, To, 2.1f, 1);
	Impact.Observe(true, true, 22, To, 2.2f, 15);
	assert(Impact.m_Start == 2.1f);
	Impact.Observe(true, true, 23, To, 2.3f, 1);
	assert(Impact.m_Start == 2.3f);
	assert(HookEffects::StrandPoint(From, From, 0.5f, 1, 4, 3, 70, 0) == From);
	assert(HookEffects::StrandPoint(From, To, 0.5f, std::numeric_limits<float>::quiet_NaN(), 4, 3, 70, 0) == From);
}
