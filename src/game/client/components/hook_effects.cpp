#include "hook_effects.h"

#include <engine/graphics.h>

#include <algorithm>
#include <cmath>

ColorRGBA HookEffects::ChainColor(ColorRGBA Base, float Time, int Style, float Speed)
{
	if(Style == 2 && std::isfinite(Time))
		return color_cast<ColorRGBA>(ColorHSLA(std::fmod(Time * Speed * 0.0015f, 1.0f), 0.78f, 0.64f)).WithAlpha(Base.a);
	return Base;
}

void HookEffects::Render(IGraphics *pGraphics, vec2 From, vec2 To, ColorRGBA Color, float Time, int Style, float Width, float Speed)
{
	const vec2 Delta = To - From;
	const float Length = length(Delta);
	if(!std::isfinite(Length) || !std::isfinite(Time) || Length < 0.01f || Color.a <= 0.0f)
		return;
	const vec2 Direction = Delta / Length;
	const vec2 Normal(-Direction.y, Direction.x);
	const float HalfWidth = std::clamp(Width, 1.0f, 10.0f) * 0.5f;
	auto Ribbon = [&](vec2 Start, vec2 End, float Half, ColorRGBA Tint) {
		const vec2 A = Start - Normal * Half, B = Start + Normal * Half;
		const vec2 C = End - Normal * Half, D = End + Normal * Half;
		const IGraphics::CFreeformItem Quad(A.x, A.y, B.x, B.y, C.x, C.y, D.x, D.y);
		pGraphics->SetColor(Tint);
		pGraphics->QuadsDrawFreeform(&Quad, 1);
	};
	pGraphics->TextureClear();
	pGraphics->QuadsSetRotation(0.0f);
	pGraphics->QuadsBegin();
	Ribbon(From, To, HalfWidth * 3.0f, Color.WithMultipliedAlpha(0.07f));
	Ribbon(From, To, HalfWidth * 1.8f, Color.WithMultipliedAlpha(0.16f));
	Ribbon(From, To, HalfWidth * 0.6f, Color.WithMultipliedAlpha(0.7f));
	if(Speed > 0.0f)
	{
		const float Spacing = std::max(40.0f, Length / MaxPulses);
		const float Phase = std::fmod(Time * Speed * 1.8f, Spacing);
		for(int Index = 0; Index < MaxPulses; ++Index)
		{
			const float Start = Phase + Index * Spacing;
			if(Start >= Length)
				break;
			const float End = std::min(Start + (Style == 3 ? 17.0f : 7.0f), Length);
			Ribbon(From + Direction * Start, From + Direction * End, HalfWidth * 0.65f,
				ColorRGBA(1.0f, 0.88f, 0.91f, Color.a * 0.85f));
		}
	}
	pGraphics->QuadsEnd();
	pGraphics->LinesBegin();
	pGraphics->SetColor(Color.WithMultipliedAlpha(0.7f));
	IGraphics::CLineItem aRing[RingSegments];
	const float Radius = 9.0f + (Style == 3 ? 2.0f * std::sin(Time * Speed * 0.06f) : 0.0f);
	for(int Index = 0; Index < RingSegments; ++Index)
	{
		const float A = Index * 2.0f * pi / RingSegments;
		const float B = (Index + 1) * 2.0f * pi / RingSegments;
		aRing[Index] = IGraphics::CLineItem(To + vec2(std::cos(A), std::sin(A)) * Radius, To + vec2(std::cos(B), std::sin(B)) * Radius);
	}
	pGraphics->LinesDraw(aRing, RingSegments);
	pGraphics->LinesEnd();
	pGraphics->SetColor(ColorRGBA(1, 1, 1, 1));
}
