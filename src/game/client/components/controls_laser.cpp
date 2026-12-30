#include "controls.h"

#include <engine/shared/config.h>
#include <game/client/gameclient.h>
#include <game/client/prediction/entities/character.h>
#include <game/collision.h>

#include <algorithm>
#include <cmath>

bool CControls::ApplyLaserAim()
{
	auto *pGame = GameClient();
	if(Client()->State() != IClient::STATE_ONLINE || pGame->m_Snap.m_SpecInfo.m_Active ||
		!pGame->m_Snap.m_pLocalCharacter || pGame->IsWorldPaused() ||
		pGame->m_Snap.m_pLocalCharacter->m_Weapon != WEAPON_LASER)
		return false;
	const int Dummy = g_Config.m_ClDummy;
	auto &Input = m_aInputData[Dummy];
	if(Input.m_Hook && pGame->m_Snap.m_pLocalCharacter->m_HookState == HOOK_IDLE)
		return false;
	// Laser fire has its own settings; the general aim module does not take over.
	if(!g_Config.m_ClLaserAim || !(Input.m_Fire & 1))
		return true;
	const int LocalId = pGame->m_Snap.m_LocalClientId;
	auto *pLocal = pGame->m_PredictedWorld.GetCharacterById(LocalId);
	if(!pLocal || pLocal->LaserHitDisabled() || pLocal->m_FreezeTime || pLocal->GetActiveWeapon() != WEAPON_LASER)
		return true;
	const vec2 Origin = pLocal->Core()->m_Pos;
	vec2 Manual = m_aMousePos[Dummy];
	if(length(Manual) < Aim::MinDistance)
		Manual = vec2(1.0f, 0.0f);
	const float Range = std::min(static_cast<float>(g_Config.m_ClLaserRange), static_cast<float>(pGame->m_aTuning[Dummy].m_LaserReach));
	float BestAngle = static_cast<float>(g_Config.m_ClLaserFov) * Aim::PI / 360.0f;
	vec2 BestDirection;
	int BestId = -1;
	for(int Id = 0; Id < MAX_CLIENTS; ++Id)
	{
		if(Id == LocalId || !pGame->m_Snap.m_aCharacters[Id].m_Active || pGame->IsOtherTeam(Id) || !pLocal->CanCollide(Id))
			continue;
		auto *pTarget = pGame->m_PredictedWorld.GetCharacterById(Id);
		if(!pTarget)
			continue;
		const vec2 Target = pTarget->Core()->m_Pos + (g_Config.m_ClLaserPrediction ? pTarget->Core()->m_Vel : vec2(0.0f, 0.0f));
		const vec2 Delta = Target - Origin;
		const float Distance = length(Delta);
		if(Distance < Aim::MinDistance || Distance > Range || !Aim::InFov(Manual, Delta, static_cast<float>(g_Config.m_ClLaserFov)))
			continue;
		const float Angle = Aim::AngularDistance(Manual, Delta);
		if(Angle > BestAngle || Collision()->IntersectLine(Origin, Target, nullptr, nullptr))
			continue;
		vec2 Hit;
		auto *pFirst = pGame->m_PredictedWorld.IntersectCharacter(Origin, Target, 0.0f, Hit, pLocal, LocalId);
		if(pFirst && pFirst != pTarget)
			continue;
		BestId = Id;
		BestAngle = Angle;
		BestDirection = Delta / Distance;
	}
	if(BestId >= 0)
	{
		m_aLaserTarget[Dummy] = BestId;
		Input.m_TargetX = static_cast<int>(std::round(BestDirection.x * Assist::TargetVectorLength));
		Input.m_TargetY = static_cast<int>(std::round(BestDirection.y * Assist::TargetVectorLength));
		if(Input.m_TargetX == 0 && Input.m_TargetY == 0)
			Input.m_TargetX = 1;
	}
	return true;
}
