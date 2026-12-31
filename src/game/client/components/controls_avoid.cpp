#include "controls.h"

#include <engine/shared/config.h>
#include <game/client/gameclient.h>
#include <game/client/prediction/entities/character.h>
#include <game/client/prediction/entity.h>
#include <game/collision.h>
#include <game/mapitems.h>

#include <algorithm>
#include <array>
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
	std::array<vec2, Assist::MaxFreezeTicks + 1> &Path, int &Count)
{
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
		return;
	}
	const auto *pCore = pLocal->Core();
	const int Tick = pGame->m_PredictedWorld.m_GameTick;
	const unsigned Settings = static_cast<unsigned>(g_Config.m_ClAvoidFreezeLookahead | (g_Config.m_ClAvoidFreezeMargin << 10) |
		(g_Config.m_ClAvoidFreezeMode << 15) | (g_Config.m_ClAvoidFreezeJump << 16) | (g_Config.m_ClAvoidFreezeHook << 17) |
		(g_Config.m_ClAvoidFreezeReleaseHook << 18) | (g_Config.m_ClAvoidFreezeMinGain << 19));
	const auto &Previous = m_aAvoidInput[Dummy];
	if(m_aAvoidEvalTick[Dummy] == Tick && m_aAvoidSettings[Dummy] == Settings &&
		mem_comp(&Previous, &Input, sizeof(Input)) == 0 && m_aAvoidOrigin[Dummy] == pCore->m_Pos && m_aAvoidVelocity[Dummy] == pCore->m_Vel)
	{
		if(m_aAvoidChanged[Dummy])
		{
			Input.m_Direction = m_aAvoidDirection[Dummy];
			Input.m_Jump = m_aAvoidJump[Dummy];
			Input.m_Hook = m_aAvoidHook[Dummy];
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
	const int Ticks = Assist::FreezeHorizonTicks(g_Config.m_ClAvoidFreezeLookahead, SERVER_TICK_SPEED);
	const auto &Tuning = pGame->m_aTuning[Dummy];
	const float ControlSpeed = std::max(std::abs(static_cast<float>(Tuning.m_GroundControlSpeed)), std::abs(static_cast<float>(Tuning.m_AirControlSpeed)));
	const float SearchRadius = CCharacterCore::PhysicalSize() + std::max(length(pCore->m_Vel), ControlSpeed) * Ticks +
		std::abs(static_cast<float>(Tuning.m_Gravity)) * Ticks * Ticks + Assist::TileSize + g_Config.m_ClAvoidFreezeMargin;
	if(!std::isfinite(SearchRadius) || (SearchRadius <= Assist::MaxHazardSearch && !NearHazard(pGame->m_PredictedWorld, pCore->m_Pos, SearchRadius, pLocal->Team())))
		return;
	std::array<vec2, Assist::MaxFreezeTicks + 1> BestPath;
	int BestCount = 0;
	const int Baseline = Evaluate(pGame->m_PredictedWorld, LocalId, Input, Ticks, g_Config.m_ClAvoidFreezeMargin, BestPath, BestCount);
	if(Baseline < 0)
		return;
	m_aAvoidBaselineCount[Dummy] = BestCount;
	std::copy_n(BestPath.begin(), BestCount, m_aaAvoidBaseline[Dummy]);
	Assist::CMovementChoice Best{Input.m_Direction, Input.m_Jump, Baseline, 0, Input.m_Hook};
	if(Baseline < Ticks)
	{
		int Candidates = 0;
		const std::array<int, 3> Directions = Input.m_Direction ? std::array<int, 3>{Input.m_Direction, 0, -Input.m_Direction} : std::array<int, 3>{0, -1, 1};
		const int HookOptions = Input.m_Hook && g_Config.m_ClAvoidFreezeReleaseHook ? 2 : 1;
		const int JumpOptions = g_Config.m_ClAvoidFreezeJump ? 2 : 1;
		for(int HookOption = 0; HookOption < HookOptions; ++HookOption)
			for(int JumpOption = 0; JumpOption < JumpOptions; ++JumpOption)
				for(int Direction : Directions)
				{
					const int Jump = JumpOption ? !Input.m_Jump : Input.m_Jump;
					const int Hook = HookOption ? 0 : Input.m_Hook;
					if((!g_Config.m_ClAvoidFreezeMode && Direction != 0 && Direction != Input.m_Direction) ||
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
					const int Safe = Evaluate(pGame->m_PredictedWorld, LocalId, CandidateInput, Ticks, g_Config.m_ClAvoidFreezeMargin, CandidatePath, Count);
					if(Safe < 0)
						continue;
					const int Cost = (Direction == Input.m_Direction ? 0 : (Direction == 0 ? 1 : 2)) + (Jump != Input.m_Jump ? 3 : 0) + (Hook != Input.m_Hook ? 6 : 0);
					Assist::CMovementChoice Candidate{Direction, Jump, Safe, Cost, Hook};
					if(Assist::ImprovesMovement(Candidate, Baseline, Ticks, g_Config.m_ClAvoidFreezeMinGain) && Assist::PreferMovement(Candidate, Best, Ticks))
					{
						Best = Candidate;
						BestPath = CandidatePath;
						BestCount = Count;
					}
				}
	}
	m_aAvoidSafeTicks[Dummy] = Best.m_SafeTicks;
	m_aAvoidHorizonTicks[Dummy] = Ticks;
	m_aAvoidPathCount[Dummy] = BestCount;
	std::copy_n(BestPath.begin(), BestCount, m_aaAvoidPath[Dummy]);
	m_aAvoidChanged[Dummy] = Best.m_Direction != Input.m_Direction || Best.m_Jump != Input.m_Jump || Best.m_Hook != Input.m_Hook;
	m_aAvoidDirection[Dummy] = Best.m_Direction;
	m_aAvoidJump[Dummy] = Best.m_Jump;
	m_aAvoidHook[Dummy] = Best.m_Hook;
	Input.m_Direction = Best.m_Direction;
	Input.m_Jump = Best.m_Jump;
	Input.m_Hook = Best.m_Hook;
}
