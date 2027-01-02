#ifndef GAME_CLIENT_COMPONENTS_COSMETIC_EFFECTS_H
#define GAME_CLIENT_COMPONENTS_COSMETIC_EFFECTS_H
#include "cosmetic_math.h"

#include <base/color.h>
class IGraphics;
namespace CosmeticEffects
{
	void RenderTrail(IGraphics *pGraphics, const Cosmetics::CTrail &Trail, float Now, float Lifetime, int Style, float Width, ColorRGBA Tint);
}
#endif
