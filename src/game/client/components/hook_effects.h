#ifndef GAME_CLIENT_COMPONENTS_HOOK_EFFECTS_H
#define GAME_CLIENT_COMPONENTS_HOOK_EFFECTS_H

#include <base/color.h>
#include <base/vmath.h>

class IGraphics;
namespace HookEffects
{
constexpr int MaxPulses = 12;
constexpr int RingSegments = 32;
ColorRGBA ChainColor(ColorRGBA Base, float Time, int Style, float Speed);
void Render(IGraphics *pGraphics, vec2 From, vec2 To, ColorRGBA Color, float Time, int Style, float Width, float Speed);
}
#endif
