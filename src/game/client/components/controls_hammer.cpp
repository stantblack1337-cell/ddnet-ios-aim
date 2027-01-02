#include "controls.h"

#include <base/time.h>
#include <engine/shared/config.h>
#include <game/client/gameclient.h>
#include <game/client/prediction/entities/character.h>

#include <algorithm>
#include <cmath>

bool CControls::ApplyAutoHammer()
{
	auto *pGame = GameClient();
	const int Dummy = g_Config.m_ClDummy;
	const int LocalId = pGame->m_Snap.m_LocalClientId;
	if(!g_Config.m_ClAutoHammer || Client()->State() != IClient::STATE_ONLINE ||
		pGame->m_Snap.m_SpecInfo.m_Active || !pGame->m_Snap.m_pLocalCharacter ||
		LocalId < 0 || LocalId >= MAX_CLIENTS || pGame->IsWorldPaused())
	{
		m_aRareHammer[Dummy].Reset();
		return false;
	}

	auto *pLocal = pGame->m_PredictedWorld.GetCharacterById(LocalId);
	if(!pLocal || pLocal->m_FreezeTime || pLocal->Core()->m_DeepFrozen || pLocal->HammerHitDisabled() ||
		!pLocal->GetWeaponGot(WEAPON_HAMMER) || pLocal->GetWeaponAmmo(WEAPON_HAMMER) == 0)
		return false;

	if(!g_Config.m_ClHammerRandomTiming)
		m_aRareHammer[Dummy].Reset();
	auto &InputData = m_aInputData[Dummy];
	if(g_Config.m_ClHammerRandomTiming && (InputData.m_Fire & 1))
	{
		m_aRareHammer[Dummy].Reset();
		return false;
	}
	if((InputData.m_WantedWeapon != m_aLastData[Dummy].m_WantedWeapon && InputData.m_WantedWeapon > 1) ||
		InputData.m_NextWeapon != m_aLastData[Dummy].m_NextWeapon || InputData.m_PrevWeapon != m_aLastData[Dummy].m_PrevWeapon)
		return false;
	if(InputData.m_Hook && pGame->m_Snap.m_pLocalCharacter->m_HookState == HOOK_IDLE)
		return false;

	const vec2 Origin = pLocal->Core()->m_Pos;
	const vec2 NextOrigin = Origin + pLocal->Core()->m_Vel;
	float BestDistance = static_cast<float>(g_Config.m_ClHammerRadius);
	vec2 BestDirection;
	int BestId = -1;
	for(int Id = 0; Id < MAX_CLIENTS; ++Id)
	{
		if(Id == LocalId || !pGame->m_Snap.m_aCharacters[Id].m_Active || pGame->IsOtherTeam(Id) || !pLocal->CanCollide(Id))
			continue;
		auto *pTarget = pGame->m_PredictedWorld.GetCharacterById(Id);
		if(!pTarget)
			continue;
		const float Distance = distance(Origin, pTarget->Core()->m_Pos);
		if(Distance > BestDistance)
			continue;
		vec2 Direction;
		const vec2 NextTarget = pTarget->Core()->m_Pos + pTarget->Core()->m_Vel;
		if(!Aim::InFov(m_aMousePos[Dummy], NextTarget - NextOrigin, static_cast<float>(g_Config.m_ClHammerFov)))
			continue;
		if(!Assist::HammerTarget(NextOrigin, NextTarget, static_cast<float>(g_Config.m_ClHammerRadius), CCharacterCore::PhysicalSize(), Direction))
			continue;
		BestDistance = Distance;
		BestDirection = Direction;
		BestId = Id;
	}
	if(BestId < 0)
		return false;

	if(pGame->m_Snap.m_pLocalCharacter->m_Weapon != WEAPON_HAMMER || pLocal->GetActiveWeapon() != WEAPON_HAMMER)
	{
		if(!g_Config.m_ClHammerAutoSwitch || (InputData.m_Fire & 1))
			return false;
		m_aHammerTarget[Dummy] = BestId;
		InputData.m_WantedWeapon = WEAPON_HAMMER + 1;
		return true;
	}

	const int64_t Now = time_get();
	const int64_t NowMs = Now / time_freq() * 1000 + (Now % time_freq()) * 1000 / time_freq();
	if(g_Config.m_ClHammerRandomTiming && !m_aRareHammer[Dummy].Ready(NowMs, g_Config.m_ClHammerIntervalMin, g_Config.m_ClHammerIntervalMax, random_float()))
		return false;
	m_aHammerTarget[Dummy] = BestId;
	InputData.m_TargetX = static_cast<int>(std::round(BestDirection.x * Assist::TargetVectorLength));
	InputData.m_TargetY = static_cast<int>(std::round(BestDirection.y * Assist::TargetVectorLength));
	if(InputData.m_TargetX == 0 && InputData.m_TargetY == 0)
		InputData.m_TargetX = 1;

	if(pLocal->GetReloadTimer() == 0 && Now >= m_aNextHammerTime[Dummy])
	{
		m_aHammerFire[Dummy].Pulse(INPUT_STATE_MASK);
		if(g_Config.m_ClHammerRandomTiming)
			m_aRareHammer[Dummy].Fired(NowMs, random_float());
		InputData.m_Fire = m_aHammerFire[Dummy].Counter();
		const auto &Tuning = pGame->m_aTuning[Dummy];
		const float DelayMs = std::max({1.0f, static_cast<float>(Tuning.m_HammerFireDelay), static_cast<float>(Tuning.m_HammerHitFireDelay)});
		m_aNextHammerTime[Dummy] = Now + static_cast<int64_t>(DelayMs * static_cast<double>(time_freq()) / 1000.0);
	}
	return true;
}
