#include "controls.h"

#include <base/color.h>
#include <engine/graphics.h>
#include <engine/shared/config.h>
#include <game/client/gameclient.h>
#include <game/client/prediction/entities/character.h>

#include <algorithm>
#include <cmath>

namespace
{
void Sector(IGraphics *pGraphics, vec2 Center, float Radius, vec2 Direction, float Degrees)
{
	const bool Full = Degrees >= 360.0f;
	const float Middle = length(Direction) < Aim::MinDistance ? 0.0f : std::atan2(Direction.y, Direction.x);
	const float Half = Degrees * Aim::PI / 360.0f;
	IGraphics::CLineItem aLines[Assist::CircleSegments + 2];
	auto Point = [&](float Angle) { return Center + vec2(std::cos(Angle), std::sin(Angle)) * Radius; };
	vec2 Previous = Point(Middle - Half);
	int Count = 0;
	if(!Full)
		aLines[Count++] = IGraphics::CLineItem(Center, Previous);
	for(int Step = 1; Step <= Assist::CircleSegments; ++Step)
	{
		const vec2 Next = Point(Middle - Half + Degrees * Aim::PI / 180.0f * Step / Assist::CircleSegments);
		aLines[Count++] = IGraphics::CLineItem(Previous, Next);
		Previous = Next;
	}
	if(!Full)
		aLines[Count++] = IGraphics::CLineItem(Center, Previous);
	pGraphics->LinesDraw(aLines, Count);
}
void Circle(IGraphics *pGraphics, vec2 Center, float Radius)
{
	Sector(pGraphics, Center, Radius, vec2(1.0f, 0.0f), 360.0f);
}
}

void CControls::RenderAssistVisuals()
{
	auto *pGame = GameClient();
	if(Client()->State() != IClient::STATE_ONLINE ||
		!pGame->m_Snap.m_pLocalCharacter || pGame->m_Snap.m_SpecInfo.m_Active)
		return;
	const int Dummy = g_Config.m_ClDummy;
	const vec2 Origin = pGame->m_LocalCharacterPos;
	Graphics()->TextureClear();
	Graphics()->LinesBegin();
	if(CompanionFreeCamera() && m_FlightView.Active())
	{
		Graphics()->SetColor(ColorRGBA(1.0f, 0.85f, 0.55f, 1.0f));
		const vec2 Center = m_FlightView.Center();
		Circle(Graphics(), Center, 7);
		const IGraphics::CLineItem Cursor[] = {{Center - vec2(16, 0), Center + vec2(16, 0)}, {Center - vec2(0, 16), Center + vec2(0, 16)}};
		Graphics()->LinesDraw(Cursor, 2);
	}
	if(g_Config.m_ClCompanion && g_Config.m_ClCompanionTargetMode && m_CompanionHasTarget)
	{
		Graphics()->SetColor(ColorRGBA(1.0f, 0.75f, 0.35f, 0.9f));
		Circle(Graphics(), m_CompanionTarget, 16.0f);
		const IGraphics::CLineItem Cross[] = {{m_CompanionTarget - vec2(24, 0), m_CompanionTarget + vec2(24, 0)}, {m_CompanionTarget - vec2(0, 24), m_CompanionTarget + vec2(0, 24)}};
		Graphics()->LinesDraw(Cross, 2);
	}

	if(!g_Config.m_ClAssistHideFov && g_Config.m_ClAimShowFov && (g_Config.m_ClAimFire || g_Config.m_ClAimHook || g_Config.m_ClLaserAim))
	{
		Graphics()->SetColor(color_cast<ColorRGBA>(ColorHSLA(g_Config.m_ClAimColor, true)));
		Sector(Graphics(), Origin, static_cast<float>(g_Config.m_ClAimRange), m_aMousePos[Dummy], static_cast<float>(g_Config.m_ClAimFov));
	}
	if(!g_Config.m_ClAssistHideFov && g_Config.m_ClAutoHammer && g_Config.m_ClHammerShowRadius)
	{
		Graphics()->SetColor(color_cast<ColorRGBA>(ColorHSLA(g_Config.m_ClHammerColor, true)));
		Sector(Graphics(), Origin, static_cast<float>(g_Config.m_ClHammerRadius), m_aMousePos[Dummy], static_cast<float>(g_Config.m_ClHammerFov));
	}
	if(g_Config.m_ClAvoidFreeze && g_Config.m_ClAvoidFreezePath && m_aAvoidPathCount[Dummy] > 1)
	{
		const bool Safe = m_aAvoidSafeTicks[Dummy] >= m_aAvoidHorizonTicks[Dummy];
		const ColorRGBA PathColor = Safe ? color_cast<ColorRGBA>(ColorHSLA(g_Config.m_ClAvoidFreezeColor, true)) : ColorRGBA(1.0f, 0.39f, 0.25f, 0.85f);
		if(m_aAvoidChanged[Dummy] && m_aAvoidBaselineCount[Dummy] > 1)
		{
			Graphics()->SetColor(ColorRGBA(1.0f, 0.24f, 0.30f, 0.4f));
			for(int Step = 1; Step < m_aAvoidBaselineCount[Dummy]; Step += 2)
			{
				const IGraphics::CLineItem Line(m_aaAvoidBaseline[Dummy][Step - 1], m_aaAvoidBaseline[Dummy][Step]);
				Graphics()->LinesDraw(&Line, 1);
			}
		}
		Graphics()->SetColor(PathColor);
		IGraphics::CLineItem aPath[Assist::MaxFreezeTicks];
		for(int Step = 1; Step < m_aAvoidPathCount[Dummy]; ++Step)
			aPath[Step - 1] = IGraphics::CLineItem(m_aaAvoidPath[Dummy][Step - 1], m_aaAvoidPath[Dummy][Step]);
		Graphics()->LinesDraw(aPath, m_aAvoidPathCount[Dummy] - 1);
		Circle(Graphics(), m_aaAvoidPath[Dummy][m_aAvoidPathCount[Dummy] - 1], 6.0f);
	}
	const ColorRGBA Accent = color_cast<ColorRGBA>(ColorHSLA(g_Config.m_ClAssistAccentColor, true));
	if(g_Config.m_ClAssistVelocity)
		if(auto *pLocal = pGame->m_PredictedWorld.GetCharacterById(pGame->m_Snap.m_LocalClientId))
		{
			const vec2 Velocity = pLocal->Core()->m_Vel;
			const float Speed = length(Velocity);
			if(Speed > 0.1f)
			{
				const vec2 Direction = Velocity / Speed;
				const vec2 End = Origin + Direction * std::min(Speed * 7.0f, 180.0f);
				const vec2 Normal(-Direction.y, Direction.x);
				Graphics()->SetColor(Accent.WithMultipliedAlpha(0.65f));
				const IGraphics::CLineItem aArrow[] = {{Origin, End}, {End, End - Direction * 8.0f + Normal * 5.0f}, {End, End - Direction * 8.0f - Normal * 5.0f}};
				Graphics()->LinesDraw(aArrow, 3);
			}
		}
	if(g_Config.m_ClAssistCrosshair)
	{
		const vec2 Cursor = Origin + m_aMousePos[Dummy];
		Graphics()->SetColor(Accent.WithMultipliedAlpha(0.8f));
		Circle(Graphics(), Cursor, 7.0f);
		const IGraphics::CLineItem aReticle[] = {{Cursor.x - 13, Cursor.y, Cursor.x - 9, Cursor.y}, {Cursor.x + 9, Cursor.y, Cursor.x + 13, Cursor.y}, {Cursor.x, Cursor.y - 13, Cursor.x, Cursor.y - 9}, {Cursor.x, Cursor.y + 9, Cursor.x, Cursor.y + 13}};
		Graphics()->LinesDraw(aReticle, 4);
	}
	const ColorRGBA Marker = color_cast<ColorRGBA>(ColorHSLA(g_Config.m_ClAssistTargetColor, true));
	for(int Id = 0; Id < MAX_CLIENTS; ++Id)
	{
		if(Id == pGame->m_Snap.m_LocalClientId || !pGame->m_Snap.m_aCharacters[Id].m_Active || pGame->IsOtherTeam(Id))
			continue;
		const vec2 Position = pGame->m_aClients[Id].m_RenderPos;
		const bool Selected = (Id == m_aAimTarget[Dummy]) || (g_Config.m_ClAutoHammer && Id == m_aHammerTarget[Dummy]) || (g_Config.m_ClLaserAim && Id == m_aLaserTarget[Dummy]);
		Graphics()->SetColor(Selected ? Marker : Marker.WithMultipliedAlpha(0.5f));
		if(Selected && g_Config.m_ClAssistShowTargets)
		{
			if(!g_Config.m_ClAssistOrbit)
				Circle(Graphics(), Position, CCharacterCore::PhysicalSize() + 4.0f);
			else
			{
				IGraphics::CLineItem aBrackets[24];
				const float Rotation = Client()->LocalTime() * 0.3f;
				const float Radius = CCharacterCore::PhysicalSize() + 7.0f;
				for(int Corner = 0; Corner < 4; ++Corner)
					for(int Segment = 0; Segment < 6; ++Segment)
					{
						const float A = Rotation + Corner * Aim::PI / 2.0f + Segment * Aim::PI / 48.0f;
						const float B = A + Aim::PI / 48.0f;
						aBrackets[Corner * 6 + Segment] = IGraphics::CLineItem(Position + vec2(std::cos(A), std::sin(A)) * Radius, Position + vec2(std::cos(B), std::sin(B)) * Radius);
					}
				Graphics()->LinesDraw(aBrackets, 24);
			}
		}
		if(g_Config.m_ClAssistBoxes)
		{
			const float Half = CCharacterCore::PhysicalSize();
			const float Left = Position.x - Half, Right = Position.x + Half;
			const float Top = Position.y - Half, Bottom = Position.y + Half;
			const float Edge = 10.0f;
			const IGraphics::CLineItem aLines[] = {{Left, Top, Left + Edge, Top}, {Left, Top, Left, Top + Edge}, {Right - Edge, Top, Right, Top}, {Right, Top, Right, Top + Edge}, {Left, Bottom, Left + Edge, Bottom}, {Left, Bottom - Edge, Left, Bottom}, {Right - Edge, Bottom, Right, Bottom}, {Right, Bottom - Edge, Right, Bottom}};
			Graphics()->LinesDraw(aLines, 8);
		}
		if(g_Config.m_ClAssistLines)
		{
			const IGraphics::CLineItem Line(Origin, Position);
			Graphics()->LinesDraw(&Line, 1);
		}
	}
	Graphics()->LinesEnd();
	Graphics()->SetColor(ColorRGBA(1.0f, 1.0f, 1.0f, 1.0f));
}
