#include "hook_effects.h"

#include <engine/graphics.h>

#include <algorithm>
#include <cmath>

ColorRGBA HookEffects::ChainColor(ColorRGBA Base, float Time, int Style, float Speed)
{
	if(std::isfinite(Time) && Style > 0)
	{
		const float Hues[] = {0.0f, 0.75f, 0.58f, 0.10f, 0.46f, 0.87f, 0.68f, 0.15f, 0.78f, 0.53f, 0.91f, 0.04f, 0.64f};
		const float Hue = Hues[std::clamp(Style, 1, 12)] + 0.025f * std::sin(Time * Speed * 0.005f);
		const auto Palette = color_cast<ColorRGBA>(ColorHSLA(Hue, 0.72f, 0.67f));
		return ColorRGBA(mix(Base.r, Palette.r, 0.65f), mix(Base.g, Palette.g, 0.65f), mix(Base.b, Palette.b, 0.65f), Base.a);
	}
	return Base;
}

void HookEffects::Render(IGraphics *pGraphics, vec2 From, vec2 To, ColorRGBA Color, float Time, int Style, float Width, float Speed)
{
	const vec2 Delta = To - From;
	const float Length = length(Delta);
	if(!std::isfinite(Length) || !std::isfinite(Time) || Length < 0.01f || Color.a <= 0.0f)
		return;

	const float HalfWidth = std::clamp(Width, 1.0f, 10.0f) * 0.5f;
	auto Ribbon = [&](vec2 Start, vec2 End, float Half, ColorRGBA Tint) {
		const vec2 Segment = End - Start;
		const float Span = length(Segment);
		if(Span < 0.0001f)
			return;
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
	if(Style > 0)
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
	pGraphics->QuadsEnd();
	pGraphics->LinesBegin();
	pGraphics->SetColor(Color.WithMultipliedAlpha(0.7f));
	IGraphics::CLineItem aRing[RingSegments];
	const float Radius = (Style > 0 ? 12.0f : 9.0f) + (Style == 3 ? 2.0f * std::sin(Time * Speed * 0.06f) : 0.0f);
	for(int Index = 0; Index < RingSegments; ++Index)
	{
		const float A = Index * 2.0f * pi / RingSegments;
		const float B = (Index + 1) * 2.0f * pi / RingSegments;
		aRing[Index] = IGraphics::CLineItem(To + vec2(std::cos(A), std::sin(A)) * Radius, To + vec2(std::cos(B), std::sin(B)) * Radius);
	}
	pGraphics->LinesDraw(aRing, RingSegments);
	if(Style > 0)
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

namespace
{
	// Perspective projection keeps the rear half dimmer and smaller than the foreground.
	void RenderVolume(IGraphics *pGraphics, vec2 Pos, ColorRGBA Color, float T, float Radius, int Mode)
	{
		const float Fade = std::sqrt(1.0f - T);
		auto Project = [&](float X, float Y, float Z) {
			return HookEffects::ImpactProjection(Pos, vec3(X, Y, Z), Radius, T);
		};
		auto Glow = [&](vec2 P, float R, float Alpha, bool White) {
			for(int Layer = 3; Layer > 0; --Layer)
			{
				pGraphics->SetColor(Color.WithMultipliedAlpha(Alpha * 0.14f));
				pGraphics->DrawCircle(P.x, P.y, R * (Layer + 1), 16);
			}
			pGraphics->SetColor(White ? ColorRGBA(0.94f, 0.98f, 1.0f, Color.a * Alpha) : Color.WithMultipliedAlpha(Alpha));
			pGraphics->DrawCircle(P.x, P.y, R, 12);
		};
		pGraphics->BlendAdditive();
		pGraphics->TextureClear();
		pGraphics->QuadsSetRotation(0);
		pGraphics->QuadsBegin();
		Glow(Pos, Radius * (0.08f + 0.13f * (1.0f - T)), Fade, true);
		// Draw rear particles before front particles for depth-correct translucent layering.
		for(int Half = 0; Half < 2; ++Half)
			for(int Index = 0; Index < 48; ++Index)
			{
				const float Seed = (Index + 0.5f) / 48.0f;
				const float Latitude = 1.0f - 2.0f * Seed;
				const float Angle = Index * 2.39996323f + T * (Mode == 8 ? 7.0f : 2.0f);
				const float Span = std::sqrt(std::max(0.0f, 1.0f - Latitude * Latitude));
				float X = std::cos(Angle) * Span, Y = Latitude, Z = std::sin(Angle) * Span;
				if(Mode == 8)
				{
					Y *= 0.36f;
					X *= 1.25f;
				}
				if(Mode == 9)
				{
					X *= 0.55f + 0.65f * std::abs(std::sin(Angle * 3));
					Y *= 1.2f;
				}
				if((Z < 0.0f) != (Half == 1))
					continue;
				const vec2 P = Project(X, Y, Z);
				const float Light = Fade * (0.55f - 0.35f * Z);
				const float Dot = (1.2f + Radius * 0.027f) * (1.0f - 0.3f * Z);
				Glow(P, Dot, Light, Mode != 7);
				if(Mode == 7)
				{
					const vec2 Axis = vec2(std::cos(Angle), std::sin(Angle)) * Dot * 3.5f;
					const vec2 Side(-Axis.y * 0.35f, Axis.x * 0.35f);
					const vec2 A = P - Axis, B = P + Side, C = P + Axis, D = P - Side;
					IGraphics::CFreeformItem Face(A.x, A.y, B.x, B.y, C.x, C.y, C.x, C.y);
					pGraphics->SetColor(Color.WithMultipliedAlpha(Light));
					pGraphics->QuadsDrawFreeform(&Face, 1);
					Face = IGraphics::CFreeformItem(A.x, A.y, C.x, C.y, D.x, D.y, D.x, D.y);
					pGraphics->SetColor(ColorRGBA(0.9f, 0.96f, 1.0f, Color.a * Light));
					pGraphics->QuadsDrawFreeform(&Face, 1);
				}
			}

		auto Stroke = [&](vec2 A, vec2 B, float Width, float Alpha) {
			const vec2 Delta = B - A;
			const float Span = length(Delta);
			if(Span < 0.0001f)
				return;
			const vec2 N(-Delta.y / Span * Width, Delta.x / Span * Width);
			const vec2 P = A - N, Q = A + N, R = B - N, S = B + N;
			const IGraphics::CFreeformItem Quad(P.x, P.y, Q.x, Q.y, R.x, R.y, S.x, S.y);
			pGraphics->SetColor(Color.WithMultipliedAlpha(Alpha));
			pGraphics->QuadsDrawFreeform(&Quad, 1);
		};
		const int Orbits = Mode == 7 ? 1 : Mode == 9 ? 8 :
							       3;
		for(int Orbit = 0; Orbit < Orbits; ++Orbit)
			for(int Index = 0; Index < 64; ++Index)
			{
				auto Point = [&](int I) {
					const float A = I * 2.0f * pi / 64.0f + T * 2.0f;
					const float Tilt = Orbit * pi / 3.0f + 0.35f;
					if(Mode == 9)
					{
						const float Petal = Orbit * 2.0f * pi / 8.0f + T;
						const float Along = 0.6f + 0.6f * std::cos(A);
						const float Across = std::sin(A) * 0.19f;
						return Project(std::cos(Petal) * Along - std::sin(Petal) * Across, std::sin(Petal) * Along + std::cos(Petal) * Across, std::sin(A + Petal) * 0.5f);
					}
					const float X = std::cos(A), Y = std::sin(A) * std::cos(Tilt), Z = std::sin(A) * std::sin(Tilt);
					return Project(X, Y, Z);
				};
				const vec2 A = Point(Index), B = Point(Index + 1);
				const float Width = Mode == 8 ? 0.9f : 0.55f;
				Stroke(A, B, Width * 4, Fade * 0.12f);
				Stroke(A, B, Width, Fade * 0.85f);
			}
		pGraphics->QuadsEnd();
		pGraphics->BlendNormal();
		pGraphics->SetColor(ColorRGBA(1, 1, 1, 1));
	}

}

void HookEffects::RenderImpact(IGraphics *pGraphics, vec2 Pos, ColorRGBA Color, float Age, int Style, float Size, float Duration, int Mode)
{
	if(!std::isfinite(Age) || !std::isfinite(Size) || !std::isfinite(Duration) || Duration <= 0 || Age < 0 || Age >= Duration || Style < 0 || Style > 12 || Mode < 0 || Mode > 9)
		return;
	if(Mode >= 6)
	{
		RenderVolume(pGraphics, Pos, Color, Age / Duration, std::clamp(Size, 8.0f, 64.0f), Mode);
		return;
	}
	Style = std::max(Style, 1);
	const int Animation = Mode > 0 ? (Mode == 1 ? 5 : Mode == 2 ? 7 :
						  Mode == 3         ? 10 :
						  Mode == 4         ? 8 :
								      9) :
					 Style;
	const float T = Age / Duration;
	const float Fade = (1.0f - T) * (1.0f - T);
	const float Radius = std::clamp(Size, 8.0f, 64.0f);
	pGraphics->TextureClear();
	pGraphics->QuadsSetRotation(0);
	pGraphics->QuadsBegin();
	// Every theme has its own bounded particle trajectory, rather than a recolored ring.
	for(int Index = 0; Index < 24; ++Index)
	{
		const float Seed = Index / 24.0f;
		float Angle = Seed * 2.0f * pi;
		float R = Radius * std::sqrt(T) * (0.45f + 0.55f * std::sin(Index * 17.0f) * std::sin(Index * 17.0f));
		vec2 Scale(1, 1);
		switch(Animation)
		{
		case 1:
			Angle += T * 1.4f;
			Scale = vec2(1.0f, 0.7f);
			break;
		case 2:
			Angle += T * 5.0f;
			R = Radius * (0.35f + T * 0.5f);
			Scale = vec2(1, 0.4f);
			break;
		case 3:
			Angle = -pi * 0.5f + (Seed - 0.5f) * 1.2f;
			R *= 1.8f;
			break;
		case 4:
			Scale = vec2(1, 0.3f + 0.6f * std::sin(Seed * pi));
			Angle += std::sin(T * 5.0f + Seed * 6.0f);
			break;
		case 5: R = Radius * T; break;
		case 6:
			Angle += T * 7.0f + Seed * 5.0f;
			R *= Seed;
			break;
		case 7: R *= Index % 2 ? 1.25f : 0.55f; break;
		case 9:
			Angle += std::sin(Seed * 37.0f + T * 15.0f) * 0.25f;
			R = Radius * (0.3f + Seed * 0.7f) * std::sqrt(T);
			break;
		case 10:
			Angle += T * 2.0f;
			R = Radius * (Index % 3 == 0 ? 1.0f : 0.55f) * (0.4f + T * 0.6f);
			break;
		case 11:
			Angle = -pi * 0.5f + Seed * pi;
			R *= 1.6f;
			Scale = vec2(0.7f, 1);
			break;
		case 12:
			Angle += T * 9.0f;
			R = Radius * (0.25f + Seed * 0.75f) * std::sin(T * pi);
			break;
		case 8:
			Angle += T * 8.0f;
			R = Radius * (1.0f - T) * (0.3f + Seed * 0.7f);
			Scale = vec2(1, 0.55f);
			break;
		}
		const vec2 P = Pos + vec2(std::cos(Angle) * Scale.x, std::sin(Angle) * Scale.y) * R;
		const float Dot = (Animation == 1 || Animation == 4 ? 3.2f : 1.6f) * (1.0f - T) + 0.3f;
		pGraphics->SetColor(Color.WithMultipliedAlpha(Fade * 0.16f));
		pGraphics->DrawCircle(P.x, P.y, Dot * 2.8f, 8);
		pGraphics->SetColor(Color.WithMultipliedAlpha(Fade));
		pGraphics->DrawCircle(P.x, P.y, Dot, 8);
	}
	pGraphics->QuadsEnd();
	pGraphics->LinesBegin();
	pGraphics->SetColor(Color.WithMultipliedAlpha(Fade * 0.7f));
	IGraphics::CLineItem aLines[RingSegments];
	for(int Index = 0; Index < RingSegments; ++Index)
	{
		const float A = Index * 2.0f * pi / RingSegments;
		const float B = (Index + 1) * 2.0f * pi / RingSegments;
		const float R = Radius * (Animation == 8 ? 1.0f - T : T);
		const float Y = Animation == 2 || Animation == 8 ? 0.4f : 1.0f;
		if(Animation == 9)
		{
			const float Jitter = 0.65f + 0.35f * std::sin(Index * 13.0f + T * 25.0f);
			aLines[Index] = IGraphics::CLineItem(Pos + vec2(std::cos(A), std::sin(A)) * R * Jitter, Pos + vec2(std::cos(B), std::sin(B)) * R);
			continue;
		}
		if(Animation == 10)
		{
			const float Step = 2.0f * pi / 6.0f;
			const float Start = std::floor(Index / (RingSegments / 6.0f)) * Step + T;
			aLines[Index] = IGraphics::CLineItem(Pos + vec2(std::cos(Start), std::sin(Start)) * R, Pos + vec2(std::cos(Start + Step * 2), std::sin(Start + Step * 2)) * R);
			continue;
		}
		aLines[Index] = IGraphics::CLineItem(Pos + vec2(std::cos(A), std::sin(A) * Y) * R, Pos + vec2(std::cos(B), std::sin(B) * Y) * R);
	}
	pGraphics->LinesDraw(aLines, RingSegments);
	pGraphics->LinesEnd();
	pGraphics->SetColor(ColorRGBA(1, 1, 1, 1));
}
