#include "controls.h"

#include <base/color.h>
#include <engine/graphics.h>
#include <engine/shared/config.h>
#include <game/client/gameclient.h>

#include <cmath>

namespace
{
void Circle(IGraphics *pGraphics, vec2 Center, float Radius)
{
	IGraphics::CLineItem aLines[Assist::CircleSegments];
	for(int Step = 0; Step < Assist::CircleSegments; ++Step)
	{
		const float Start = 2.0f * Aim::PI * Step / Assist::CircleSegments;
		const float End = 2.0f * Aim::PI * (Step + 1) / Assist::CircleSegments;
		aLines[Step] = IGraphics::CLineItem(Center + vec2(std::cos(Start), std::sin(Start)) * Radius, Center + vec2(std::cos(End), std::sin(End)) * Radius);
	}
	pGraphics->LinesDraw(aLines, Assist::CircleSegments);
}
}

void CControls::RenderAssistVisuals()
{
	auto *pGame = GameClient();
	if(!g_Config.m_ClAssistVisuals || Client()->State() != IClient::STATE_ONLINE ||
		!pGame->m_Snap.m_pLocalCharacter || pGame->m_Snap.m_SpecInfo.m_Active)
		return;
	const int Dummy = g_Config.m_ClDummy;
	const vec2 Origin = pGame->m_LocalCharacterPos;
	Graphics()->TextureClear();
	Graphics()->LinesBegin();
	if(g_Config.m_ClAimEnabled && g_Config.m_ClAimShowFov && length(m_aMousePos[Dummy]) >= Aim::MinDistance)
	{
		const vec2 Manual = m_aMousePos[Dummy];
		const float Center = std::atan2(Manual.y, Manual.x);
		const float Half = g_Config.m_ClAimFov * Aim::PI / 360.0f;
		const float Radius = static_cast<float>(g_Config.m_ClAimRange);
		auto Point = [&](float Angle) { return Origin + vec2(std::cos(Angle), std::sin(Angle)) * Radius; };
		IGraphics::CLineItem aLines[Aim::ConeSteps + 2];
		vec2 Previous = Point(Center - Half);
		aLines[0] = IGraphics::CLineItem(Origin, Previous);
		for(int Step = 1; Step <= Aim::ConeSteps; ++Step)
		{
			const vec2 Next = Point(Center - Half + 2.0f * Half * Step / Aim::ConeSteps);
			aLines[Step] = IGraphics::CLineItem(Previous, Next);
			Previous = Next;
		}
		aLines[Aim::ConeSteps + 1] = IGraphics::CLineItem(Origin, Previous);
		Graphics()->SetColor(color_cast<ColorRGBA>(ColorHSLA(g_Config.m_ClAimColor, true)));
		Graphics()->LinesDraw(aLines, Aim::ConeSteps + 2);
	}
	if(g_Config.m_ClAutoHammer && g_Config.m_ClHammerShowRadius)
	{
		Graphics()->SetColor(color_cast<ColorRGBA>(ColorHSLA(g_Config.m_ClHammerColor, true)));
		Circle(Graphics(), Origin, static_cast<float>(g_Config.m_ClHammerRadius));
	}
	const ColorRGBA Marker = color_cast<ColorRGBA>(ColorHSLA(g_Config.m_ClAssistTargetColor, true));
	for(int Id = 0; Id < MAX_CLIENTS; ++Id)
	{
		if(Id == pGame->m_Snap.m_LocalClientId || !pGame->m_Snap.m_aCharacters[Id].m_Active || pGame->IsOtherTeam(Id))
			continue;
		const vec2 Position = pGame->m_aClients[Id].m_RenderPos;
		const bool Selected = (g_Config.m_ClAimEnabled && Id == m_aAimTarget[Dummy]) || (g_Config.m_ClAutoHammer && Id == m_aHammerTarget[Dummy]);
		Graphics()->SetColor(Selected ? Marker : Marker.WithMultipliedAlpha(0.5f));
		if(Selected && g_Config.m_ClAssistShowTargets)
			Circle(Graphics(), Position, CCharacterCore::PhysicalSize() + 4.0f);
		if(g_Config.m_ClAssistBoxes)
		{
			const float Half = CCharacterCore::PhysicalSize();
			const float Left = Position.x - Half, Right = Position.x + Half;
			const float Top = Position.y - Half, Bottom = Position.y + Half;
			const IGraphics::CLineItem aLines[] = {{Left, Top, Right, Top}, {Right, Top, Right, Bottom}, {Right, Bottom, Left, Bottom}, {Left, Bottom, Left, Top}};
			Graphics()->LinesDraw(aLines, 4);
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
