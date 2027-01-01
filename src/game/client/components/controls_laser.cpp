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
	// Laser has an independent activation switch and uses the shared aim parameters.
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
	const float Range = std::min(static_cast<float>(g_Config.m_ClAimRange), static_cast<float>(pGame->m_aTuning[Dummy].m_LaserReach));
	float BestAngle = static_cast<float>(g_Config.m_ClAimFov) * Aim::PI / 360.0f;
	vec2 BestDirection;
	int BestId = -1;
	for(int Id = 0; Id < MAX_CLIENTS; ++Id)
	{
		if(Id == LocalId || !pGame->m_Snap.m_aCharacters[Id].m_Active || pGame->IsOtherTeam(Id) || !pLocal->CanCollide(Id))
			continue;
		auto *pTarget = pGame->m_PredictedWorld.GetCharacterById(Id);
		if(!pTarget)
			continue;
		const vec2 Target = pTarget->Core()->m_Pos + (g_Config.m_ClAimPrediction ? pTarget->Core()->m_Vel : vec2(0.0f, 0.0f));
		const vec2 Delta = Target - Origin;
		const float Distance = length(Delta);
		if(Distance < Aim::MinDistance || Distance > Range || !Aim::InFov(Manual, Delta, static_cast<float>(g_Config.m_ClAimFov)))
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

bool CControls::ApplyLaserRescue(int ManualFire)
{
	const int Dummy = g_Config.m_ClDummy;
	auto *pGame = GameClient();
	auto &Input = m_aInputData[Dummy];
	auto release = [&]() {if(m_aLaserOwnsFire[Dummy]){m_aHammerFire[Dummy].Rebase(ManualFire,m_aLastData[Dummy].m_Fire,(ManualFire&1)!=0,INPUT_STATE_MASK);Input.m_Fire=m_aHammerFire[Dummy].Counter();}m_aLaserOwnsFire[Dummy]=false;m_aLaserRescueUntil[Dummy]=-1; };
	if(!g_Config.m_ClLaserAim || !g_Config.m_ClLaserRescue || Client()->State() != IClient::STATE_ONLINE || pGame->m_Snap.m_SpecInfo.m_Active || pGame->IsWorldPaused())
	{
		release();
		m_aLaserRescueStatus[Dummy] = 0;
		m_aLaserRescueScan[Dummy] = -1;
		return false;
	}
	const int Local = pGame->m_Snap.m_LocalClientId;
	auto &World = pGame->m_PredictedWorld;
	auto *p = World.GetCharacterById(Local);
	if(!p)
	{
		release();
		m_aLaserRescueStatus[Dummy] = 0;
		return false;
	}
	const int Tick = World.m_GameTick;
	bool frozen = p->m_FreezeTime || p->Core()->m_DeepFrozen || p->Core()->m_LiveFrozen;
	auto fire = [&](bool pulse) {m_aHammerFire[Dummy].Rebase(ManualFire,m_aLastData[Dummy].m_Fire,false,INPUT_STATE_MASK);if(pulse)m_aHammerFire[Dummy].Pulse(INPUT_STATE_MASK);Input.m_Fire=m_aHammerFire[Dummy].Counter();m_aLaserOwnsFire[Dummy]=true; };
	if(m_aLaserRescueUntil[Dummy] >= Tick && Tick >= m_aLaserRescueShot[Dummy])
	{
		const auto &Plan = m_aLaserRescuePlan[Dummy];
		if(g_Config.m_ClAutoPvp && g_Config.m_ClAutoPvpFullControl && !frozen && Tick < m_aLaserRescueReturn[Dummy])
		{
			Input.m_Direction = m_aLaserRescueInput[Dummy].m_Direction;
			Input.m_Jump = m_aLaserRescueInput[Dummy].m_Jump;
			Input.m_Hook = m_aLaserRescueInput[Dummy].m_Hook;
		}
		fire(false);
		if(Plan.m_Shoot)
			Input.m_WantedWeapon = WEAPON_LASER + 1;
		if(Plan.m_Jump && (frozen || Tick >= m_aLaserRescueReturn[Dummy] - 1))
		{
			Input.m_Jump = 1;
			Input.m_Direction = Plan.m_ExitDirection;
			Input.m_Hook = 0;
		}
		m_aLaserRescueStatus[Dummy] = 5;
		return true;
	}
	if(m_aLaserOwnsFire[Dummy])
		release();
	if(!World.m_WorldConfig.m_IsDDRace || World.m_WorldConfig.m_OldLaser)
	{
		m_aLaserRescueStatus[Dummy] = 7;
		return false;
	}
	if(!frozen && (!p->GetWeaponGot(WEAPON_LASER) || p->GetWeaponAmmo(WEAPON_LASER) == 0))
	{
		m_aLaserRescueStatus[Dummy] = 2;
		return false;
	}
	auto &Cached = m_aLaserRescueInput[Dummy];
	if(m_aLaserRescueScan[Dummy] != Tick || m_aLaserRescueOrigin[Dummy] != p->Core()->m_Pos || m_aLaserRescueVelocity[Dummy] != p->Core()->m_Vel || Cached.m_Direction != Input.m_Direction || Cached.m_Jump != Input.m_Jump || Cached.m_Hook != Input.m_Hook)
	{
		m_aLaserRescuePlan[Dummy] = LaserRescue::Find(World, Local, Input, std::clamp(g_Config.m_ClLaserRescueLookahead * SERVER_TICK_SPEED / 1000, 8, LaserRescue::MaxTicks), g_Config.m_ClLaserRescueJump != 0);
		m_aLaserRescueScan[Dummy] = Tick;
		Cached = Input;
		m_aLaserRescueOrigin[Dummy] = p->Core()->m_Pos;
		m_aLaserRescueVelocity[Dummy] = p->Core()->m_Vel;
	}
	const auto &Plan = m_aLaserRescuePlan[Dummy];
	if(!Plan.m_Found)
	{
		m_aLaserRescueStatus[Dummy] = frozen ? 3 : p->GetReloadTimer() > 0    ? 8 :
						   Plan.m_Baseline.m_FirstFreeze >= 0 ? 6 :
											1;
		return false;
	}
	if(Plan.m_Shoot)
	{
		Input.m_WantedWeapon = WEAPON_LASER + 1;
		if(p->GetActiveWeapon() != WEAPON_LASER)
		{
			fire(false);
			m_aLaserRescueStatus[Dummy] = 4;
			return true;
		}
		if(frozen || p->GetReloadTimer() > 0 || m_aLaserRescueShot[Dummy] == Tick)
			return false;
		vec2 aim = normalize(Plan.m_Aim);
		Input.m_TargetX = static_cast<int>(aim.x * 1000);
		Input.m_TargetY = static_cast<int>(aim.y * 1000);
		if(!Input.m_TargetX && !Input.m_TargetY)
			Input.m_TargetX = 1;
		fire(true);
	}
	else
		fire(false);
	m_aLaserRescueShot[Dummy] = Tick;
	m_aLaserRescueReturn[Dummy] = Tick + Plan.m_HitTick;
	m_aLaserRescueUntil[Dummy] = Tick + Plan.m_HitTick + 3;
	m_aLaserRescueStatus[Dummy] = 5;
	if(Plan.m_Jump && frozen)
	{
		Input.m_Jump = 1;
		Input.m_Direction = Plan.m_ExitDirection;
		Input.m_Hook = 0;
	}
	return true;
}
