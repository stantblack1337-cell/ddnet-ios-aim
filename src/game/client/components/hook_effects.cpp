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

	const float HalfWidth = std::clamp(Width, 1.0f, 10.0f) * 0.5f;
	auto Ribbon = [&](vec2 Start, vec2 End, float Half, ColorRGBA Tint) {
		const vec2 Segment = End - Start;
		const float Span = length(Segment);
		if(Span < 0.0001f) return;
		const vec2 Normal(-Segment.y / Span, Segment.x / Span);
		const vec2 A = Start - Normal * Half, B = Start + Normal * Half;
		const vec2 C = End - Normal * Half, D = End + Normal * Half;
		const IGraphics::CFreeformItem Quad(A.x, A.y, B.x, B.y, C.x, C.y, D.x, D.y);
		pGraphics->SetColor(Tint);
		pGraphics->QuadsDrawFreeform(&Quad, 1);
	};
	pGraphics->TextureClear();
	pGraphics->QuadsSetRotation(0.0f);
	pGraphics->QuadsBegin();
	if(Style >= 4)
	{
		for(int Strand = 0; Strand < 2; ++Strand)
		{
			vec2 Previous = From;
			for(int Index = 1; Index <= CurveSegments; ++Index)
			{
				const float T = static_cast<float>(Index) / CurveSegments;
				const vec2 Next = StrandPoint(From, To, T, Time, Style, Width, Speed, Strand);
				const float Shimmer = 0.5f + 0.5f * std::sin(T * 14.0f - Time * Speed * 0.025f + Strand * pi);
				const float Blend = Shimmer * (Strand ? 0.65f : 0.3f);
				const ColorRGBA Tint(mix(Color.r, 0.85f, Blend), mix(Color.g, 0.92f, Blend), mix(Color.b, 1.0f, Blend), Color.a);
				const float Taper = 0.4f + 0.6f * std::sin(T * pi);
				Ribbon(Previous, Next, HalfWidth * 3.0f * Taper, Tint.WithMultipliedAlpha(0.045f));
				Ribbon(Previous, Next, HalfWidth * 1.7f * Taper, Tint.WithMultipliedAlpha(0.13f));
				Ribbon(Previous, Next, HalfWidth * 0.38f * Taper, Tint.WithMultipliedAlpha(Strand ? 0.6f : 0.9f));
				Previous = Next;
			}
		}
		// Wrapped travelling glints fade at both ends instead of popping into view.
		for(int Index = 0; Index < 6; ++Index)
		{
			const float T = std::fmod(Index / 6.0f + Time * Speed * 0.0009f, 1.0f);
			const vec2 Point = StrandPoint(From, To, T, Time, Style, Width, Speed, Index % 2);
			pGraphics->SetColor(Color.WithMultipliedAlpha(0.35f * std::sin(T * pi)));
			pGraphics->DrawCircle(Point.x, Point.y, HalfWidth * 1.8f, 12);
			pGraphics->SetColor(ColorRGBA(0.9f, 0.92f, 1.0f, Color.a * std::sin(T * pi)));
			pGraphics->DrawCircle(Point.x, Point.y, HalfWidth * 0.5f, 8);
		}
	}
	else
	{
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
	}
	pGraphics->QuadsEnd();
	pGraphics->LinesBegin();
	pGraphics->SetColor(Color.WithMultipliedAlpha(0.7f));
	IGraphics::CLineItem aRing[RingSegments];
	const float Radius = (Style >= 4 ? 12.0f : 9.0f) + (Style == 3 ? 2.0f * std::sin(Time * Speed * 0.06f) : 0.0f);
	for(int Index = 0; Index < RingSegments; ++Index)
	{
		const float A = Index * 2.0f * pi / RingSegments;
		const float B = (Index + 1) * 2.0f * pi / RingSegments;
		aRing[Index] = IGraphics::CLineItem(To + vec2(std::cos(A), std::sin(A)) * Radius, To + vec2(std::cos(B), std::sin(B)) * Radius);
	}
	pGraphics->LinesDraw(aRing, RingSegments);
	if(Style >= 4)
	{
		const float Phase = Time * Speed * 0.02f;
		IGraphics::CLineItem aArcs[RingSegments];
		for(int Index = 0; Index < RingSegments; ++Index)
		{
			const float A = Index * 4.0f * pi / RingSegments + Phase;
			const float B = A + pi / RingSegments;
			const float R = Radius + 3.0f + 1.5f * std::sin(Phase);
			aArcs[Index] = IGraphics::CLineItem(To + vec2(std::cos(A), std::sin(A)) * R, To + vec2(std::cos(B), std::sin(B)) * R);
		}
		pGraphics->SetColor(Color.WithMultipliedAlpha(0.3f));
		pGraphics->LinesDraw(aArcs, RingSegments);
	}
	pGraphics->LinesEnd();
	pGraphics->SetColor(ColorRGBA(1, 1, 1, 1));
}
