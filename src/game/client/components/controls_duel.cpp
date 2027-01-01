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
	bool FreezeAlong(CGameWorld &World, vec2 From, vec2 To, int Team, vec2 &Found)
	{
		if(Hazard(World, World.Collision()->GetPureMapIndex(From), Team, false))
		{
			Found = World.Collision()->GetPos(World.Collision()->GetPureMapIndex(From));
			return true;
		}
		for(int Index : World.Collision()->GetMapIndices(From, To, 16))
			if(Hazard(World, Index, Team, false))
			{
				Found = World.Collision()->GetPos(Index);
				return true;
			}
		if(Hazard(World, World.Collision()->GetPureMapIndex(To), Team, false))
		{
			Found = World.Collision()->GetPos(World.Collision()->GetPureMapIndex(To));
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
	bool TerrainAnchor(CGameWorld &World, CCharacter *pLocal, vec2 Goal, float Reach, vec2 &Anchor)
	{
		const vec2 Origin = pLocal->Core()->m_Pos;
		if(length(Goal - Origin) < 1 || Reach < 32)
			return false;
		const vec2 Desired = normalize(Goal - Origin);
		float Best = -1e20f;
		bool Found = false;
		for(int Ray = -4; Ray < 4; ++Ray)
		{
			const float Angle = std::atan2(Desired.y, Desired.x) + Ray * pi / 4;
			const vec2 Direction(std::cos(Angle), std::sin(Angle));
			vec2 Hit, Before;
			int Tele = 0;
			const int Tile = World.Collision()->IntersectLineTeleHook(Origin, Origin + Direction * Reach, &Hit, &Before, &Tele);
			if(!Tile || Tile == TILE_NOHOOK || Tele || dot(Direction, Desired) < 0.15f || distance(Origin, Hit) < 32)
				continue;
			vec2 CharacterHit;
			if(World.IntersectCharacter(Origin, Hit, 2.0f, CharacterHit, pLocal, pLocal->GetCid()))
				continue;
			const float Score = dot(Direction, Desired) * Reach - distance(Hit, Goal) * 0.25f + (Hit.y < Origin.y ? 24.0f : 0.0f);
			if(Score > Best)
			{
				Best = Score;
				Anchor = Hit;
				Found = true;
			}
		}
		if(pLocal->Core()->m_HookState == HOOK_GRABBED && pLocal->Core()->HookedPlayer() < 0)
		{
			const vec2 Delta = pLocal->Core()->m_HookPos - Origin;
			if(length(Delta) > 1 && dot(normalize(Delta), Desired) > 0.15f)
			{
				Anchor = pLocal->Core()->m_HookPos;
				Found = true;
			}
		}
		return Found;
	}
	Duel::COutcome Simulate(CGameWorld &Source, int Local, int Enemy, CNetObj_PlayerInput Input, vec2 Goal, bool HasHazard, vec2 Trap, int Ticks, Duel::CPattern Pattern, bool Contain, bool Guarding, bool TransferStrike, const std::array<int, Duel::MaxThreats> &Threats)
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
		const int InitialDirection = Input.m_Direction;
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
			if(Pattern.m_TurnAfter > 0 && Step >= Pattern.m_TurnAfter)
				Input.m_Direction = -InitialDirection;
			if(Pattern.m_ReleaseAfter > 0 && Step >= Pattern.m_ReleaseAfter)
				Input.m_Hook = 0;
			if(Pattern.m_BrakeAfter > 0 && Step >= Pattern.m_BrakeAfter)
				Input.m_Direction = Assist::BrakeDirection(pLocal->Core()->m_Vel.x);
			if(Contain && Input.m_Hook && pLocal->Core()->HookedPlayer() == Enemy)
				if(auto *pCaptive = World.GetCharacterById(Enemy); pCaptive &&
										   (pCaptive->m_FreezeTime || pCaptive->Core()->m_DeepFrozen || pCaptive->Core()->m_LiveFrozen || Hazard(World, World.Collision()->GetPureMapIndex(pCaptive->Core()->m_Pos), pLocal->Team(), false)) &&
										   !Duel::MayPull(true, HasHazard, pLocal->Core()->m_Pos, pCaptive->Core()->m_Pos, Trap))
					Input.m_Hook = 0;
			if(HasHazard && Input.m_Hook && pLocal->Core()->HookedPlayer() == Enemy)
				if(auto *pCaptive = World.GetCharacterById(Enemy); pCaptive && Duel::ReleaseThrow(pLocal->Core()->m_Pos, pCaptive->Core()->m_Pos, pCaptive->Core()->m_Vel, Trap))
					Input.m_Hook = 0;
			// Stress the plan against nearby opponents approaching, hooking and using
			// their currently held hammer. These inputs affect only the copied world.
			for(int Id : Threats)
			{
				auto *pThreat = World.GetCharacterById(Id);
				if(!pThreat || pThreat->m_FreezeTime || pThreat->Core()->m_DeepFrozen || pThreat->Core()->m_LiveFrozen)
					continue;
				auto ThreatInput = pThreat->GetInput();
				const vec2 Delta = pLocal->Core()->m_Pos - pThreat->Core()->m_Pos;
				const vec2 Aim = Duel::HookAim(pThreat->Core()->m_Pos, pLocal->Core()->m_Pos, pLocal->Core()->m_Vel, static_cast<float>(pThreat->Core()->m_Tuning.m_HookFireSpeed), CCharacterCore::PhysicalSize() * Duel::HookMuzzleScale);
				if(length(Aim) > 1)
				{
					ThreatInput.m_TargetX = static_cast<int>(normalize(Aim).x * 1000);
					ThreatInput.m_TargetY = static_cast<int>(normalize(Aim).y * 1000);
				}
				ThreatInput.m_Direction = std::abs(Delta.x) > 28 ? (Delta.x > 0 ? 1 : -1) : 0;
				ThreatInput.m_Jump = Step == 0 && Delta.y < -48 && pThreat->IsGrounded();
				const bool ThreatHookAllowed = length(Delta) < static_cast<float>(pThreat->Core()->m_Tuning.m_HookLength) && !pThreat->Core()->m_HookHitDisabled &&
							       !World.Collision()->IntersectLine(pThreat->Core()->m_Pos, pLocal->Core()->m_Pos, nullptr, nullptr);
				ThreatInput.m_Hook = Duel::HookCommand(ThreatHookAllowed, pThreat->Core()->m_HookState == HOOK_RETRACTED, pThreat->Core()->m_HookState == HOOK_GRABBED && pThreat->Core()->HookedPlayer() != Local);
				const bool Attack = pThreat->GetActiveWeapon() == WEAPON_HAMMER && !pThreat->HammerHitDisabled() && pThreat->GetReloadTimer() == 0 && length(Delta) < Duel::StrikeRange;
				if(Attack && length(Delta) > 1)
				{
					ThreatInput.m_TargetX = static_cast<int>(normalize(Delta).x * 1000);
					ThreatInput.m_TargetY = static_cast<int>(normalize(Delta).y * 1000);
				}
				ThreatInput.m_Fire = (ThreatInput.m_Fire + ((ThreatInput.m_Fire & 1) ? 1 : Attack ? 1 :
														    0)) &
						     INPUT_STATE_MASK;
				pThreat->OnDirectInput(&ThreatInput);
				pThreat->OnPredictedInput(&ThreatInput);
			}
			if(TransferStrike)
				if(auto *pCaptive = World.GetCharacterById(Enemy))
				{
					auto Escape = pCaptive->GetInput();
					Escape.m_Direction = Trap.x > pCaptive->Core()->m_Pos.x ? -1 : 1;
					Escape.m_Jump = Step % 2;
					Escape.m_Hook = 0;
					Escape.m_Fire = (Escape.m_Fire + (Escape.m_Fire & 1)) & INPUT_STATE_MASK;
					pCaptive->OnDirectInput(&Escape);
					pCaptive->OnPredictedInput(&Escape);
				}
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
				Result.m_EndsInsideFreeze = InsideFreeze;
				if(Contain && InsideFreeze)
					++Result.m_ContainedTicks;
				Result.m_FrozeEnemy = (Contain && InsideFreeze) || pEnemy->m_FreezeTime || pEnemy->Core()->m_DeepFrozen || pEnemy->Core()->m_LiveFrozen;
				if(Result.m_FrozeEnemy)
					Result.m_Value += Duel::FrozenReward;
				if(HasHazard && !InsideFreeze)
					Result.m_Value += Duel::TransferValue(InitialEnemy, pEnemy->Core()->m_Pos, pEnemy->Core()->m_Vel, Trap);
				for(int Id : Threats)
					if(auto *pThreat = World.GetCharacterById(Id); pThreat && !pThreat->m_FreezeTime && !pThreat->Core()->m_DeepFrozen && !pThreat->Core()->m_LiveFrozen)
						Result.m_Value -= std::max(0.0f, Duel::ThreatClearance - distance(Position, pThreat->Core()->m_Pos)) * Duel::ThreatWeight;
			}
		}
		return Result;
	}
}

void CControls::UpdateDuelArena()
{
	if(!g_Config.m_ClAutoPvpMap)
	{
		if(m_DuelArena.Stage() != Duel::CArena::EStage::EMPTY)
			m_DuelArena.Reset();
		m_ArenaScanTick = -1;
		return;
	}
	auto *pGame = GameClient();
	if(Client()->State() != IClient::STATE_ONLINE || !pGame->m_Snap.m_pLocalCharacter)
		return;
	auto &World = pGame->m_PredictedWorld;
	auto *pCollision = World.Collision();
	if(!pCollision || pCollision->GetWidth() <= 0 || pCollision->GetHeight() <= 0)
		return;
	const int Tick = World.m_GameTick;
	if(Tick == m_ArenaScanTick)
		return;
	m_ArenaScanTick = Tick;
	const int Local = pGame->m_Snap.m_LocalClientId;
	auto *pLocal = World.GetCharacterById(Local);
	if(!pLocal)
		return;
	const int Team = pLocal->Team();
	if(Team < 0 || Team >= NUM_DDRACE_TEAMS)
		return;
	if(!m_DuelArena.Matches(pCollision->GetWidth(), pCollision->GetHeight()))
	{
		m_DuelArena.Begin(pCollision->GetWidth(), pCollision->GetHeight());
		for(auto &Memory : m_aDuelRoute)
			Memory = {};
	}
	// Catalog potential switch freeze once; actual trap selection rechecks active tiles.
	// Timed switches must not restart a scan before it can finish.
	auto MapHazard = [&](int Index, bool IncludeDeath = true) {
		const auto Dangerous = [IncludeDeath](int Tile) { return Tile == TILE_FREEZE || Tile == TILE_DFREEZE || Tile == TILE_LFREEZE || (IncludeDeath && Tile == TILE_DEATH); };
		const int Type = pCollision->GetSwitchType(Index);
		return Dangerous(pCollision->GetTileIndex(Index)) || Dangerous(pCollision->GetFrontTileIndex(Index)) || (Dangerous(Type) && (Type != TILE_FREEZE || pCollision->GetSwitchDelay(Index) > 0));
	};
	auto InBounds = [&](vec2 P) { return P.x >= 0 && P.y >= 0 && P.x < pCollision->GetWidth() * 32.0f && P.y < pCollision->GetHeight() * 32.0f; };
	m_DuelArena.Update([&](int Index, vec2 Point) {
		unsigned char Flags = 0;
		const bool Solid = pCollision->CheckPoint(Point);
		const bool Tele = pCollision->IsTeleport(Index) || pCollision->IsEvilTeleport(Index) || pCollision->IsCheckTeleport(Index) || pCollision->IsCheckEvilTeleport(Index);
		if(Solid)
			Flags |= Duel::CArena::SOLID;
		if(Solid && pCollision->GetTileIndex(Index) != TILE_NOHOOK && pCollision->GetFrontTileIndex(Index) != TILE_NOHOOK)
			Flags |= Duel::CArena::HOOKABLE;
		if(MapHazard(Index, false))
			Flags |= Duel::CArena::FREEZE;
		if(pCollision->GetTileIndex(Index) == TILE_DEATH || pCollision->GetFrontTileIndex(Index) == TILE_DEATH)
			Flags |= Duel::CArena::DEATH;
		if(Tele || pCollision->IsSpeedup(Index))
			Flags |= Duel::CArena::ESCAPE;
		bool Safe = !Solid && !Tele && !(Flags & (Duel::CArena::FREEZE | Duel::CArena::DEATH)) && !pCollision->TestBox(Point, vec2(CCharacterCore::PhysicalSize(), CCharacterCore::PhysicalSize()));
		for(vec2 Offset : {vec2(-8, -8), vec2(8, -8), vec2(-8, 8), vec2(8, 8)})
			if(!InBounds(Point + Offset) || MapHazard(pCollision->GetPureMapIndex(Point + Offset)))
				Safe = false;
		if(Safe)
			Flags |= Duel::CArena::SAFE;
		if(Safe && pCollision->IsOnGround(Point, CCharacterCore::PhysicalSize()))
			Flags |= Duel::CArena::SUPPORTED;
		return Flags;
	});
}

vec2 CControls::DuelWaypoint(vec2 Origin, vec2 Goal, int Dummy, int Tick, int HookReach)
{
	auto &Memory = m_aDuelRoute[Dummy];
	if(Tick != Memory.m_Tick)
	{
		if(distance(Origin, Memory.m_Previous) < 1.5f && distance(Origin, Goal) > 48 && m_aLastData[Dummy].m_Direction)
			++Memory.m_Stuck;
		else
			Memory.m_Stuck = 0;
		Memory.m_Previous = Origin;
		Memory.m_Tick = Tick;
	}
	const int GoalCell = m_DuelArena.Cell(Goal);
	if(Memory.m_Goal != GoalCell || Memory.m_LastPlan < 0 || Tick < Memory.m_LastPlan || Tick - Memory.m_LastPlan >= 12 || Memory.m_Stuck >= 12)
	{
		int Blocked = -1;
		if(Memory.m_Stuck >= 12 && Memory.m_Path.m_Points.size() > 1)
			Blocked = m_DuelArena.Cell(Memory.m_Path.m_Points[1]);
		Memory.m_Path = m_DuelArena.Route(Origin, Goal, HookReach, Blocked, g_Config.m_ClAutoPvpJump != 0);
		Memory.m_Goal = GoalCell;
		Memory.m_LastPlan = Tick;
		Memory.m_Stuck = 0;
	}
	auto &Points = Memory.m_Path.m_Points;
	Duel::CArena::Advance(Points, Origin);
	if(Points.empty() || (Points.size() == 1 && !Memory.m_Path.m_Reached && distance(Origin, Points.front()) < 28))
		return Goal;
	vec2 Waypoint = Points.front();
	for(size_t I = 1; I < std::min<size_t>(Points.size(), 4); ++I)
		if(m_DuelArena.LineSafe(Origin, Points[I]))
			Waypoint = Points[I];
		else
			break;
	return Waypoint;
}

bool CControls::ApplyAutoDuel()
{
	UpdateDuelArena();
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
	std::array<int, Duel::MaxThreats> Threats;
	Threats.fill(-1);
	std::array<float, Duel::MaxThreats> ThreatDistances;
	ThreatDistances.fill(Duel::ThreatRange);
	bool UnderPressure = false;
	for(int Id = 0; Id < MAX_CLIENTS; ++Id)
	{
		if(Id == Local || Id == pGame->m_aLocalIds[!Dummy] || pGame->IsOtherTeam(Id) || !pLocal->CanCollide(Id))
			continue;
		auto *pOther = pGame->m_PredictedWorld.GetCharacterById(Id);
		if(!pOther || pOther->m_FreezeTime || pOther->Core()->m_DeepFrozen || pOther->Core()->m_LiveFrozen)
			continue;
		const float Distance = distance(Origin, pOther->Core()->m_Pos);
		if(!std::isfinite(Distance) || pGame->Collision()->IntersectLine(Origin, pOther->Core()->m_Pos, nullptr, nullptr))
			continue;
		UnderPressure |= Distance < Duel::PressureRange || pOther->Core()->HookedPlayer() == Local;
		for(int Slot = 0; Slot < Duel::MaxThreats; ++Slot)
			if(Distance < ThreatDistances[Slot])
			{
				for(int Shift = Duel::MaxThreats - 1; Shift > Slot; --Shift)
				{
					Threats[Shift] = Threats[Shift - 1];
					ThreatDistances[Shift] = ThreatDistances[Shift - 1];
				}
				Threats[Slot] = Id;
				ThreatDistances[Slot] = Distance;
				break;
			}
	}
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
		const bool Occluded = pGame->Collision()->IntersectLine(Origin, pOther->Core()->m_Pos, nullptr, nullptr) != 0;
		const bool FrozenTarget = pOther->m_FreezeTime || pOther->Core()->m_DeepFrozen || pOther->Core()->m_LiveFrozen;
		const float Score = Duel::TargetScore(Distance, FrozenTarget && g_Config.m_ClAutoPvpContain, Id == m_aDuelTarget[Dummy], UnderPressure, pOther->Core()->HookedPlayer() == Local) * (Occluded ? Duel::OccludedTargetPenalty : 1.0f);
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
				Trap = pGame->Collision()->GetPos(pGame->Collision()->GetPureMapIndex(Point));
				HasTrap = true;
			}
		}
	if(g_Config.m_ClAutoPvpMap && m_DuelArena.Ready() && (!m_aDuelContainment[Dummy].m_Active || (Frozen && !Hazard(pGame->m_PredictedWorld, pGame->Collision()->GetPureMapIndex(EnemyPos), pLocal->Team(), false))))
	{
		const auto Pocket = m_DuelArena.BestTrap(EnemyPos, Origin, g_Config.m_ClAutoPvpRange * 1.25f, [&](int Index) { return Hazard(pGame->m_PredictedWorld, Index, pLocal->Team(), false); }, [&](vec2 Mouth) { return !pGame->Collision()->IntersectLine(EnemyPos, Mouth, nullptr, nullptr); });
		if(Pocket.m_Found)
		{
			HasTrap = true;
			Trap = Pocket.m_Entry;
		}
	}
	const bool InsideFreeze = Hazard(pGame->m_PredictedWorld, pGame->Collision()->GetPureMapIndex(EnemyPos), pLocal->Team(), false);
	vec2 CaptureTile;
	const bool ImpendingFreeze = FreezeAlong(pGame->m_PredictedWorld, EnemyPos, EnemyPos + pEnemy->Core()->m_Vel, pLocal->Team(), CaptureTile);
	auto &Containment = m_aDuelContainment[Dummy];
	if(g_Config.m_ClAutoPvpContain)
		Containment.Observe(Enemy, Tick, Frozen, InsideFreeze || ImpendingFreeze, EnemyPos, HasTrap || ImpendingFreeze, ImpendingFreeze ? CaptureTile : Trap);
	if(Frozen && !InsideFreeze && !ImpendingFreeze && HasTrap)
		Containment.m_Anchor = Trap;
	if(g_Config.m_ClAutoPvpContain && Containment.m_Active &&
		Hazard(pGame->m_PredictedWorld, pGame->Collision()->GetPureMapIndex(Containment.m_Anchor), pLocal->Team(), false) &&
		(InsideFreeze || !pGame->Collision()->IntersectLine(EnemyPos, Containment.m_Anchor, nullptr, nullptr)))
	{
		HasTrap = true;
		Trap = Containment.m_Anchor;
	}
	const vec2 GuardSeed = HasTrap ? Trap : EnemyPos;
	if(InsideFreeze && g_Config.m_ClAutoPvpMap && m_DuelArena.Ready())
	{
		vec2 Interior;
		if(m_DuelArena.Interior(EnemyPos, Interior) && Hazard(pGame->m_PredictedWorld, pGame->Collision()->GetPureMapIndex(Interior), pLocal->Team(), false))
		{
			Trap = Interior;
			HasTrap = true;
		}
	}
	const bool Protected = g_Config.m_ClAutoPvpContain && Containment.Protect(Tick, Frozen, InsideFreeze || ImpendingFreeze);
	m_aDuelProtect[Dummy] = Protected;
	const bool PushingFrozen = Frozen && !InsideFreeze && !ImpendingFreeze && HasTrap && g_Config.m_ClAutoPvpMap;
	vec2 Goal = Duel::Stance(Origin, EnemyPos, HasTrap, Trap, PushingFrozen ? Duel::FrozenPushSpacing : Frozen ? Duel::FrozenStandOff :
														     Duel::StandOff);
	bool Guarding = false;
	if(Protected && HasTrap && !PushingFrozen && !UnderPressure)
	{
		const auto Exit = GuardExit(pGame->m_PredictedWorld, Origin, EnemyPos, GuardSeed, pEnemy->Core()->m_Vel, pLocal->Team());
		if(Exit.m_Found)
		{
			Goal = Exit.m_Guard;
			Guarding = true;
		}
	}

	const auto &Tuning = pGame->m_aTuning[Dummy];
	const bool HookLineClear = pGame->Collision()->IntersectLine(Origin, EnemyPos, nullptr, nullptr) == 0 || pLocal->Core()->HookedPlayer() == Enemy;
	// From the far bank, keep a safe footing and pull across the freeze instead
	// of trying to walk through it to reach the hammer stance.
	const bool PullAcross = HasTrap && !InsideFreeze && HookLineClear && g_Config.m_ClAutoPvpHook &&
				distance(Origin, EnemyPos) > Duel::HookMinDistance && distance(Origin, EnemyPos) < static_cast<float>(Tuning.m_HookLength) &&
				Duel::PullAligned(Origin, EnemyPos, Trap);
	if(PullAcross && !UnderPressure)
		Goal = Origin;
	else if(Frozen && !InsideFreeze && HasTrap && g_Config.m_ClAutoPvpHook && !UnderPressure)
	{
		vec2 Setup;
		if(Duel::PullSetup(EnemyPos, Trap, Setup) &&
			!pGame->Collision()->IntersectLine(EnemyPos, Setup, nullptr, nullptr) &&
			!pGame->Collision()->TestBox(Setup, vec2(CCharacterCore::PhysicalSize(), CCharacterCore::PhysicalSize())))
		{
			bool Safe = true;
			for(vec2 Offset : {vec2(0, 0), vec2(-14, -14), vec2(14, -14), vec2(-14, 14), vec2(14, 14)})
				Safe &= Setup.x + Offset.x >= 0 && Setup.y + Offset.y >= 0 &&
					Setup.x + Offset.x < pGame->Collision()->GetWidth() * Duel::TileSize && Setup.y + Offset.y < pGame->Collision()->GetHeight() * Duel::TileSize &&
					!Hazard(pGame->m_PredictedWorld, pGame->Collision()->GetPureMapIndex(Setup + Offset), pLocal->Team());
			if(Safe)
				Goal = Setup;
		}
	}
	const bool Routing = g_Config.m_ClAutoPvpMap && m_DuelArena.Ready() &&
			     (distance(Origin, Goal) > 64 && (!m_DuelArena.LineSafe(Origin, Goal) || Goal.y < Origin.y - 64));
	if(Routing)
		Goal = DuelWaypoint(Origin, Goal, Dummy, Tick, g_Config.m_ClAutoPvpHook ? std::clamp(static_cast<int>(static_cast<float>(Tuning.m_HookLength) / 32), 0, 16) : 0);
	vec2 HammerAim;
	const bool TransferStrike = Frozen && !InsideFreeze && !ImpendingFreeze && HasTrap && g_Config.m_ClAutoPvpTransfer && Duel::MayStrike(false, true, Origin, EnemyPos, Trap);
	const bool CanStrike = ((!Frozen && !Protected) || TransferStrike) && HammerReady && pLocal->GetActiveWeapon() == WEAPON_HAMMER && pLocal->GetReloadTimer() == 0 && Tick != m_aDuelFireTick[Dummy] &&
			       Assist::HammerTarget(Origin + pLocal->Core()->m_Vel, EnemyPos + pEnemy->Core()->m_Vel, Duel::StrikeRange, CCharacterCore::PhysicalSize(), HammerAim);
	const bool GoodStrike = CanStrike && Duel::MayStrike(false, HasTrap, Origin, EnemyPos, Trap);
	const vec2 Aim = CanStrike ? HammerAim : Duel::HookAim(Origin, EnemyPos, pEnemy->Core()->m_Vel, static_cast<float>(Tuning.m_HookFireSpeed), CCharacterCore::PhysicalSize() * Duel::HookMuzzleScale);
	if(!std::isfinite(Aim.x) || !std::isfinite(Aim.y) || length(Aim) < 0.01f)
		return false;
	Input.m_TargetX = static_cast<int>(normalize(Aim).x * 1000);
	Input.m_TargetY = static_cast<int>(normalize(Aim).y * 1000);
	const bool ReleaseThrow = HasTrap && Duel::ReleaseThrow(Origin, EnemyPos, pEnemy->Core()->m_Vel, Trap);
	const bool PullAllowed = !ReleaseThrow && HookLineClear && g_Config.m_ClAutoPvpHook && !pLocal->Core()->m_HookHitDisabled &&
				 distance(Origin, EnemyPos) < static_cast<float>(Tuning.m_HookLength) &&
				 (distance(Origin, EnemyPos) > Duel::HookMinDistance || pLocal->Core()->HookedPlayer() == Enemy) && Duel::MayPull(Frozen || Protected, HasTrap, Origin, EnemyPos, Trap);
	const bool Pull = Duel::HookCommand(PullAllowed, pLocal->Core()->m_HookState == HOOK_RETRACTED,
		pLocal->Core()->m_HookState == HOOK_GRABBED && pLocal->Core()->HookedPlayer() != Enemy);
	vec2 WallAnchor;
	const bool Terrain = Routing && !CanStrike && g_Config.m_ClAutoPvpHook &&
			     TerrainAnchor(pGame->m_PredictedWorld, pLocal, Goal, static_cast<float>(Tuning.m_HookLength), WallAnchor);
	const int Ticks = TransferStrike && CanStrike ? Duel::TransferTicks : std::clamp(g_Config.m_ClAutoPvpPrediction * SERVER_TICK_SPEED / 1000, 4, Duel::MaxTicks);
	const unsigned Settings = static_cast<unsigned>(Ticks | (g_Config.m_ClAutoPvpJump << 8) | (Pull << 9) | (Frozen << 10) | (std::clamp(pLocal->Core()->m_HookState + 2, 0, 15) << 12) | (CanStrike << 11) | (g_Config.m_ClAutoPvpFullControl << 24) | (g_Config.m_ClAutoPvpContain << 25) | (Protected << 26) | (Guarding << 27) | (Routing << 28) | (Terrain << 29) | (TransferStrike << 30) | ((pLocal->Core()->HookedPlayer() + 1) << 16));
	if(Goal != m_aDuelGoal[Dummy] || Settings != m_aDuelSettings[Dummy] || pLocal->Core()->m_Vel != m_aDuelVelocity[Dummy] || pEnemy->Core()->m_Vel != m_aDuelEnemyVelocity[Dummy] || Tick != m_aDuelTick[Dummy] || m_aDuelCachedTarget[Dummy] != Enemy || m_aDuelOrigin[Dummy] != Origin || m_aDuelEnemyPos[Dummy] != EnemyPos)
	{
		Duel::COutcome Best;
		CNetObj_PlayerInput BestInput = Input;
		int Count = 0;
		bool BestStrike = false, BestTerrain = false;
		auto &Sequence = m_aDuelSequence[Dummy];
		bool Continuing = false;
		Duel::CPattern BestPattern{};
		if(Sequence.Usable(Tick, Enemy, Frozen, UnderPressure, Goal) && !CanStrike && !InsideFreeze && !ImpendingFreeze &&
			(!Sequence.m_Jump || g_Config.m_ClAutoPvpJump) && (!Sequence.m_Hook || g_Config.m_ClAutoPvpHook) && (!Sequence.m_Wall || Terrain))
		{
			auto Candidate = Input;
			Candidate.m_Direction = Sequence.Direction(Tick, Assist::BrakeDirection(pLocal->Core()->m_Vel.x));
			Candidate.m_Jump = Sequence.Jump(Tick);
			Candidate.m_Hook = Sequence.Hook(Tick);
			if(Sequence.m_Wall)
			{
				const vec2 Delta = normalize(WallAnchor - Origin);
				Candidate.m_TargetX = static_cast<int>(Delta.x * 1000);
				Candidate.m_TargetY = static_cast<int>(Delta.y * 1000);
			}
			const auto Outcome = Simulate(pGame->m_PredictedWorld, Local, Enemy, Candidate, Goal, HasTrap, Trap, Ticks, Sequence.Remaining(Tick), g_Config.m_ClAutoPvpContain != 0, Guarding || Routing || PullAcross, false, Threats);
			if(Outcome.m_SafeTicks == Ticks)
			{
				Best = Outcome;
				BestInput = Candidate;
				BestTerrain = Sequence.m_Wall && Candidate.m_Hook;
				Continuing = true;
			}
		}
		if(!Continuing)
			for(int AimChoice = 0; AimChoice <= (Terrain ? 1 : 0); ++AimChoice)
				for(int Direction : {-1, 0, 1})
					for(const auto Pattern : Duel::Patterns)
						for(int Jump = 0; Jump <= (g_Config.m_ClAutoPvpJump && (pLocal->IsGrounded() || !(pLocal->Core()->m_Jumped & 2)) && !m_aLastData[Dummy].m_Jump ? 1 : 0); ++Jump)
							for(int Hook = 0; Hook <= ((AimChoice ? Terrain : Pull) ? 1 : 0); ++Hook)
								for(int Shot = 0; Shot <= (CanStrike ? 1 : 0); ++Shot)
								{
									if((Pattern.m_ReleaseAfter && !Hook) || (Pattern.m_TurnAfter && !Direction))
										continue;
									if(++Count > Duel::MaxCandidates)
										break;
									auto Candidate = Input;
									Candidate.m_Direction = Direction;
									Candidate.m_Jump = Jump;
									Candidate.m_Hook = Hook;
									if(AimChoice)
									{
										const vec2 Delta = normalize(WallAnchor - Origin);
										Candidate.m_TargetX = static_cast<int>(Delta.x * 1000);
										Candidate.m_TargetY = static_cast<int>(Delta.y * 1000);
									}
									if(Shot)
										Candidate.m_Fire = (Candidate.m_Fire + ((Candidate.m_Fire & 1) ? 2 : 1)) & INPUT_STATE_MASK;
									auto Outcome = Simulate(pGame->m_PredictedWorld, Local, Enemy, Candidate, Goal, HasTrap, Trap, Ticks, Pattern, g_Config.m_ClAutoPvpContain || (TransferStrike && Shot), Guarding || Routing || PullAcross, TransferStrike && Shot, Threats);
									if(TransferStrike && Shot && !Duel::TransferStrikeAccepted(Outcome, Ticks))
										continue;
									Outcome.m_ActionPriority = !HasTrap && !Routing && !AimChoice ? Hook + (Shot && GoodStrike ? 2 : 0) : 0;
									Outcome.m_Value += Shot * Duel::AttackReward;
									Outcome.m_Value -= Jump * Duel::JumpCost + Hook * Duel::HookCost + (Direction != m_aLastData[Dummy].m_Direction ? Duel::SteeringCost : 0.0f);
									if(Duel::Better(Outcome, Best))
									{
										Best = Outcome;
										BestInput = Candidate;
										BestPattern = Pattern;
										BestStrike = Shot != 0;
										BestTerrain = AimChoice != 0 && Hook != 0;
									}
								}
		// An adversarial projection can reject every first tick. Recheck four
		// evasive actions against observed inputs rather than freezing in place.
		if(Best.m_SafeTicks <= 0 && UnderPressure)
		{
			std::array<int, Duel::MaxThreats> Observed;
			Observed.fill(-1);
			vec2 EscapeGoal = Origin;
			if(auto *pThreat = pGame->m_PredictedWorld.GetCharacterById(Threats[0]); pThreat && distance(Origin, pThreat->Core()->m_Pos) > 1)
				EscapeGoal += normalize(Origin - pThreat->Core()->m_Pos) * Duel::SequenceGoalTolerance;
			for(int Direction : {-1, 1})
				for(int Jump = 0; Jump <= (g_Config.m_ClAutoPvpJump && (pLocal->IsGrounded() || !(pLocal->Core()->m_Jumped & 2)) && !m_aLastData[Dummy].m_Jump ? 1 : 0); ++Jump)
				{
					auto Candidate = Input;
					Candidate.m_Direction = Direction;
					Candidate.m_Jump = Jump;
					Candidate.m_Hook = 0;
					const auto Outcome = Simulate(pGame->m_PredictedWorld, Local, Enemy, Candidate, EscapeGoal, HasTrap, Trap, Ticks, {}, g_Config.m_ClAutoPvpContain != 0, true, false, Observed);
					if(Duel::Better(Outcome, Best))
					{
						Best = Outcome;
						BestInput = Candidate;
						BestStrike = BestTerrain = false;
						BestPattern = {};
					}
				}
		}
		if(!Continuing)
		{
			Sequence = {};
			if(Best.m_SafeTicks == Ticks && (BestPattern.m_TurnAfter || BestPattern.m_ReleaseAfter))
				Sequence = {Tick, Enemy, BestInput.m_Direction, BestInput.m_Jump, BestInput.m_Hook, Frozen, UnderPressure, BestTerrain, Goal, BestPattern};
		}
		m_aDuelTerrainPlan[Dummy] = BestTerrain;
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
	Input.m_Hook = ReleaseThrow && !m_aDuelTerrainPlan[Dummy] ? 0 : m_aDuelPlan[Dummy].m_Hook;
	if(m_aDuelTerrainPlan[Dummy] && Input.m_Hook)
	{
		Input.m_TargetX = m_aDuelPlan[Dummy].m_TargetX;
		Input.m_TargetY = m_aDuelPlan[Dummy].m_TargetY;
	}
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
