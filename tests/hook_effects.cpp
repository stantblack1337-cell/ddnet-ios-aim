#include <game/client/components/hook_effects.h>
#include <cassert>
#include <limits>

int main()
{
	const vec2 From(10, 20), To(450, 55);
	for(int Style : {4, 5})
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
	assert(HookEffects::StrandPoint(From, From, 0.5f, 1, 4, 3, 70, 0) == From);
	assert(HookEffects::StrandPoint(From, To, 0.5f, std::numeric_limits<float>::quiet_NaN(), 4, 3, 70, 0) == From);
}
