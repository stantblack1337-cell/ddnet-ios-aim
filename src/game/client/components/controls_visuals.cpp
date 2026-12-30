#include "controls.h"

#include <base/color.h>
#include <engine/graphics.h>
#include <engine/shared/config.h>
#include <game/client/gameclient.h>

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
	if(!g_Config.m_ClAssistVisuals || Client()->State() != IClient::STATE_ONLINE ||
		!pGame->m_Snap.m_pLocalCharacter || pGame->m_Snap.m_SpecInfo.m_Active)
		return;
	const int Dummy = g_Config.m_ClDummy;
	const vec2 Origin = pGame->m_LocalCharacterPos;
	Graphics()->TextureClear();
	Graphics()->LinesBegin();
	const int Weapon = pGame->m_Snap.m_pLocalCharacter->m_Weapon;
	if(g_Config.m_ClAimEnabled && g_Config.m_ClAimShowFov && Weapon != WEAPON_LASER)
	{
		Graphics()->SetColor(color_cast<ColorRGBA>(ColorHSLA(g_Config.m_ClAimColor, true)));
		Sector(Graphics(), Origin, static_cast<float>(g_Config.m_ClAimRange), m_aMousePos[Dummy], static_cast<float>(g_Config.m_ClAimFov));
	}
	if(g_Config.m_ClLaserAim && g_Config.m_ClLaserShowFov && Weapon == WEAPON_LASER)
	{
		Graphics()->SetColor(color_cast<ColorRGBA>(ColorHSLA(g_Config.m_ClLaserColor, true)));
		Sector(Graphics(), Origin, std::min(static_cast<float>(g_Config.m_ClLaserRange), static_cast<float>(pGame->m_aTuning[Dummy].m_LaserReach)), m_aMousePos[Dummy], static_cast<float>(g_Config.m_ClLaserFov));
	}
	if(g_Config.m_ClAutoHammer && g_Config.m_ClHammerShowRadius)
	{
		Graphics()->SetColor(color_cast<ColorRGBA>(ColorHSLA(g_Config.m_ClHammerColor, true)));
		Sector(Graphics(), Origin, static_cast<float>(g_Config.m_ClHammerRadius), m_aMousePos[Dummy], static_cast<float>(g_Config.m_ClHammerFov));
	}
	if(g_Config.m_ClAvoidFreeze && g_Config.m_ClAvoidFreezePath && m_aAvoidPathCount[Dummy] > 1)
	{
		Graphics()->SetColor(color_cast<ColorRGBA>(ColorHSLA(g_Config.m_ClAvoidFreezeColor, true)));
		IGraphics::CLineItem aPath[Assist::MaxFreezeTicks];
		for(int Step = 1; Step < m_aAvoidPathCount[Dummy]; ++Step)
			aPath[Step - 1] = IGraphics::CLineItem(m_aaAvoidPath[Dummy][Step - 1], m_aaAvoidPath[Dummy][Step]);
		Graphics()->LinesDraw(aPath, m_aAvoidPathCount[Dummy] - 1);
	}
	const ColorRGBA Marker = color_cast<ColorRGBA>(ColorHSLA(g_Config.m_ClAssistTargetColor, true));
	for(int Id = 0; Id < MAX_CLIENTS; ++Id)
	{
		if(Id == pGame->m_Snap.m_LocalClientId || !pGame->m_Snap.m_aCharacters[Id].m_Active || pGame->IsOtherTeam(Id))
			continue;
		const vec2 Position = pGame->m_aClients[Id].m_RenderPos;
		const bool Selected = (g_Config.m_ClAimEnabled && Id == m_aAimTarget[Dummy]) || (g_Config.m_ClAutoHammer && Id == m_aHammerTarget[Dummy]) || (g_Config.m_ClLaserAim && Id == m_aLaserTarget[Dummy]);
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
