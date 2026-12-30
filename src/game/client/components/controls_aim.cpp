#include "controls.h"
#include "aim_math.h"

#include <engine/graphics.h>
#include <engine/shared/config.h>
#include <game/client/gameclient.h>
#include <game/collision.h>

#include <algorithm>
#include <cmath>

void CControls::ApplyAim()
{
	auto *pGame = GameClient();
	const int LocalId = pGame->m_Snap.m_LocalClientId;
	if(!g_Config.m_ClAimEnabled || Client()->State() != IClient::STATE_ONLINE ||
		pGame->m_Snap.m_SpecInfo.m_Active || !pGame->m_Snap.m_pLocalCharacter ||
		LocalId < 0 || LocalId >= MAX_CLIENTS || pGame->IsWorldPaused())
		return;

	const int Dummy = g_Config.m_ClDummy;
	auto &InputData = m_aInputData[Dummy];
	const bool Hook = InputData.m_Hook != 0;
	// Never redirect a hook already travelling or attached to a tee/wall.
	if(Hook && (!g_Config.m_ClAimHook || pGame->m_Snap.m_pLocalCharacter->m_HookState != HOOK_IDLE))
		return;
	if(!Hook && (!g_Config.m_ClAimFire || !(InputData.m_Fire & 1)))
		return;

	const vec2 Manual(static_cast<float>(InputData.m_TargetX), static_cast<float>(InputData.m_TargetY));
	if(length(Manual) < Aim::MinDistance)
		return;
	const vec2 Origin = pGame->m_LocalCharacterPos;
	const auto &Tuning = pGame->m_aTuning[Dummy];
	float Range = static_cast<float>(g_Config.m_ClAimRange);
	float Speed = 0.0f, Curvature = 0.0f, Lifetime = 0.0f, Offset = 0.0f;
	const int Weapon = pGame->m_Snap.m_pLocalCharacter->m_Weapon;
	if(Hook)
	{
		if(!static_cast<float>(Tuning.m_PlayerHooking) || pGame->m_PredictedChar.m_Solo || pGame->m_PredictedChar.m_HookHitDisabled)
			return;
		Range = std::min(Range, static_cast<float>(Tuning.m_HookLength));
		Speed = static_cast<float>(Tuning.m_HookFireSpeed) * static_cast<float>(SERVER_TICK_SPEED);
		Offset = CCharacterCore::PhysicalSize() * 1.5f;
		Lifetime = Speed > 0.0f ? std::max(Range - Offset, 0.0f) / Speed : 0.0f;
	}
	else if(Weapon == WEAPON_GUN || Weapon == WEAPON_GRENADE)
	{
		Speed = Weapon == WEAPON_GUN ? Tuning.m_GunSpeed : Tuning.m_GrenadeSpeed;
		Curvature = Weapon == WEAPON_GUN ? Tuning.m_GunCurvature : Tuning.m_GrenadeCurvature;
		Lifetime = Weapon == WEAPON_GUN ? Tuning.m_GunLifetime : Tuning.m_GrenadeLifetime;
		Offset = Aim::MuzzleOffset;
	}
	else if(Weapon == WEAPON_LASER || Weapon == WEAPON_SHOTGUN)
		Range = std::min(Range, static_cast<float>(Tuning.m_LaserReach));
	else if(Weapon == WEAPON_HAMMER)
		Range = std::min(Range, CCharacterCore::PhysicalSize() * 1.5f);
	else
		return;

	float BestAngle = static_cast<float>(g_Config.m_ClAimFov) * Aim::PI / 360.0f;
	vec2 BestDirection;
	bool Found = false;
	for(int Id = 0; Id < MAX_CLIENTS; ++Id)
	{
		if(Id == LocalId || !pGame->m_Snap.m_aCharacters[Id].m_Active || pGame->IsOtherTeam(Id))
			continue;
		const auto &Character = pGame->m_Snap.m_aCharacters[Id].m_Cur;
		const vec2 Delta = pGame->m_aClients[Id].m_RenderPos - Origin;
		const float Distance = length(Delta);
		if(Distance < Aim::MinDistance || Distance > Range)
			continue;
		vec2 Direction = Delta / Distance;
		float Flight = 0.0f;
		if(Speed > 0.0f)
		{
			const vec2 Velocity = g_Config.m_ClAimPrediction ?
				vec2(static_cast<float>(Character.m_VelX), static_cast<float>(Character.m_VelY)) * (static_cast<float>(SERVER_TICK_SPEED) / 256.0f) : vec2(0.0f, 0.0f);
			if(!Aim::Intercept(Delta, Velocity, Speed, Curvature, Lifetime, Offset, Direction, Flight))
				continue;
		}
		const float Angle = Aim::AngularDistance(Manual, Direction);
		if(Angle > BestAngle)
			continue;

		bool Blocked = false;
		vec2 Previous = Origin;
		const int Steps = Speed > 0.0f ? Aim::PathSteps : 1;
		for(int Step = 1; Step <= Steps; ++Step)
		{
			const vec2 Next = Speed > 0.0f ? CalcPos(Origin + Direction * Offset, Direction, Curvature, Speed, Flight * Step / Steps) : Origin + Delta;
			if(Hook)
			{
				int Tele = 0;
				Blocked = Collision()->IntersectLineTeleHook(Previous, Next, nullptr, nullptr, &Tele) != 0 || Tele != 0;
			}
			else
				Blocked = Collision()->IntersectLine(Previous, Next, nullptr, nullptr) != 0;
			if(Blocked)
				break;
			Previous = Next;
		}
		if(Blocked)
			continue;
		BestAngle = Angle;
		BestDirection = Direction;
		Found = true;
	}
	if(Found)
	{
		// Correct only the outgoing aim; keep the touch stick and camera under manual control.
		const vec2 Target = BestDirection * std::max(length(Manual), 1.0f);
		InputData.m_TargetX = static_cast<int>(std::round(Target.x));
		InputData.m_TargetY = static_cast<int>(std::round(Target.y));
		if(InputData.m_TargetX == 0 && InputData.m_TargetY == 0)
			InputData.m_TargetX = 1;
	}
}

void CControls::RenderAimFov()
{
	if(!g_Config.m_ClAimEnabled || !g_Config.m_ClAimShowFov ||
		Client()->State() != IClient::STATE_ONLINE || !GameClient()->m_Snap.m_pLocalCharacter ||
		GameClient()->m_Snap.m_SpecInfo.m_Active)
		return;
	const vec2 Manual = m_aMousePos[g_Config.m_ClDummy];
	if(length(Manual) < Aim::MinDistance)
		return;
	const vec2 Origin = GameClient()->m_LocalCharacterPos;
	const float Center = std::atan2(Manual.y, Manual.x);
	const float Half = g_Config.m_ClAimFov * Aim::PI / 360.0f;
	const float Radius = static_cast<float>(g_Config.m_ClAimRange);
	auto Point = [&](float Angle) { return Origin + vec2(std::cos(Angle), std::sin(Angle)) * Radius; };
	IGraphics::CLineItem aLines[Aim::ConeSteps + 2];
	vec2 Previous = Point(Center - Half);
	aLines[0] = IGraphics::CLineItem(Origin.x, Origin.y, Previous.x, Previous.y);
	for(int Step = 1; Step <= Aim::ConeSteps; ++Step)
	{
		const vec2 Next = Point(Center - Half + 2.0f * Half * Step / Aim::ConeSteps);
		aLines[Step] = IGraphics::CLineItem(Previous.x, Previous.y, Next.x, Next.y);
		Previous = Next;
	}
	aLines[Aim::ConeSteps + 1] = IGraphics::CLineItem(Origin.x, Origin.y, Previous.x, Previous.y);
	Graphics()->TextureClear();
	Graphics()->LinesBegin();
	Graphics()->SetColor(0.3f, 0.8f, 1.0f, 0.45f);
	Graphics()->LinesDraw(aLines, Aim::ConeSteps + 2);
	Graphics()->LinesEnd();
}
