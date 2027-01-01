#include "controls.h"
#include "duel_helpers.h"

#include <engine/shared/config.h>

#include <game/client/gameclient.h>
#include <game/client/prediction/entities/character.h>
#include <game/client/prediction/entity.h>
#include <game/collision.h>
#include <game/mapitems.h>

#include <array>
#include <cmath>

namespace
{
	bool Hazard(CGameWorld &World, int Index, int Team, bool IncludeDeath = true)
	{
		if(Index < 0)
			return true;
		const auto *pCollision = World.Collision();
		const auto Dangerous = [IncludeDeath](int Tile) { return Tile == TILE_FREEZE || Tile == TILE_DFREEZE || Tile == TILE_LFREEZE || (IncludeDeath && Tile == TILE_DEATH); };
		if(Dangerous(pCollision->GetTileIndex(Index)) || Dangerous(pCollision->GetFrontTileIndex(Index)))
			return true;
		const int Type = pCollision->GetSwitchType(Index);
		if(!Dangerous(Type) || (Type == TILE_FREEZE && pCollision->GetSwitchDelay(Index) <= 0))
			return false;
		const int Number = pCollision->GetSwitchNumber(Index);
		return Number == 0 || (Number > 0 && static_cast<size_t>(Number) < World.Switchers().size() && Team >= 0 && Team < NUM_DDRACE_TEAMS && World.Switchers()[Number].m_aStatus[Team]);
	}
	vec2 TileCentre(vec2 Point)
	{
		return vec2((std::floor(Point.x / Duel::TileSize) + 0.5f) * Duel::TileSize, (std::floor(Point.y / Duel::TileSize) + 0.5f) * Duel::TileSize);
	}
	bool FreezeAlong(CGameWorld &World, vec2 From, vec2 To, int Team, vec2 &Found)
	{
		if(Hazard(World, World.Collision()->GetPureMapIndex(From), Team, false))
		{
			Found = TileCentre(From);
			return true;
		}
		for(int Index : World.Collision()->GetMapIndices(From, To, 16))
			if(Hazard(World, Index, Team, false))
			{
				Found = vec2((Index % World.Collision()->GetWidth() + 0.5f) * Duel::TileSize, (Index / World.Collision()->GetWidth() + 0.5f) * Duel::TileSize);
				return true;
			}
		if(Hazard(World, World.Collision()->GetPureMapIndex(To), Team, false))
		{
			Found = TileCentre(To);
			return true;
		}
		return false;
	}
	Duel::CGuardExit GuardExit(CGameWorld &World, vec2 Hero, vec2 Enemy, vec2 Anchor, vec2 Velocity, int Team)
	{
		auto *pCollision = World.Collision();
		auto InBounds = [&](vec2 P) { return P.x >= 0 && P.y >= 0 && P.x < pCollision->GetWidth() * Duel::TileSize && P.y < pCollision->GetHeight() * Duel::TileSize; };
		auto Frozen = [&](vec2 P) { return InBounds(P) && Hazard(World, pCollision->GetPureMapIndex(P), Team, false); };
		auto Solid = [&](vec2 P) { return !InBounds(P) || pCollision->CheckPoint(P); };
		auto Safe = [&](vec2 P) {
			if(!InBounds(P) || pCollision->TestBox(P, vec2(CCharacterCore::PhysicalSize(), CCharacterCore::PhysicalSize())))
				return false;
			for(vec2 Offset : {vec2(0, 0), vec2(-8, -8), vec2(8, -8), vec2(-8, 8), vec2(8, 8)})
				if(!InBounds(P + Offset) || Hazard(World, pCollision->GetPureMapIndex(P + Offset), Team))
					return false;
			return true;
		};
		return Duel::FindGuardExit(Hero, Enemy, Anchor, Velocity, Frozen, Solid, Safe, [&](vec2 P) { return pCollision->IsOnGround(P, CCharacterCore::PhysicalSize()); });
	}
	Duel::COutcome Evaluate(CGameWorld &Source, int Local, int Enemy, CNetObj_PlayerInput Input, vec2 Goal, bool HasHazard, vec2 Trap, int Ticks, int BrakeAfter, bool Contain, bool Guarding)
	{
		CGameWorld World;
		World.CopyWorld(&Source, CGameWorld::ECopyMode::MOVEMENT_SIMULATION);
		World.m_LocalClientId = Local;
		World.m_WorldConfig.m_PredictTiles = true;
		World.m_WorldConfig.m_PredictDDRace = true;
		World.m_WorldConfig.m_PredictFreeze = 1;
		World.m_WorldConfig.m_PredictWeapons = true;
		World.m_WorldConfig.m_PredictEvents = false;
		World.m_PredictedEvents.clear();
		Duel::COutcome Result{0, 0};
		const auto *pInitialEnemy = Source.GetCharacterById(Enemy);
		const vec2 InitialEnemy = pInitialEnemy ? pInitialEnemy->Core()->m_Pos : Goal;
		for(int Step = 0; Step < Ticks; ++Step)
		{
			auto *pLocal = World.GetCharacterById(Local);
			if(!pLocal)
				return Result;
			const vec2 Previous = pLocal->Core()->m_Pos;
			// Releasing after the first tick predicts the real jump edge rather than a held auto-jump.
			if(Step > 0)
			{
				Input.m_Jump = 0;
				Input.m_Fire = (Input.m_Fire + (Input.m_Fire & 1)) & INPUT_STATE_MASK;
			}
			if(BrakeAfter > 0 && Step >= BrakeAfter)
				Input.m_Direction = Assist::BrakeDirection(pLocal->Core()->m_Vel.x);
			if(Contain && Input.m_Hook)
				if(auto *pCaptive = World.GetCharacterById(Enemy); pCaptive &&
										   (pCaptive->m_FreezeTime || pCaptive->Core()->m_DeepFrozen || pCaptive->Core()->m_LiveFrozen || Hazard(World, World.Collision()->GetPureMapIndex(pCaptive->Core()->m_Pos), pLocal->Team(), false)) &&
										   !Duel::MayPull(true, HasHazard, pLocal->Core()->m_Pos, pCaptive->Core()->m_Pos, Trap))
					Input.m_Hook = 0;
			pLocal->OnDirectInput(&Input);
			pLocal->OnPredictedInput(&Input);
			++World.m_GameTick;
			World.Tick();
			int Entities = 0;
			for(int Type = 0; Type < CGameWorld::NUM_ENTTYPES; ++Type)
				for(auto *pEntity = World.FindFirst(Type); pEntity; pEntity = pEntity->TypeNext())
					if(++Entities > Duel::MaxEntities)
						return {};
			pLocal = World.GetCharacterById(Local);
			if(!pLocal || pLocal->m_FreezeTime || pLocal->Core()->m_DeepFrozen || pLocal->Core()->m_LiveFrozen)
				return Result;
			const vec2 Position = pLocal->Core()->m_Pos;
			if(!std::isfinite(Position.x) || !std::isfinite(Position.y))
				return {};
			if(Position.x < 0 || Position.y < 0 || Position.x >= World.Collision()->GetWidth() * 32 || Position.y >= World.Collision()->GetHeight() * 32)
				return Result;
			for(vec2 Offset : {vec2(0, 0), vec2(-Duel::SafetyPadding, 0), vec2(Duel::SafetyPadding, 0), vec2(0, -Duel::SafetyPadding), vec2(0, Duel::SafetyPadding)})
			{
				if(Hazard(World, World.Collision()->GetPureMapIndex(Position + Offset), pLocal->Team()))
					return Result;
				for(int Index : World.Collision()->GetMapIndices(Previous + Offset, Position + Offset, 32))
					if(Hazard(World, Index, pLocal->Team()))
						return Result;
			}
			++Result.m_SafeTicks;
			Result.m_Value = -Duel::PositionWeight * distance(Position, Goal) - Duel::VelocityWeight * length(pLocal->Core()->m_Vel);
			if(auto *pEnemy = World.GetCharacterById(Enemy))
			{
				if(!Guarding)
					Result.m_Value += Duel::PositionWeight * (distance(Position, Goal) - distance(Position, Goal + pEnemy->Core()->m_Pos - InitialEnemy));
				const bool InsideFreeze = Hazard(World, World.Collision()->GetPureMapIndex(pEnemy->Core()->m_Pos), pLocal->Team(), false);
				if(Contain && InsideFreeze)
					++Result.m_ContainedTicks;
				Result.m_FrozeEnemy = (Contain && InsideFreeze) || pEnemy->m_FreezeTime || pEnemy->Core()->m_DeepFrozen || pEnemy->Core()->m_LiveFrozen;
				if(Result.m_FrozeEnemy)
					Result.m_Value += Duel::FrozenReward;
				else if(HasHazard)
					Result.m_Value -= distance(pEnemy->Core()->m_Pos, Trap) * Duel::HazardDistanceWeight;
			}
		}
		return Result;
	}
}

bool CControls::ApplyAutoDuel()
{
	const int Dummy = g_Config.m_ClDummy;
	m_aDuelProtect[Dummy] = false;
	if(!g_Config.m_ClAutoPvpContain)
		m_aDuelContainment[Dummy].Reset();
	auto *pGame = GameClient();
	auto &Input = m_aInputData[Dummy];
	const bool ManualWeapon = m_aDuelManualWeapon[Dummy] >= 0 && Input.m_WantedWeapon != m_aDuelManualWeapon[Dummy];
	m_aDuelManualWeapon[Dummy] = Input.m_WantedWeapon;
	const int Local = pGame->m_Snap.m_LocalClientId;
	if(!g_Config.m_ClAutoPvp || Client()->State() != IClient::STATE_ONLINE || Local < 0 || Local >= MAX_CLIENTS ||
		!pGame->m_Snap.m_pLocalCharacter || pGame->m_Snap.m_SpecInfo.m_Active || pGame->IsWorldPaused())
	{
		m_aDuelTarget[Dummy] = -1;
		m_aDuelContainment[Dummy].Reset();
		m_aDuelTick[Dummy] = -1;
		return false;
	}
	const int Tick = pGame->m_PredictedWorld.m_GameTick;
	if(!g_Config.m_ClAutoPvpFullControl && (Input.m_Direction || Input.m_Jump || Input.m_Hook || (Input.m_Fire & 1) ||
						       ManualWeapon || Input.m_NextWeapon != m_aLastData[Dummy].m_NextWeapon || Input.m_PrevWeapon != m_aLastData[Dummy].m_PrevWeapon))
	{
		m_aDuelResume[Dummy] = Tick + g_Config.m_ClAutoPvpManualPause * SERVER_TICK_SPEED / 1000;
		m_aDuelTick[Dummy] = -1;
		return false;
	}
	if(!g_Config.m_ClAutoPvpFullControl && Tick < m_aDuelResume[Dummy])
		return false;
	auto *pLocal = pGame->m_PredictedWorld.GetCharacterById(Local);
	if(!pLocal || pLocal->m_FreezeTime || pLocal->Core()->m_DeepFrozen || pLocal->Core()->m_LiveFrozen)
		return false;
	int EntityCount = 0;
	for(int Type = 0; Type < CGameWorld::NUM_ENTTYPES; ++Type)
		if(CGameWorld::IsMovementEntityType(Type))
			for(auto *pEntity = pGame->m_PredictedWorld.FindFirst(Type); pEntity; pEntity = pEntity->TypeNext())
				if(++EntityCount > Duel::MaxEntities)
					return false;
	const bool HammerReady = pLocal->GetWeaponGot(WEAPON_HAMMER) && pLocal->GetWeaponAmmo(WEAPON_HAMMER) != 0 && !pLocal->HammerHitDisabled();
	if(g_Config.m_ClAutoPvpFullControl && HammerReady)
		Input.m_WantedWeapon = WEAPON_HAMMER + 1;
	const vec2 Origin = pLocal->Core()->m_Pos;
	if(!std::isfinite(Origin.x) || !std::isfinite(Origin.y))
		return false;
	int Enemy = -1;
	float BestDistance = g_Config.m_ClAutoPvpRange * Duel::OccludedTargetPenalty;
	for(int Id = 0; Id < MAX_CLIENTS; ++Id)
	{
		if(Id == Local || Id == pGame->m_aLocalIds[!Dummy] || !pGame->m_Snap.m_aCharacters[Id].m_Active || pGame->IsOtherTeam(Id) || !pLocal->CanCollide(Id))
			continue;
		auto *pOther = pGame->m_PredictedWorld.GetCharacterById(Id);
		if(!pOther || pOther->Core()->m_Super || pOther->Core()->m_Invincible)
			continue;
		const float Distance = distance(Origin, pOther->Core()->m_Pos);
		if(!std::isfinite(Distance) || Distance > g_Config.m_ClAutoPvpRange)
			continue;
		if(g_Config.m_ClAutoPvpContain && m_aDuelContainment[Dummy].m_Active && Id == m_aDuelContainment[Dummy].m_Target)
		{
			Enemy = Id;
			break;
		}
		const bool Occluded = pGame->Collision()->IntersectLine(Origin, pOther->Core()->m_Pos, nullptr, nullptr) != 0;
		const float Score = Distance * (Id == m_aDuelTarget[Dummy] ? Duel::TargetLockBias : 1.0f) * (Occluded ? Duel::OccludedTargetPenalty : 1.0f);
		if(Score < BestDistance)
		{
			BestDistance = Score;
			Enemy = Id;
		}
	}
	m_aDuelTarget[Dummy] = Enemy;
	if(Enemy < 0)
	{
		m_aDuelContainment[Dummy].Reset();
		m_aDuelTick[Dummy] = -1;
		return false;
	}
	const auto *pEnemy = pGame->m_PredictedWorld.GetCharacterById(Enemy);
	const vec2 EnemyPos = pEnemy->Core()->m_Pos;
	const bool Frozen = pEnemy->m_FreezeTime || pEnemy->Core()->m_DeepFrozen || pEnemy->Core()->m_LiveFrozen;
	vec2 Trap(0, 0);
	bool HasTrap = false;
	float HazardDistance = Duel::HazardSearch;
	for(int Y = -Duel::TrapGridRadius; Y <= Duel::TrapGridRadius; ++Y)
		for(int X = -Duel::TrapGridRadius; X <= Duel::TrapGridRadius; ++X)
		{
			const vec2 Point = EnemyPos + vec2(X * Duel::TileSize, Y * Duel::TileSize);
			const float Distance = distance(Point, EnemyPos);
			if(Distance < HazardDistance && Hazard(pGame->m_PredictedWorld, pGame->Collision()->GetPureMapIndex(Point), pLocal->Team(), false) &&
				!pGame->Collision()->IntersectLine(EnemyPos, Point, nullptr, nullptr))
			{
				HazardDistance = Distance;
				Trap = Point;
				HasTrap = true;
			}
		}
	const bool InsideFreeze = Hazard(pGame->m_PredictedWorld, pGame->Collision()->GetPureMapIndex(EnemyPos), pLocal->Team(), false);
	vec2 CaptureTile;
	const bool ImpendingFreeze = FreezeAlong(pGame->m_PredictedWorld, EnemyPos, EnemyPos + pEnemy->Core()->m_Vel, pLocal->Team(), CaptureTile);
	auto &Containment = m_aDuelContainment[Dummy];
	if(g_Config.m_ClAutoPvpContain)
		Containment.Observe(Enemy, Tick, Frozen, InsideFreeze || ImpendingFreeze, EnemyPos, HasTrap || ImpendingFreeze, ImpendingFreeze ? CaptureTile : Trap);
	if(g_Config.m_ClAutoPvpContain && Containment.m_Active &&
		Hazard(pGame->m_PredictedWorld, pGame->Collision()->GetPureMapIndex(Containment.m_Anchor), pLocal->Team(), false))
	{
		HasTrap = true;
		Trap = Containment.m_Anchor;
	}
	const bool Protected = g_Config.m_ClAutoPvpContain && Containment.Protect(Tick, Frozen, InsideFreeze || ImpendingFreeze);
	m_aDuelProtect[Dummy] = Protected;
	vec2 Goal = Duel::Stance(Origin, EnemyPos, HasTrap, Trap, Frozen ? Duel::FrozenStandOff : Duel::StandOff);
	bool Guarding = false;
	if(Protected && HasTrap)
	{
		const auto Exit = GuardExit(pGame->m_PredictedWorld, Origin, EnemyPos, Trap, pEnemy->Core()->m_Vel, pLocal->Team());
		if(Exit.m_Found)
		{
			Goal = Exit.m_Guard;
			Guarding = true;
		}
	}

	const auto &Tuning = pGame->m_aTuning[Dummy];
	vec2 HammerAim;
	const bool CanStrike = !Frozen && !Protected && HammerReady && pLocal->GetActiveWeapon() == WEAPON_HAMMER && pLocal->GetReloadTimer() == 0 && Tick != m_aDuelFireTick[Dummy] &&
			       Assist::HammerTarget(Origin + pLocal->Core()->m_Vel, EnemyPos + pEnemy->Core()->m_Vel, Duel::StrikeRange, CCharacterCore::PhysicalSize(), HammerAim);
	const bool GoodStrike = CanStrike && Duel::MayStrike(Frozen, HasTrap, Origin, EnemyPos, Trap);
	const vec2 Aim = CanStrike ? HammerAim : Duel::HookAim(Origin, EnemyPos, pEnemy->Core()->m_Vel, static_cast<float>(Tuning.m_HookFireSpeed), CCharacterCore::PhysicalSize() * Duel::HookMuzzleScale);
	if(!std::isfinite(Aim.x) || !std::isfinite(Aim.y) || length(Aim) < 0.01f)
		return false;
	Input.m_TargetX = static_cast<int>(normalize(Aim).x * 1000);
	Input.m_TargetY = static_cast<int>(normalize(Aim).y * 1000);
	const bool HookLineClear = pGame->Collision()->IntersectLine(Origin, EnemyPos, nullptr, nullptr) == 0 || pLocal->Core()->HookedPlayer() == Enemy;
	const bool PullAllowed = HookLineClear && g_Config.m_ClAutoPvpHook && !pLocal->Core()->m_HookHitDisabled &&
				 distance(Origin, EnemyPos) < static_cast<float>(Tuning.m_HookLength) &&
				 (distance(Origin, EnemyPos) > Duel::HookMinDistance || pLocal->Core()->HookedPlayer() == Enemy) && Duel::MayPull(Frozen || Protected, HasTrap, Origin, EnemyPos, Trap);
	const bool Pull = Duel::HookCommand(PullAllowed, pLocal->Core()->m_HookState == HOOK_RETRACTED,
		pLocal->Core()->m_HookState == HOOK_GRABBED && pLocal->Core()->HookedPlayer() != Enemy);
	const int Ticks = std::clamp(g_Config.m_ClAutoPvpPrediction * SERVER_TICK_SPEED / 1000, 4, Duel::MaxTicks);
	const unsigned Settings = static_cast<unsigned>(Ticks | (g_Config.m_ClAutoPvpJump << 8) | (Pull << 9) | (Frozen << 10) | (std::clamp(pLocal->Core()->m_HookState + 2, 0, 15) << 12) | (CanStrike << 11) | (g_Config.m_ClAutoPvpFullControl << 24) | (g_Config.m_ClAutoPvpContain << 25) | (Protected << 26) | (Guarding << 27) | ((pLocal->Core()->HookedPlayer() + 1) << 16));
	if(Goal != m_aDuelGoal[Dummy] || Settings != m_aDuelSettings[Dummy] || pLocal->Core()->m_Vel != m_aDuelVelocity[Dummy] || pEnemy->Core()->m_Vel != m_aDuelEnemyVelocity[Dummy] || Tick != m_aDuelTick[Dummy] || m_aDuelCachedTarget[Dummy] != Enemy || m_aDuelOrigin[Dummy] != Origin || m_aDuelEnemyPos[Dummy] != EnemyPos)
	{
		Duel::COutcome Best;
		CNetObj_PlayerInput BestInput = Input;
		int Count = 0;
		bool BestStrike = false;
		for(int Direction : {-1, 0, 1})
			for(int BrakeAfter : {0, Duel::BrakeStartTicks})
				for(int Jump = 0; Jump <= (g_Config.m_ClAutoPvpJump && (pLocal->IsGrounded() || !(pLocal->Core()->m_Jumped & 2)) && !m_aLastData[Dummy].m_Jump ? 1 : 0); ++Jump)
					for(int Hook = 0; Hook <= (Pull ? 1 : 0); ++Hook)
						for(int Shot = 0; Shot <= (CanStrike ? 1 : 0); ++Shot)
						{
							if(++Count > Duel::MaxCandidates)
								break;
							auto Candidate = Input;
							Candidate.m_Direction = Direction;
							Candidate.m_Jump = Jump;
							Candidate.m_Hook = Hook;
							if(Shot)
								Candidate.m_Fire = (Candidate.m_Fire + ((Candidate.m_Fire & 1) ? 2 : 1)) & INPUT_STATE_MASK;
							auto Outcome = Evaluate(pGame->m_PredictedWorld, Local, Enemy, Candidate, Goal, HasTrap, Trap, Ticks, BrakeAfter, g_Config.m_ClAutoPvpContain != 0, Guarding);
							Outcome.m_ActionPriority = Hook + (Shot && GoodStrike ? 2 : 0);
							Outcome.m_Value += Shot * Duel::AttackReward;
							Outcome.m_Value -= Jump * Duel::JumpCost + Hook * Duel::HookCost + (Direction != m_aLastData[Dummy].m_Direction ? Duel::SteeringCost : 0.0f);
							if(Duel::Better(Outcome, Best))
							{
								Best = Outcome;
								BestInput = Candidate;
								BestStrike = Shot != 0;
							}
						}
		m_aDuelGoal[Dummy] = Goal;
		m_aDuelStrike[Dummy] = BestStrike;
		m_aDuelTick[Dummy] = Tick;
		m_aDuelOrigin[Dummy] = Origin;
		m_aDuelEnemyPos[Dummy] = EnemyPos;
		m_aDuelCachedTarget[Dummy] = Enemy;
		m_aDuelPlan[Dummy] = BestInput;
		m_aDuelSafe[Dummy] = Best.m_SafeTicks;
		m_aDuelSettings[Dummy] = Settings;
		m_aDuelVelocity[Dummy] = pLocal->Core()->m_Vel;
		m_aDuelEnemyVelocity[Dummy] = pEnemy->Core()->m_Vel;
		if(Best.m_SafeTicks < 0)
		{
			m_aDuelTick[Dummy] = -1;
			return false;
		}
	}
	if(m_aDuelSafe[Dummy] <= 0)
	{
		Input.m_Direction = 0;
		Input.m_Jump = 0;
		Input.m_Hook = 0;
		return true;
	}
	Input.m_Direction = m_aDuelPlan[Dummy].m_Direction;
	Input.m_Jump = m_aDuelPlan[Dummy].m_Jump;
	Input.m_Hook = m_aDuelPlan[Dummy].m_Hook;
	if(HammerReady)
		Input.m_WantedWeapon = WEAPON_HAMMER + 1;
	if(m_aDuelStrike[Dummy] && CanStrike && Tick != m_aDuelFireTick[Dummy])
	{
		m_aHammerFire[Dummy].Pulse(INPUT_STATE_MASK);
		Input.m_Fire = m_aHammerFire[Dummy].Counter();
		m_aDuelFireTick[Dummy] = Tick;
	}
	m_aAimTarget[Dummy] = Enemy;
	return true;
}
