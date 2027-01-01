#include "controls.h"

#include <engine/shared/config.h>
#include <game/client/gameclient.h>
#include <game/client/prediction/entities/character.h>
#include <game/client/prediction/entity.h>
#include <game/collision.h>
#include <game/mapitems.h>

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>

namespace
{
bool FreezeTile(int Tile)
{
	return Tile == TILE_FREEZE || Tile == TILE_DFREEZE || Tile == TILE_LFREEZE;
}

bool HazardIndex(CGameWorld &World, int Index, int Team, bool CheckActive)
{
	const auto *pCollision = World.Collision();
	if(Index < 0)
		return false;
	if(FreezeTile(pCollision->GetTileIndex(Index)) || FreezeTile(pCollision->GetFrontTileIndex(Index)))
		return true;
	const int Type = pCollision->GetSwitchType(Index);
	if(!FreezeTile(Type) || (Type == TILE_FREEZE && pCollision->GetSwitchDelay(Index) <= 0))
		return false;
	if(!CheckActive)
		return true;
	const int Number = pCollision->GetSwitchNumber(Index);
	return Number == 0 || (Number > 0 && static_cast<size_t>(Number) < World.Switchers().size() &&
		Team >= 0 && Team < NUM_DDRACE_TEAMS && World.Switchers()[Number].m_aStatus[Team]);
}

bool NearHazard(CGameWorld &World, vec2 Origin, float Radius, int Team)
{
	const auto *pCollision = World.Collision();
	if(pCollision->GetWidth() <= 0 || pCollision->GetHeight() <= 0)
		return false;
	const int Left = std::clamp(static_cast<int>((Origin.x - Radius) / Assist::TileSize), 0, pCollision->GetWidth() - 1);
	const int Right = std::clamp(static_cast<int>((Origin.x + Radius) / Assist::TileSize), 0, pCollision->GetWidth() - 1);
	const int Top = std::clamp(static_cast<int>((Origin.y - Radius) / Assist::TileSize), 0, pCollision->GetHeight() - 1);
	const int Bottom = std::clamp(static_cast<int>((Origin.y + Radius) / Assist::TileSize), 0, pCollision->GetHeight() - 1);
	for(int Y = Top; Y <= Bottom; ++Y)
		for(int X = Left; X <= Right; ++X)
			if(HazardIndex(World, Y * pCollision->GetWidth() + X, Team, false))
				return true;
	return false;
}

int Evaluate(CGameWorld &Source, int LocalId, CNetObj_PlayerInput Input, int Ticks, int Margin,
	std::array<vec2, Assist::MaxFreezeTicks + 1> &Path, int &Count, bool AdaptiveBrake = false)
{
	Count = 0;
	int EntityCount = 0;
	for(int Type = 0; Type < CGameWorld::NUM_ENTTYPES; ++Type)
		if(CGameWorld::IsMovementEntityType(Type))
		for(auto *pEntity = Source.FindFirst(Type); pEntity; pEntity = pEntity->TypeNext())
			if(++EntityCount > Assist::MaxSimulatedEntities) return -1;
	CGameWorld World;
	World.CopyWorld(&Source, CGameWorld::ECopyMode::MOVEMENT_SIMULATION);
	World.m_LocalClientId = LocalId;
	World.m_WorldConfig.m_PredictTiles = true;
	World.m_WorldConfig.m_PredictDDRace = true;
	World.m_WorldConfig.m_PredictFreeze = 1;
	World.m_WorldConfig.m_PredictWeapons = true;
	World.m_WorldConfig.m_PredictEvents = false;
	World.m_PredictedEvents.clear();
	auto *pLocal = World.GetCharacterById(LocalId);
	if(!pLocal)
		return 0;
	Count = 1;
	Path[0] = pLocal->Core()->m_Pos;
	for(int Step = 1; Step <= Ticks; ++Step)
	{
		pLocal = World.GetCharacterById(LocalId);
		if(!pLocal)
			return Step - 1;
		if(AdaptiveBrake && Step > 1) Input.m_Direction = Assist::BrakeDirection(pLocal->Core()->m_Vel.x);
		pLocal->OnDirectInput(&Input);
		pLocal->OnPredictedInput(&Input);
		++World.m_GameTick;
		World.Tick();
		int Entities = 0;
		for(int Type = 0; Type < CGameWorld::NUM_ENTTYPES; ++Type)
			for(auto *pEntity = World.FindFirst(Type); pEntity; pEntity = pEntity->TypeNext())
				if(++Entities > Assist::MaxSimulatedEntities)
				{
					Count = 0;
					return -1;
				}
		pLocal = World.GetCharacterById(LocalId);
		if(!pLocal)
			return Step - 1;
		const vec2 Position = pLocal->Core()->m_Pos;
		Path[Count++] = Position;
		if(pLocal->m_FreezeTime || pLocal->Core()->m_DeepFrozen || pLocal->Core()->m_LiveFrozen)
			return Step - 1;
		const int Team = World.Teams()->Team(LocalId);
		const float Padding = static_cast<float>(Margin);
		const std::array<vec2, 9> Offsets = {vec2(0, 0), vec2(-Padding, -Padding), vec2(Padding, -Padding), vec2(-Padding, Padding), vec2(Padding, Padding), vec2(-Padding, 0), vec2(Padding, 0), vec2(0, -Padding), vec2(0, Padding)};
		for(vec2 Offset : Offsets)
		{
			const vec2 From = Path[Count - 2] + Offset, To = Position + Offset;
			if(HazardIndex(World, World.Collision()->GetPureMapIndex(To), Team, true))
				return Step - 1;
			for(int Index : World.Collision()->GetMapIndices(From, To, Assist::MaxCrossedTiles))
				if(HazardIndex(World, Index, Team, true))
					return Step - 1;
		}
	}
	return Ticks;
}
}

void CControls::ApplyAvoidFreeze()
{
	const bool Kog = g_Config.m_ClAvoidFreezeProfile == 0;
	const int Lookahead = Kog ? g_Config.m_ClAvoidKogLookahead : g_Config.m_ClAvoidFreezeLookahead;
	const int Margin = Kog ? g_Config.m_ClAvoidKogMargin : g_Config.m_ClAvoidFreezeMargin;
	const int MinGain = Kog ? g_Config.m_ClAvoidKogGain : g_Config.m_ClAvoidFreezeMinGain;
	// KoG only neutralizes movement; held hook and jump inputs remain authoritative.
	const int Mode = Kog ? 0 : g_Config.m_ClAvoidFreezeMode;
	const int Jump = Kog ? 0 : g_Config.m_ClAvoidFreezeJump;
	const int ReleaseHook = Kog ? 0 : g_Config.m_ClAvoidFreezeReleaseHook;
	const bool ProtectCaptive = g_Config.m_ClAutoPvp && m_aDuelProtect[g_Config.m_ClDummy];
	const int RescueHook = Kog || ProtectCaptive ? 0 : g_Config.m_ClAvoidFreezeRescueHook;
	const int Pvp = Kog ? 0 : g_Config.m_ClAvoidFreezePvp;
	const int Dummy = g_Config.m_ClDummy;
	auto *pGame = GameClient();
	auto &Input = m_aInputData[Dummy];
	if(!g_Config.m_ClAvoidFreeze || Client()->State() != IClient::STATE_ONLINE || pGame->m_Snap.m_SpecInfo.m_Active ||
		!pGame->m_Snap.m_pLocalCharacter || pGame->IsWorldPaused() || (Input.m_Hook && !g_Config.m_ClAvoidFreezeHook))
	{
		m_aAvoidPathCount[Dummy] = 0;
		m_aAvoidBaselineCount[Dummy] = 0;
		m_aAvoidChanged[Dummy] = false;
		m_aAvoidEvalTick[Dummy] = -1;
		m_aRescueActive[Dummy] = false;
		return;
	}
	const int LocalId = pGame->m_Snap.m_LocalClientId;
	auto *pLocal = pGame->m_PredictedWorld.GetCharacterById(LocalId);
	if(!pLocal || pLocal->m_FreezeTime || pLocal->Core()->m_DeepFrozen || pLocal->Core()->m_LiveFrozen || pLocal->Core()->m_Super || pLocal->Core()->m_Invincible)
	{
		m_aAvoidPathCount[Dummy] = 0;
		m_aAvoidBaselineCount[Dummy] = 0;
		m_aAvoidChanged[Dummy] = false;
		m_aAvoidEvalTick[Dummy] = -1;
		m_aRescueActive[Dummy] = false;
		return;
	}
	const auto *pCore = pLocal->Core();
	const int Tick = pGame->m_PredictedWorld.m_GameTick;
	const bool ManualHook = Input.m_Hook != 0;
	const bool ManualFire = (Input.m_Fire & 1) != 0;
	if(m_aRescueActive[Dummy] && (!RescueHook || ManualHook || ManualFire || (pLocal->IsGrounded() && length(pCore->m_Vel) < 2.0f) ||
		Tick - m_aRescueStartTick[Dummy] > g_Config.m_ClAvoidFreezeRescueTime * SERVER_TICK_SPEED / 1000))
		m_aRescueActive[Dummy] = false;
	if(m_aRescueActive[Dummy])
	{
		const vec2 Target = m_aRescueAnchor[Dummy] - pCore->m_Pos;
		Input.m_Hook = 1;
		Input.m_TargetX = static_cast<int>(Target.x);
		Input.m_TargetY = static_cast<int>(Target.y);
	}
	bool Hooked = false;
	bool NearbyOpponent = false;
	unsigned Scene = 2166136261u;
	for(int Id = 0; Id < MAX_CLIENTS; ++Id)
	{
		auto *pOther = pGame->m_PredictedWorld.GetCharacterById(Id);
		if(!pOther || Id == LocalId || !pLocal->CanCollide(Id)) continue;
		const auto *pOtherCore = pOther->Core();
		Hooked |= pOtherCore->HookedPlayer() == LocalId;
		if(distance(pOtherCore->m_Pos, pCore->m_Pos) >= 600.0f) continue;
		NearbyOpponent |= distance(pOtherCore->m_Pos, pCore->m_Pos) < 160.0f;
		// Same-tick prediction updates can change enemy hook forces without moving us yet.
		for(unsigned Value : {static_cast<unsigned>(Id), std::bit_cast<unsigned>(pOtherCore->m_Pos.x), std::bit_cast<unsigned>(pOtherCore->m_Pos.y),
			std::bit_cast<unsigned>(pOtherCore->m_Vel.x), std::bit_cast<unsigned>(pOtherCore->m_Vel.y), static_cast<unsigned>(pOtherCore->HookedPlayer()), static_cast<unsigned>(pOtherCore->m_HookState)})
			Scene = (Scene ^ Value) * 16777619u;
	}
	const unsigned Settings = Scene ^ static_cast<unsigned>(Lookahead | (Margin << 10) |
		(Mode << 15) | (Jump << 16) | (g_Config.m_ClAvoidFreezeHook << 17) |
		(ReleaseHook << 18) | (MinGain << 19) | (Pvp << 22) | (RescueHook << 23));
	const auto &Previous = m_aAvoidInput[Dummy];
	if(m_aAvoidEvalTick[Dummy] == Tick && m_aAvoidSettings[Dummy] == Settings &&
		mem_comp(&Previous, &Input, sizeof(Input)) == 0 && m_aAvoidOrigin[Dummy] == pCore->m_Pos && m_aAvoidVelocity[Dummy] == pCore->m_Vel)
	{
		if(m_aAvoidChanged[Dummy])
		{
			Input.m_Direction = m_aAvoidDirection[Dummy];
			Input.m_Jump = m_aAvoidJump[Dummy];
			Input.m_Hook = m_aAvoidHook[Dummy];
			Input.m_TargetX = static_cast<int>(m_aAvoidTarget[Dummy].x);
			Input.m_TargetY = static_cast<int>(m_aAvoidTarget[Dummy].y);
		}
		return;
	}
	m_aAvoidEvalTick[Dummy] = Tick;
	m_aAvoidInput[Dummy] = Input;
	m_aAvoidSettings[Dummy] = Settings;
	m_aAvoidVelocity[Dummy] = pCore->m_Vel;
	m_aAvoidOrigin[Dummy] = pCore->m_Pos;
	m_aAvoidPathCount[Dummy] = 0;
	m_aAvoidBaselineCount[Dummy] = 0;
	m_aAvoidChanged[Dummy] = false;
	const int Ticks = Assist::FreezeHorizonTicks(Assist::DefensiveHorizon(Lookahead, Pvp, length(pCore->m_Vel), Hooked, NearbyOpponent), SERVER_TICK_SPEED);
	const auto &Tuning = pGame->m_aTuning[Dummy];
	const float ControlSpeed = std::max(std::abs(static_cast<float>(Tuning.m_GroundControlSpeed)), std::abs(static_cast<float>(Tuning.m_AirControlSpeed)));
	const float SearchRadius = CCharacterCore::PhysicalSize() + std::max(length(pCore->m_Vel), ControlSpeed) * Ticks +
		std::abs(static_cast<float>(Tuning.m_Gravity)) * Ticks * Ticks + Assist::TileSize + Margin;
	bool NearbyForce = false;
	if(Pvp)
		for(int Type : {CGameWorld::ENTTYPE_PROJECTILE, CGameWorld::ENTTYPE_LASER, CGameWorld::ENTTYPE_DRAGGER, CGameWorld::ENTTYPE_PLASMA})
			for(auto *pEntity = pGame->m_PredictedWorld.FindFirst(Type); pEntity; pEntity = pEntity->TypeNext())
				if(distance(pEntity->m_Pos, pCore->m_Pos) < 600.0f) NearbyForce = true;
	if(!std::isfinite(SearchRadius) || (!NearbyForce && SearchRadius <= Assist::MaxHazardSearch && !NearHazard(pGame->m_PredictedWorld, pCore->m_Pos, SearchRadius, pLocal->Team())))
		return;
	std::array<vec2, Assist::MaxFreezeTicks + 1> BestPath;
	int BestCount = 0;
	const int Baseline = Evaluate(pGame->m_PredictedWorld, LocalId, Input, Ticks, Margin, BestPath, BestCount);
	if(Baseline < 0)
		return;
	m_aAvoidBaselineCount[Dummy] = BestCount;
	std::copy_n(BestPath.begin(), BestCount, m_aaAvoidBaseline[Dummy]);
	Assist::CMovementChoice Best{Input.m_Direction, Input.m_Jump, Baseline, 0, Input.m_Hook};
	vec2 BestTarget(Input.m_TargetX, Input.m_TargetY);
	vec2 RescueAnchor;
	bool RescueSelected = false;
	if(Baseline < Ticks)
	{
		int Candidates = 0;
		const std::array<int, 3> Directions = Input.m_Direction ? std::array<int, 3>{Input.m_Direction, 0, -Input.m_Direction} : std::array<int, 3>{0, -1, 1};
		const int HookOptions = Input.m_Hook && ReleaseHook ? 2 : 1;
		const int JumpOptions = Jump ? 2 : 1;
		for(int HookOption = 0; HookOption < HookOptions; ++HookOption)
			for(int JumpOption = 0; JumpOption < JumpOptions; ++JumpOption)
				for(int Direction : Directions)
				{
					const int Jump = JumpOption ? !Input.m_Jump : Input.m_Jump;
					const int Hook = HookOption ? 0 : Input.m_Hook;
					if((!Mode && Direction != 0 && Direction != Input.m_Direction) ||
						(Direction == Input.m_Direction && Jump == Input.m_Jump && Hook == Input.m_Hook))
						continue;
					if(++Candidates > Assist::MaxAvoidCandidates)
						break;
					auto CandidateInput = Input;
					CandidateInput.m_Direction = Direction;
					CandidateInput.m_Jump = Jump;
					CandidateInput.m_Hook = Hook;
					std::array<vec2, Assist::MaxFreezeTicks + 1> CandidatePath;
					int Count = 0;
					const int Safe = Evaluate(pGame->m_PredictedWorld, LocalId, CandidateInput, Ticks, Margin, CandidatePath, Count);
					if(Safe < 0)
						continue;
					const int Cost = (Direction == Input.m_Direction ? 0 : (Direction == 0 ? 1 : 2)) + (Jump != Input.m_Jump ? 3 : 0) + (Hook != Input.m_Hook ? 6 : 0);
					Assist::CMovementChoice Candidate{Direction, Jump, Safe, Cost, Hook};
					if(Assist::ImprovesMovement(Candidate, Baseline, Ticks, MinGain) && Assist::PreferMovement(Candidate, Best, Ticks))
					{
						Best = Candidate;
						BestPath = CandidatePath;
						BestCount = Count;
					}
				}
		// Adaptive braking avoids predicting a full-horizon counter-steer overshoot.
		auto Consider = [&](CNetObj_PlayerInput CandidateInput, int Cost, bool Brake, bool Rescue, vec2 Anchor) {
			if(++Candidates > Assist::MaxAvoidCandidates) return;
			std::array<vec2, Assist::MaxFreezeTicks + 1> Path;
			int Count = 0;
			const int Safe = Evaluate(pGame->m_PredictedWorld, LocalId, CandidateInput, Ticks, Margin, Path, Count, Brake);
			Assist::CMovementChoice Candidate{CandidateInput.m_Direction, CandidateInput.m_Jump, Safe, Cost, CandidateInput.m_Hook};
			if(Safe >= 0 && Assist::ImprovesMovement(Candidate, Baseline, Ticks, MinGain) && Assist::PreferMovement(Candidate, Best, Ticks))
			{
				Best = Candidate; BestPath = Path; BestCount = Count;
				BestTarget = vec2(CandidateInput.m_TargetX, CandidateInput.m_TargetY);
				RescueSelected = Rescue; RescueAnchor = Anchor;
			}
		};
		if(Pvp && Mode)
			for(int Jump = 0; Jump < JumpOptions; ++Jump)
			{
				auto Candidate = Input;
				Candidate.m_Direction = Assist::BrakeDirection(pCore->m_Vel.x);
				if(Jump) Candidate.m_Jump = !Input.m_Jump;
				Consider(Candidate, 2 + Jump * 3, true, false, {});
			}
		if(RescueHook && !ManualHook && !ManualFire && !m_aRescueActive[Dummy] && pCore->m_HookState == HOOK_IDLE)
		{
			int Tested = 0;
			const float Reach = static_cast<float>(Tuning.m_HookLength);
			for(int Ray = 0; Ray < Assist::RescueRays && Tested < Assist::MaxRescueCandidates; ++Ray)
			{
				const float Angle = -pi / 2.0f + Ray * (2.0f * pi / Assist::RescueRays);
				const vec2 Direction(std::cos(Angle), std::sin(Angle));
				vec2 Hit;
				int Tele = 0;
				const int Tile = Collision()->IntersectLineTeleHook(pCore->m_Pos, pCore->m_Pos + Direction * Reach, &Hit, nullptr, &Tele);
				if(Tile != TILE_SOLID || Tele || distance(Hit, pCore->m_Pos) < CCharacterCore::PhysicalSize() * 2.0f ||
					HazardIndex(pGame->m_PredictedWorld, Collision()->GetPureMapIndex(Hit), pLocal->Team(), true)) continue;
				++Tested;
				auto Candidate = Input;
				Candidate.m_Hook = 1;
				Candidate.m_TargetX = static_cast<int>(Direction.x * 1000.0f);
				Candidate.m_TargetY = static_cast<int>(Direction.y * 1000.0f);
				if(Pvp && Mode) Candidate.m_Direction = Assist::BrakeDirection(pCore->m_Vel.x);
				Consider(Candidate, 8, Pvp && Mode, true, Hit);
			}
		}

	}
	m_aAvoidSafeTicks[Dummy] = Best.m_SafeTicks;
	m_aAvoidHorizonTicks[Dummy] = Ticks;
	m_aAvoidPathCount[Dummy] = BestCount;
	std::copy_n(BestPath.begin(), BestCount, m_aaAvoidPath[Dummy]);
	if(RescueSelected)
	{
		m_aRescueActive[Dummy] = true;
		m_aRescueAnchor[Dummy] = RescueAnchor;
		m_aRescueStartTick[Dummy] = Tick;
	}
	if(!Best.m_Hook) m_aRescueActive[Dummy] = false;
	m_aAvoidTarget[Dummy] = BestTarget;
	m_aAvoidChanged[Dummy] = RescueSelected || Best.m_Direction != Input.m_Direction || Best.m_Jump != Input.m_Jump || Best.m_Hook != Input.m_Hook;
	m_aAvoidDirection[Dummy] = Best.m_Direction;
	m_aAvoidJump[Dummy] = Best.m_Jump;
	m_aAvoidHook[Dummy] = Best.m_Hook;
	Input.m_Direction = Best.m_Direction;
	Input.m_Jump = Best.m_Jump;
	Input.m_Hook = Best.m_Hook;
	Input.m_TargetX = static_cast<int>(BestTarget.x);
	Input.m_TargetY = static_cast<int>(BestTarget.y);
}
