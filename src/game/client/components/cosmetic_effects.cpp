#include "cosmetic_effects.h"

#include "effects.h"

#include <engine/graphics.h>
#include <engine/shared/config.h>

#include <game/client/gameclient.h>

namespace
{
	constexpr float Tau = 6.28318530718f;
	void Stroke(IGraphics *pGraphics, vec2 From, vec2 To, float Width)
	{
		const vec2 Delta = To - From;
		const float Distance = length(Delta);
		if(Distance < 0.01f)
			return;
		const vec2 N(-Delta.y / Distance * Width, Delta.x / Distance * Width);
		const vec2 A = From - N, B = From + N, C = To - N, D = To + N;
		IGraphics::CFreeformItem Quad(A.x, A.y, B.x, B.y, C.x, C.y, D.x, D.y);
		pGraphics->QuadsDrawFreeform(&Quad, 1);
	}
	void Diamond(IGraphics *pGraphics, vec2 P, float Radius)
	{
		IGraphics::CFreeformItem Quad(P.x, P.y - Radius, P.x + Radius, P.y, P.x - Radius, P.y, P.x, P.y + Radius);
		pGraphics->QuadsDrawFreeform(&Quad, 1);
	}
}
void CosmeticEffects::RenderTrail(IGraphics *pGraphics, const Cosmetics::CTrail &Trail, float Now, float Lifetime, int Style, float Width, ColorRGBA Tint)
{
	pGraphics->TextureClear();
	pGraphics->QuadsBegin();
	for(int I = 1; I < Trail.m_Count; ++I)
	{
		const float Fade = std::clamp(1.0f - (Now - Trail.m_aPoints[I].m_Time) / std::max(0.01f, Lifetime), 0.0f, 1.0f);
		if(Fade <= 0)
			continue;
		const vec2 A = Trail.m_aPoints[I - 1].m_Pos, B = Trail.m_aPoints[I].m_Pos;
		const float Phase = Trail.m_aPoints[I].m_Time * 12.0f;
		ColorRGBA Color = Tint;
		if(Style == 6)
			Color = color_cast<ColorRGBA>(ColorHSLA(std::fmod(Trail.m_aPoints[I].m_Time * 0.35f, 1.0f), 0.85f, 0.65f, Tint.a));
		Color.a *= Fade * Fade;
		pGraphics->SetColor(Color.WithMultipliedAlpha(0.13f));
		if(Style == 0 || Style == 6)
			Stroke(pGraphics, A, B, Width * Fade * 1.7f);
		pGraphics->SetColor(Color);
		switch(Style)
		{
		case 1:
			for(float Sign : {-1.0f, 1.0f})
				Stroke(pGraphics, A + vec2(0, std::sin(Phase - 0.18f) * Width * Sign), B + vec2(0, std::sin(Phase) * Width * Sign), std::max(0.6f, Width * 0.17f * Fade));
			break;
		case 2:
			if(I % 3 == 0)
			{
				Stroke(pGraphics, B - vec2(Width * Fade, 0), B + vec2(Width * Fade, 0), 0.8f);
				Stroke(pGraphics, B - vec2(0, Width * Fade), B + vec2(0, Width * Fade), 0.8f);
			}
			break;
		case 3:
			Stroke(pGraphics, B, B + vec2(std::sin(Phase * 3) * Width * 2, -Width * 2) * (1 - Fade), std::max(0.5f, Fade * 1.3f));
			break;
		case 4:
			Stroke(pGraphics, A + vec2(0, std::sin(Phase - 0.2f) * Width), B + vec2(0, std::sin(Phase) * Width), std::max(0.5f, Width * 0.25f * Fade));
			break;
		case 5:
			if(I % 2 == 0)
				Diamond(pGraphics, B, Width * Fade);
			break;
		case 7:
			if(I % 3 == 0)
				for(int K = 0; K < 12; ++K)
				{
					const float Angle = K * Tau / 12 + Now * 2;
					Stroke(pGraphics, B + direction(Angle) * Width * Fade, B + direction(Angle + Tau / 12) * Width * Fade, 0.6f);
				}
			break;
		default:
			Stroke(pGraphics, A, B, std::max(0.5f, Width * Fade * 0.45f));
			pGraphics->SetColor(ColorRGBA(1, 1, 1, Color.a * 0.7f));
			Stroke(pGraphics, A, B, std::max(0.3f, Width * Fade * 0.1f));
		}
	}
	pGraphics->QuadsEnd();
}
void CEffects::MovementTrail(vec2 Pos, int Owner, bool Paused)
{
	if(!g_Config.m_ClCosmeticTrail || Owner != m_TrailOwner || m_TrailStyle != g_Config.m_ClCosmeticTrailStyle)
		m_Trail.Reset();
	m_TrailOwner = Owner;
	m_TrailStyle = g_Config.m_ClCosmeticTrailStyle;
	if(!g_Config.m_ClCosmeticTrail)
		return;
	const float Now = Client()->LocalTime(), Lifetime = g_Config.m_ClCosmeticTrailTime / 1000.0f;
	if(!Paused)
		m_Trail.Update(Pos, Now, Lifetime);
	const auto Tint = color_cast<ColorRGBA>(ColorHSLA(g_Config.m_ClCosmeticColor, true)).WithMultipliedAlpha(g_Config.m_ClCosmeticTrailAlpha / 100.0f);
	CosmeticEffects::RenderTrail(Graphics(), m_Trail, Now, Lifetime, g_Config.m_ClCosmeticTrailStyle, g_Config.m_ClCosmeticTrailSize, Tint);
}
