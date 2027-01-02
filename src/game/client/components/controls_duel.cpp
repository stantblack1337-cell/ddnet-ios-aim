#include "controls.h"
#include "duel_helpers.h"
#include "duel_simulation.h"

#include <base/log.h>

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
	using Duel::Hazard;
	using Duel::Simulate;
	using Duel::TerrainAnchor;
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
}

void CControls::UpdateDuelArena()
{
	if(!g_Config.m_ClAutoPvpMap && !(g_Config.m_ClAutoPvp && g_Config.m_ClAutoPvpRoam) && !g_Config.m_ClDummyDuel && !(g_Config.m_ClCompanion && g_Config.m_ClCompanionTargetMode))
	{
		if(m_DuelArena.Stage() != Duel::CArena::EStage::EMPTY)
			m_DuelArena.Reset();
		m_ArenaScanTick = -1;
		return;
	}
	auto *pGame = GameClient();
	if(Client()->State() != IClient::STATE_ONLINE || (!pGame->m_Snap.m_pLocalCharacter && !g_Config.m_ClDummyDuel))
		return;
	auto &World = pGame->m_PredictedWorld;
	auto *pCollision = World.Collision();
	if(!pCollision || pCollision->GetWidth() <= 0 || pCollision->GetHeight() <= 0)
		return;
	const int Tick = World.m_GameTick;
	if(Tick == m_ArenaScanTick)
		return;
	m_ArenaScanTick = Tick;
	int Local = pGame->m_aLocalIds[g_Config.m_ClDummy];
	if(!World.GetCharacterById(Local) && g_Config.m_ClDummyDuel)
		Local = pGame->m_aLocalIds[!g_Config.m_ClDummy];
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

bool CControls::ApplyAutoDuel(int Slot, CGameWorld *pOverride)
{
	UpdateDuelArena();
	const int Dummy = Slot < 0 ? g_Config.m_ClDummy : Slot;
	const bool AutonomousDummy = Slot >= 0;
	const bool FullControl = AutonomousDummy || g_Config.m_ClAutoPvpFullControl;
	m_aDuelTransitActive[Dummy] = false;
	m_aDuelProtect[Dummy] = false;
	if(!g_Config.m_ClAutoPvpContain)
		m_aDuelContainment[Dummy].Reset();
	auto *pGame = GameClient();
	auto &World = pOverride ? *pOverride : pGame->m_PredictedWorld;
	auto &Input = m_aInputData[Dummy];
	const bool ManualWeapon = m_aDuelManualWeapon[Dummy] >= 0 && Input.m_WantedWeapon != m_aDuelManualWeapon[Dummy];
	m_aDuelManualWeapon[Dummy] = Input.m_WantedWeapon;
	const int Local = pOverride ? World.m_LocalClientId : pGame->m_aLocalIds[Dummy];
	if(!(AutonomousDummy ? g_Config.m_ClDummyDuel : g_Config.m_ClAutoPvp) || Client()->State() != IClient::STATE_ONLINE || Local < 0 || Local >= MAX_CLIENTS ||
		(!AutonomousDummy && (!pGame->m_Snap.m_pLocalCharacter || pGame->m_Snap.m_SpecInfo.m_Active)) || pGame->IsWorldPaused())
	{
		m_aDuelTarget[Dummy] = -1;
		m_aDuelContainment[Dummy].Reset();
		m_aDuelTick[Dummy] = -1;
		return false;
	}
	const int Tick = World.m_GameTick;
	if(!FullControl && (Input.m_Direction || Input.m_Jump || Input.m_Hook || (Input.m_Fire & 1) ||
				   ManualWeapon || Input.m_NextWeapon != m_aLastData[Dummy].m_NextWeapon || Input.m_PrevWeapon != m_aLastData[Dummy].m_PrevWeapon))
	{
		m_aDuelResume[Dummy] = Tick + g_Config.m_ClAutoPvpManualPause * SERVER_TICK_SPEED / 1000;
		m_aDuelTick[Dummy] = -1;
		return false;
	}
	if(!FullControl && Tick < m_aDuelResume[Dummy])
		return false;
	auto *pLocal = World.GetCharacterById(Local);
	if(!pLocal || pLocal->Core()->m_DeepFrozen || pLocal->Core()->m_LiveFrozen)
		return false;
	int EntityCount = 0;
	for(int Type = 0; Type < CGameWorld::NUM_ENTTYPES; ++Type)
		if(CGameWorld::IsMovementEntityType(Type))
			for(auto *pEntity = World.FindFirst(Type); pEntity; pEntity = pEntity->TypeNext())
				if(++EntityCount > Duel::MaxEntities)
					return false;
	const bool HammerReady = pLocal->GetWeaponGot(WEAPON_HAMMER) && pLocal->GetWeaponAmmo(WEAPON_HAMMER) != 0 && !pLocal->HammerHitDisabled();
	if(FullControl)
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
		if(Id == Local || pGame->IsOwnedTee(Id) || !pLocal->CanCollide(Id))
			continue;
		auto *pOther = World.GetCharacterById(Id);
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
		if(Id == Local || pGame->IsOwnedTee(Id) || (!AutonomousDummy && !pGame->m_Snap.m_aCharacters[Id].m_Active) || !pLocal->CanCollide(Id))
			continue;
		auto *pOther = World.GetCharacterById(Id);
		if(!pOther || pOther->Core()->m_Super || pOther->Core()->m_Invincible)
			continue;
		const float Distance = distance(Origin, pOther->Core()->m_Pos);
		if(!std::isfinite(Distance) || Distance > g_Config.m_ClAutoPvpRange)
			continue;
		const bool Occluded = pGame->Collision()->IntersectLine(Origin, pOther->Core()->m_Pos, nullptr, nullptr) != 0;
		const bool FrozenTarget = pOther->m_FreezeTime || pOther->Core()->m_DeepFrozen || pOther->Core()->m_LiveFrozen;
		const float Score = AutonomousDummy ? Distance : Duel::TargetScore(Distance, FrozenTarget && g_Config.m_ClAutoPvpContain, Id == m_aDuelTarget[Dummy], UnderPressure, pOther->Core()->HookedPlayer() == Local) * (Occluded ? Duel::OccludedTargetPenalty : 1.0f);
		if(Score < BestDistance)
		{
			BestDistance = Score;
			Enemy = Id;
		}
	}
	if(AutonomousDummy)
		Enemy = Duel::NearestOpponent(World, Local, pGame->m_aLocalIds[!Dummy], g_Config.m_ClDummyDuelRange, pGame->OwnedTeeIds());
	m_aDuelTarget[Dummy] = Enemy;
	if(Enemy < 0)
	{
		m_aDuelContainment[Dummy].Reset();
		m_aDuelTick[Dummy] = -1;
		return FullControl && ApplyPatrol(Input, Dummy, AutonomousDummy ? g_Config.m_ClDummyDuelRoam : g_Config.m_ClAutoPvpRoam, pOverride);
	}
	m_aPatrol[Dummy].m_HasGoal = false;

	const auto *pEnemy = World.GetCharacterById(Enemy);
	const vec2 EnemyPos = pEnemy->Core()->m_Pos;
	if(FullControl && ApplySoloTransit(Input, Dummy, Enemy, EnemyPos, pOverride))
		return true;
	if(pLocal->m_FreezeTime)
		return false;
	const bool Frozen = pEnemy->m_FreezeTime || pEnemy->Core()->m_DeepFrozen || pEnemy->Core()->m_LiveFrozen;
	vec2 Trap(0, 0);
	bool HasTrap = false;
	float HazardDistance = Duel::HazardSearch;
	for(int Y = -Duel::TrapGridRadius; Y <= Duel::TrapGridRadius; ++Y)
		for(int X = -Duel::TrapGridRadius; X <= Duel::TrapGridRadius; ++X)
		{
			const vec2 Point = EnemyPos + vec2(X * Duel::TileSize, Y * Duel::TileSize);
			const float Distance = distance(Point, EnemyPos);
			if(Distance < HazardDistance && Hazard(World, pGame->Collision()->GetPureMapIndex(Point), pLocal->Team(), false) &&
				!pGame->Collision()->IntersectLine(EnemyPos, Point, nullptr, nullptr))
			{
				HazardDistance = Distance;
				Trap = pGame->Collision()->GetPos(pGame->Collision()->GetPureMapIndex(Point));
				HasTrap = true;
			}
		}
	if(g_Config.m_ClAutoPvpMap && m_DuelArena.Ready() && (!m_aDuelContainment[Dummy].m_Active || (Frozen && !Hazard(World, pGame->Collision()->GetPureMapIndex(EnemyPos), pLocal->Team(), false))))
	{
		const auto Pocket = m_DuelArena.BestTrap(EnemyPos, Origin, g_Config.m_ClAutoPvpRange * 1.25f, [&](int Index) { return Hazard(World, Index, pLocal->Team(), false); }, [&](vec2 Mouth) { return !pGame->Collision()->IntersectLine(EnemyPos, Mouth, nullptr, nullptr); });
		if(Pocket.m_Found)
		{
			HasTrap = true;
			Trap = Pocket.m_Entry;
		}
	}
	const bool InsideFreeze = Hazard(World, pGame->Collision()->GetPureMapIndex(EnemyPos), pLocal->Team(), false);
	vec2 CaptureTile;
	const bool ImpendingFreeze = FreezeAlong(World, EnemyPos, EnemyPos + pEnemy->Core()->m_Vel, pLocal->Team(), CaptureTile);
	auto &Containment = m_aDuelContainment[Dummy];
	if(g_Config.m_ClAutoPvpContain)
		Containment.Observe(Enemy, Tick, Frozen, InsideFreeze || ImpendingFreeze, EnemyPos, HasTrap || ImpendingFreeze, ImpendingFreeze ? CaptureTile : Trap);
	if(Frozen && !InsideFreeze && !ImpendingFreeze && HasTrap)
		Containment.m_Anchor = Trap;
	if(g_Config.m_ClAutoPvpContain && Containment.m_Active &&
		Hazard(World, pGame->Collision()->GetPureMapIndex(Containment.m_Anchor), pLocal->Team(), false) &&
		(InsideFreeze || !pGame->Collision()->IntersectLine(EnemyPos, Containment.m_Anchor, nullptr, nullptr)))
	{
		HasTrap = true;
		Trap = Containment.m_Anchor;
	}
	const vec2 GuardSeed = HasTrap ? Trap : EnemyPos;
	if(InsideFreeze && g_Config.m_ClAutoPvpMap && m_DuelArena.Ready())
	{
		vec2 Interior;
		if(m_DuelArena.Interior(EnemyPos, Interior) && Hazard(World, pGame->Collision()->GetPureMapIndex(Interior), pLocal->Team(), false))
		{
			Trap = Interior;
			HasTrap = true;
		}
	}
	const bool Protected = g_Config.m_ClAutoPvpContain && Containment.Protect(Tick, Frozen, InsideFreeze || ImpendingFreeze);
	m_aDuelProtect[Dummy] = Protected;
	const bool PushingFrozen = Frozen && !InsideFreeze && !ImpendingFreeze && HasTrap && g_Config.m_ClAutoPvpMap;
	vec2 Goal = Duel::Stance(Origin, EnemyPos, HasTrap, Trap, PushingFrozen ? (g_Config.m_ClAutoPvpTechnique ? Duel::FrozenStandOff : Duel::FrozenPushSpacing) : Frozen ? Duel::FrozenStandOff :
																					      Duel::StandOff);
	bool Guarding = false;
	if(Protected && HasTrap && !PushingFrozen && !UnderPressure)
	{
		const auto Exit = GuardExit(World, Origin, EnemyPos, GuardSeed, pEnemy->Core()->m_Vel, pLocal->Team());
		if(Exit.m_Found)
		{
			Goal = Exit.m_Guard;
			Guarding = true;
		}
	}

	const auto &Tuning = *World.GetTuning(pLocal->GetOverriddenTuneZone());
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
					!Hazard(World, pGame->Collision()->GetPureMapIndex(Setup + Offset), pLocal->Team());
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
	const bool ActiveMotion = g_Config.m_ClAutoPvpMotion && !Frozen && !Protected && !Guarding;
	const bool Mobility = (ActiveMotion && distance(Origin, EnemyPos) < Duel::CombatReach) || Routing || (distance(Origin, EnemyPos) > 128 && (EnemyPos.y < Origin.y - 48 || UnderPressure || length(pLocal->Core()->m_Vel) < 3));
	const bool Terrain = Mobility && !CanStrike && g_Config.m_ClAutoPvpHook &&
			     TerrainAnchor(World, Local, ActiveMotion && !Routing ? Origin + vec2(EnemyPos.x > Origin.x ? 72 : -72, -192) : Goal, static_cast<float>(Tuning.m_HookLength), WallAnchor);
	const bool Momentum = HasTrap && (length(pLocal->Core()->m_Vel) >= Duel::MomentumSpeed || length(pEnemy->Core()->m_Vel) >= Duel::MomentumSpeed || pLocal->Core()->HookedPlayer() == Enemy);
	const int BaseTicks = TransferStrike && CanStrike ? Duel::TransferTicks : Momentum ? Duel::MomentumTicks :
											     std::clamp(g_Config.m_ClAutoPvpPrediction * SERVER_TICK_SPEED / 1000, 4, Duel::MaxTicks);
	const int Ticks = ActiveMotion ? std::max(BaseTicks, Duel::MotionHorizon) : BaseTicks;
	const unsigned Settings = static_cast<unsigned>(Ticks | (g_Config.m_ClAutoPvpJump << 8) | (Pull << 9) | (Frozen << 10) | (std::clamp(pLocal->Core()->m_HookState + 2, 0, 15) << 12) | (CanStrike << 11) | (g_Config.m_ClAutoPvpFullControl << 24) | (g_Config.m_ClAutoPvpContain << 25) | (Protected << 26) | (Guarding << 27) | (static_cast<unsigned>(g_Config.m_ClAutoPvpMotion) << 31) | (Routing << 28) | (Terrain << 29) | (TransferStrike << 30) | ((pLocal->Core()->HookedPlayer() + 1) << 16));
	if(Goal != m_aDuelGoal[Dummy] || Settings != m_aDuelSettings[Dummy] || pLocal->Core()->m_Vel != m_aDuelVelocity[Dummy] || pEnemy->Core()->m_Vel != m_aDuelEnemyVelocity[Dummy] || Tick != m_aDuelTick[Dummy] || m_aDuelCachedTarget[Dummy] != Enemy || m_aDuelOrigin[Dummy] != Origin || m_aDuelEnemyPos[Dummy] != EnemyPos)
	{
		Duel::COutcome Best;
		CNetObj_PlayerInput BestInput = Input;
		bool BestStrike = false, BestTerrain = false;
		auto &Sequence = m_aDuelSequence[Dummy];
		bool Continuing = false;
		Duel::CPattern BestPattern{};
		if(Sequence.Usable(Tick, Enemy, Frozen, UnderPressure, Goal, EnemyPos) && !InsideFreeze && !ImpendingFreeze &&
			(!(Sequence.m_Jump || Sequence.m_Pattern.m_JumpAfter) || g_Config.m_ClAutoPvpJump) && (!(Sequence.m_Hook || Sequence.m_Pattern.m_RehookAfter) || g_Config.m_ClAutoPvpHook) && (!Sequence.m_Wall || Terrain) && (!Sequence.m_Pattern.m_JumpAfter || g_Config.m_ClAutoPvpMotion))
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
			auto Outcome = Simulate(World, Local, Enemy, Candidate, Goal, HasTrap, Trap, Ticks, Sequence.Remaining(Tick), g_Config.m_ClAutoPvpContain != 0, Guarding || Routing || PullAcross, false, Threats);
			bool StrikeNow = false;
			if(CanStrike && !Sequence.m_Wall)
			{
				auto Attack = Candidate;
				Attack.m_Fire = (Attack.m_Fire + ((Attack.m_Fire & 1) ? 2 : 1)) & INPUT_STATE_MASK;
				auto AttackOutcome = Simulate(World, Local, Enemy, Attack, Goal, HasTrap, Trap, Ticks, Sequence.Remaining(Tick), g_Config.m_ClAutoPvpContain || TransferStrike, Guarding || Routing || PullAcross, TransferStrike, Threats);
				AttackOutcome.m_Value += Duel::AttackReward;
				if(!Duel::TechniqueAccepted(AttackOutcome, g_Config.m_ClAutoPvpTechnique != 0))
					AttackOutcome.m_SafeTicks = -1;
				if((!TransferStrike || Duel::TransferStrikeAccepted(AttackOutcome, Ticks)) && Duel::Better(AttackOutcome, Outcome))
				{
					Outcome = AttackOutcome;
					Candidate = Attack;
					StrikeNow = true;
				}
			}
			if(Duel::TechniqueAccepted(Outcome, g_Config.m_ClAutoPvpTechnique != 0) && Outcome.m_SafeTicks == Ticks)
			{
				Best = Outcome;
				BestInput = Candidate;
				BestTerrain = Sequence.m_Wall && Candidate.m_Hook;
				BestStrike = StrikeNow;
				Continuing = true;
			}
		}
		struct CElite
		{
			Duel::COutcome m_Outcome;
			CNetObj_PlayerInput m_Input{};
			Duel::CPattern m_Pattern{};
			bool m_Strike = false, m_Wall = false;
		};
		std::array<CElite, Duel::ElitePlans> Elites;

		const bool Search = !Continuing || Tick % Duel::MotionReviewTicks == 0;
		const bool JumpAllowed = g_Config.m_ClAutoPvpJump && (pLocal->IsGrounded() || !(pLocal->Core()->m_Jumped & 2)) && !m_aLastData[Dummy].m_Jump;
		const auto Actions = Duel::CombatActions(Terrain, JumpAllowed, Pull, CanStrike, ActiveMotion);
		if(Search)
			for(int ActionIndex = 0; ActionIndex < Actions.m_Count; ++ActionIndex)
			{
				const auto &Action = Actions.m_Actions[ActionIndex];
				const int Direction = Action.m_Direction, Jump = Action.m_Jump, Hook = Action.m_Hook;
				const bool Shot = Action.m_Strike, AimChoice = Action.m_Wall;
				const auto Pattern = Action.m_Pattern;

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
				auto Outcome = Simulate(World, Local, Enemy, Candidate, Goal, HasTrap, Trap, Ticks, Pattern, g_Config.m_ClAutoPvpContain || (TransferStrike && Shot), Guarding || Routing || PullAcross, TransferStrike && Shot, Threats);
				if(!Duel::TechniqueAccepted(Outcome, g_Config.m_ClAutoPvpTechnique != 0) || (TransferStrike && Shot && !Duel::TransferStrikeAccepted(Outcome, Ticks)))
					continue;
				Outcome.m_ActionPriority = !HasTrap && Shot && GoodStrike ? 2 : 0;
				Outcome.m_Value += Shot * Duel::AttackReward;
				Outcome.m_Value -= Jump * Duel::JumpCost + Hook * Duel::HookCost + (Direction != m_aLastData[Dummy].m_Direction ? Duel::SteeringCost : 0.0f);
				if(!AimChoice)
				{
					bool Duplicate = false;
					for(auto &Elite : Elites)
						if(Elite.m_Outcome.m_SafeTicks >= 0 && Elite.m_Input.m_Direction == Candidate.m_Direction && Elite.m_Input.m_Jump == Candidate.m_Jump && Elite.m_Input.m_Hook == Candidate.m_Hook && Elite.m_Strike == (Shot != 0))
						{
							Duplicate = true;
							if(Duel::Better(Outcome, Elite.m_Outcome))
								Elite = {Outcome, Candidate, Pattern, Shot != 0, false};
							break;
						}
					if(Duplicate)
						std::stable_sort(Elites.begin(), Elites.end(), [](const CElite &A, const CElite &B) { return Duel::Better(A.m_Outcome, B.m_Outcome); });
					else
						for(int Slot = 0; Slot < Duel::ElitePlans; ++Slot)
							if(Duel::Better(Outcome, Elites[Slot].m_Outcome))
							{
								for(int Shift = Duel::ElitePlans - 1; Shift > Slot; --Shift)
									Elites[Shift] = Elites[Shift - 1];
								Elites[Slot] = {Outcome, Candidate, Pattern, Shot != 0, false};
								break;
							}
				}
				if(Duel::Better(Outcome, Best))
				{
					Best = Outcome;
					BestInput = Candidate;
					BestPattern = Pattern;
					Continuing = false;
					BestStrike = Shot != 0;
					BestTerrain = AimChoice != 0 && Hook != 0;
				}
			}
		// Refine timing around the best movement choices rather than spending the
		// full candidate budget on another Cartesian product of hook delays.
		if(Search && PullAllowed && g_Config.m_ClAutoPvpHook)
			for(const auto &Elite : Elites)
			{
				if(Elite.m_Outcome.m_SafeTicks < 0)
					continue;
				for(const auto Timing : Duel::HookTimings)
				{
					auto Candidate = Elite.m_Input;
					auto Pattern = Elite.m_Pattern;
					Pattern.m_ReleaseAfter = Timing.m_ReleaseAfter;
					Pattern.m_RehookAfter = Timing.m_RehookAfter;
					Pattern.m_TrackTarget = true;
					Candidate.m_Hook = pLocal->Core()->m_HookState == HOOK_RETRACTED ? 0 : 1;
					if(!Candidate.m_Hook)
					{
						Pattern.m_ReleaseAfter = 0;
						Pattern.m_RehookAfter = 1;
					}
					auto Outcome = Simulate(World, Local, Enemy, Candidate, Goal, HasTrap, Trap, Ticks, Pattern, g_Config.m_ClAutoPvpContain || (TransferStrike && Elite.m_Strike), Guarding || Routing || PullAcross, TransferStrike && Elite.m_Strike, Threats);
					if(!Duel::TechniqueAccepted(Outcome, g_Config.m_ClAutoPvpTechnique != 0) || (TransferStrike && Elite.m_Strike && !Duel::TransferStrikeAccepted(Outcome, Ticks)))
						continue;
					Outcome.m_ActionPriority = !HasTrap && Elite.m_Strike && GoodStrike ? 2 : 0;
					Outcome.m_Value += Elite.m_Strike * Duel::AttackReward;
					Outcome.m_Value -= Candidate.m_Jump * Duel::JumpCost + Candidate.m_Hook * Duel::HookCost + (Candidate.m_Direction != m_aLastData[Dummy].m_Direction ? Duel::SteeringCost : 0.0f);
					if(Duel::TechniqueAccepted(Outcome, g_Config.m_ClAutoPvpTechnique != 0) && Duel::Better(Outcome, Best))
					{
						Best = Outcome;
						BestInput = Candidate;
						BestPattern = Pattern;
						Continuing = false;
						BestStrike = Elite.m_Strike;
						BestTerrain = false;
					}
				}
			}
		// An adversarial projection can reject every first tick. Recheck four
		// evasive actions against observed inputs rather than freezing in place.
		if(Best.m_SafeTicks <= 0 && UnderPressure)
		{
			std::array<int, Duel::MaxThreats> Observed;
			Observed.fill(-1);
			vec2 EscapeGoal = Origin;
			if(auto *pThreat = World.GetCharacterById(Threats[0]); pThreat && distance(Origin, pThreat->Core()->m_Pos) > 1)
				EscapeGoal += normalize(Origin - pThreat->Core()->m_Pos) * Duel::SequenceGoalTolerance;
			for(int Direction : {-1, 1})
				for(int Jump = 0; Jump <= (g_Config.m_ClAutoPvpJump && (pLocal->IsGrounded() || !(pLocal->Core()->m_Jumped & 2)) && !m_aLastData[Dummy].m_Jump ? 1 : 0); ++Jump)
				{
					auto Candidate = Input;
					Candidate.m_Direction = Direction;
					Candidate.m_Jump = Jump;
					Candidate.m_Hook = 0;
					const auto Outcome = Simulate(World, Local, Enemy, Candidate, EscapeGoal, HasTrap, Trap, Ticks, {}, g_Config.m_ClAutoPvpContain != 0, true, false, Observed);
					if(Duel::TechniqueAccepted(Outcome, g_Config.m_ClAutoPvpTechnique != 0) && Duel::Better(Outcome, Best))
					{
						Best = Outcome;
						BestInput = Candidate;
						BestStrike = BestTerrain = false;
						BestPattern = {};
						Continuing = false;
					}
				}
		}
		if(!Continuing)
		{
			Sequence = {};
			if(Best.m_SafeTicks == Ticks && (BestPattern.m_BrakeAfter || BestPattern.m_TurnAfter || BestPattern.m_ReleaseAfter || BestPattern.m_RehookAfter || BestPattern.m_JumpAfter))
				Sequence = {Tick, Enemy, BestInput.m_Direction, BestInput.m_Jump, BestInput.m_Hook, Frozen, UnderPressure, BestTerrain, Goal, BestPattern, EnemyPos};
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

bool CControls::DummyDuelInput(CNetObj_PlayerInput &Input)
{
	const int Slot = !g_Config.m_ClDummy;
	auto Quiet = [&] {
		Input.m_Direction = Input.m_Jump = Input.m_Hook = 0;
		Input.m_WantedWeapon = Input.m_NextWeapon = Input.m_PrevWeapon = 0;
		Input.m_Fire = (Input.m_Fire + (Input.m_Fire & 1)) & INPUT_STATE_MASK;
	};
	if(!g_Config.m_ClDummyDuel || Client()->State() != IClient::STATE_ONLINE)
	{
		if(!m_DummyDuelOwned)
			return false;
		Quiet();
		m_DummyDuelOwned = false;
		GameClient()->OnFleetDisconnect(4);
		m_aSoloTransit[Slot] = {};
		m_aPatrol[Slot] = {};
		m_aDuelSequence[Slot] = {};
		m_aDuelTick[Slot] = -1;
		m_aInputData[Slot] = Input;
		m_aLastData[Slot] = Input;
		return true;
	}
	m_DummyDuelOwned = true;
	if(GameClient()->IndependentDummyInput(Input))
	{
		m_aInputData[Slot] = Input;
		m_aLastData[Slot] = Input;
		return true;
	}
	auto &World = GameClient()->m_PredictedWorld;
	const int Id = GameClient()->m_aLocalIds[Slot];
	auto *p = World.GetCharacterById(Id);
	if(!Client()->DummyConnected() || !p || GameClient()->m_Menus.IsActive() || GameClient()->m_Chat.IsActive() || GameClient()->IsWorldPaused())
	{
		Quiet();
		m_aSoloTransit[Slot] = {};
		m_aPatrol[Slot] = {};
		m_aInputData[Slot] = Input;
		m_aLastData[Slot] = Input;
		return true;
	}

	Quiet();
	Input.m_PlayerFlags = PLAYERFLAG_PLAYING;
	m_aHammerFire[Slot].Rebase(0, Input.m_Fire, false, INPUT_STATE_MASK);
	m_aHammerFire[Slot].Begin(0, INPUT_STATE_MASK);
	Input.m_Fire = m_aHammerFire[Slot].Counter();
	m_aInputData[Slot] = Input;
	ApplyAutoDuel(Slot);
	Input = m_aInputData[Slot];

	m_aInputData[Slot] = Input;
	m_aLastData[Slot] = Input;
	if(World.m_GameTick % 100 == 0)
		log_info("fleet-agent", "bot=1 id=%d tick=%d target=%d direction=%d", Id, World.m_GameTick, m_aDuelTarget[Slot], Input.m_Direction);
	return true;
}

bool CControls::ApplySoloTransit(CNetObj_PlayerInput &Input, int Slot, int Target, vec2 Goal, CGameWorld *pOverride)
{
	auto &State = m_aSoloTransit[Slot];
	const bool Enabled = Slot == g_Config.m_ClDummy ? g_Config.m_ClAutoPvpTransit : g_Config.m_ClDummyDuelTransit;
	if(!Enabled)
	{
		State = {};
		return false;
	}
	auto &World = pOverride ? *pOverride : GameClient()->m_PredictedWorld;
	const int Player = pOverride ? World.m_LocalClientId : GameClient()->m_aLocalIds[Slot];
	auto *p = World.GetCharacterById(Player);
	if(!p)
	{
		State = {};
		return false;
	}
	const int Tick = World.m_GameTick;
	if(State.m_Player != Player || State.m_Target != Target || distance(State.m_Goal, Goal) > 320)
	{
		State = {};
		State.m_Player = Player;
		State.m_Target = Target;
		State.m_Goal = Goal;
	}
	if(State.m_Plan.m_Valid)
	{
		const int Offset = Tick - State.m_Tick;
		if(Offset < 0 || Offset >= State.m_Plan.m_Count || distance(p->Core()->m_Pos, State.m_Plan.m_Positions[Offset]) > 24 ||
			(p->m_FreezeTime > 0) != State.m_Plan.m_Frozen[Offset] || p->Core()->m_DeepFrozen || p->Core()->m_LiveFrozen)
			State.m_Plan.m_Valid = false;
	}
	const float Span = distance(p->Core()->m_Pos, Goal);
	if(!State.m_Plan.m_Valid && (Target < 0 || Span > 160 || p->m_FreezeTime > 0) &&
		(State.m_Scan < 0 || Tick < State.m_Scan || Tick - State.m_Scan >= 25))
	{
		vec2 HazardPoint;
		if(p->m_FreezeTime > 0 || (Span > 1 && FreezeAlong(World, p->Core()->m_Pos, p->Core()->m_Pos + (Goal - p->Core()->m_Pos) / Span * std::min(Span, 192.0f), p->Team(), HazardPoint)))
		{
			State.m_Plan = FreezeTransit::FindSolo(World, Player, Input, Goal, g_Config.m_ClAutoPvpJump != 0);
			State.m_Tick = Tick;
		}
		State.m_Scan = Tick;
		State.m_Goal = Goal;
	}
	if(!State.m_Plan.m_Valid)
		return false;
	const int Flags = Input.m_PlayerFlags;
	Input = State.m_Plan.m_Inputs[Tick - State.m_Tick];
	Input.m_PlayerFlags = Flags;
	m_aDuelTransitActive[Slot] = true;
	return true;
}

bool CControls::ApplyPatrol(CNetObj_PlayerInput &Input, int Slot, bool Enabled, CGameWorld *pOverride)
{
	auto &Patrol = m_aPatrol[Slot];
	if(!Enabled)
	{
		Patrol = {};
		m_aSoloTransit[Slot] = {};
		return false;
	}
	auto &World = pOverride ? *pOverride : GameClient()->m_PredictedWorld;
	auto *p = World.GetCharacterById(pOverride ? World.m_LocalClientId : GameClient()->m_aLocalIds[Slot]);
	if(!p || !m_DuelArena.Ready())
		return false;
	const vec2 Origin = p->Core()->m_Pos;
	const int Tick = World.m_GameTick;
	if(Patrol.m_Tick > Tick)
		Patrol = {};
	if(Patrol.m_Tick != Tick)
	{
		Patrol.m_Stuck = Patrol.m_HasGoal && distance(Origin, Patrol.m_Previous) < 1.5f ? Patrol.m_Stuck + 1 : 0;
		Patrol.m_Previous = Origin;
		Patrol.m_Tick = Tick;
	}
	if(Patrol.m_HasGoal && (distance(Origin, Patrol.m_Goal) < 56 || Tick - Patrol.m_Start > 400 || Patrol.m_Stuck > 50))
	{
		Patrol.m_Recent[Patrol.m_RecentNext] = m_DuelArena.Cell(Patrol.m_Goal);
		Patrol.m_RecentCount = std::min(Patrol.m_RecentCount + 1, 8);
		Patrol.m_RecentNext = (Patrol.m_RecentNext + 1) % 8;
		Patrol.m_Scan = -1;
		Patrol.m_HasGoal = false;
	}
	const int Reach = g_Config.m_ClAutoPvpHook ? std::clamp(static_cast<int>(static_cast<float>(p->Core()->m_Tuning.m_HookLength) / 32), 0, 16) : 0;
	if(!Patrol.m_HasGoal && (Patrol.m_Scan < 0 || Tick - Patrol.m_Scan >= 50))
	{
		Patrol.m_HasGoal = m_DuelArena.PatrolGoal(Origin, ++Patrol.m_Sequence + Slot * 17, Patrol.m_Recent, Patrol.m_RecentCount, Reach, g_Config.m_ClAutoPvpJump != 0, Patrol.m_Goal);
		Patrol.m_Scan = Tick;
		Patrol.m_Start = Tick;
		Patrol.m_Stuck = 0;
	}
	if(!Patrol.m_HasGoal)
		return false;
	if(ApplySoloTransit(Input, Slot, -1, Patrol.m_Goal, pOverride))
		return true;
	vec2 Goal = DuelWaypoint(Origin, Patrol.m_Goal, Slot, Tick, Reach);
	vec2 Anchor;
	const bool Wall = g_Config.m_ClAutoPvpHook && TerrainAnchor(World, p->GetCid(), Goal, static_cast<float>(p->Core()->m_Tuning.m_HookLength), Anchor);
	const bool Jump = g_Config.m_ClAutoPvpJump && (p->IsGrounded() || !(p->Core()->m_Jumped & 2)) && !m_aLastData[Slot].m_Jump;
	const auto Actions = Duel::CombatActions(Wall, Jump, false, false, false);
	Duel::COutcome Best;
	CNetObj_PlayerInput Chosen = Input;
	std::array<int, Duel::MaxThreats> None;
	None.fill(-1);
	for(int Index = 0; Index < Actions.m_Count; ++Index)
	{
		const auto &Action = Actions.m_Actions[Index];
		auto Candidate = Input;
		Candidate.m_Direction = Action.m_Direction;
		Candidate.m_Jump = Action.m_Jump;
		Candidate.m_Hook = Action.m_Hook;
		Candidate.m_Fire = (Candidate.m_Fire + (Candidate.m_Fire & 1)) & INPUT_STATE_MASK;
		Candidate.m_WantedWeapon = WEAPON_HAMMER + 1;
		const vec2 Delta = (Action.m_Wall ? Anchor : Goal) - Origin;
		const vec2 Aim = length(Delta) > 1 ? normalize(Delta) : vec2(0, -1);
		Candidate.m_TargetX = static_cast<int>(Aim.x * 1000);
		Candidate.m_TargetY = static_cast<int>(Aim.y * 1000);
		auto Outcome = Simulate(World, p->GetCid(), -1, Candidate, Goal, false, {}, Duel::MotionHorizon, Action.m_Pattern, false, true, false, None);
		Outcome.m_Value -= Action.m_Jump * Duel::JumpCost + Action.m_Hook * Duel::HookCost;
		if(Duel::Better(Outcome, Best))
		{
			Best = Outcome;
			Chosen = Candidate;
		}
	}
	if(Best.m_SafeTicks > 0)
		Input = Chosen;
	else
	{
		Input.m_Direction = Input.m_Jump = Input.m_Hook = 0;
		Input.m_Fire = (Input.m_Fire + (Input.m_Fire & 1)) & INPUT_STATE_MASK;
	}
	return true;
}

bool CControls::IndependentDuelInput(CNetObj_PlayerInput &Input, CGameWorld &World, int Slot)
{
	m_aHammerFire[Slot].Rebase(0, Input.m_Fire, false, INPUT_STATE_MASK);
	m_aHammerFire[Slot].Begin(0, INPUT_STATE_MASK);
	Input.m_Fire = m_aHammerFire[Slot].Counter();
	m_aInputData[Slot] = Input;
	const bool Result = ApplyAutoDuel(Slot, &World);
	Input = m_aInputData[Slot];
	m_aLastData[Slot] = Input;
	if(World.m_GameTick % 100 == 0)
		log_info("fleet-agent", "bot=1 id=%d tick=%d target=%d direction=%d independent=1", World.m_LocalClientId, World.m_GameTick, m_aDuelTarget[Slot], Input.m_Direction);
	return Result;
}
