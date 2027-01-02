#include "gameclient.h"

#include <base/log.h>
#include <base/mem.h>
#include <base/time.h>

#include <game/client/prediction/entities/character.h>

#include <algorithm>

static_assert(sizeof(CNetObj_PlayerInput) == 10 * sizeof(int));

std::array<int, 6> CGameClient::OwnedTeeIds() const
{
	return {m_aLocalIds[0], m_aLocalIds[1], Client()->FleetClientId(0), Client()->FleetClientId(1), Client()->FleetClientId(2), Client()->FleetClientId(3)};
}
bool CGameClient::IsOwnedTee(int Id) const
{
	if(Id < 0)
		return false;
	const auto Owned = OwnedTeeIds();
	return std::find(Owned.begin(), Owned.end(), Id) != Owned.end();
}
void CGameClient::OnFleetDisconnect(int Index)
{
	if(Index >= 0 && Index < 5)
		m_apFleetWorld[Index].reset();
}
void CGameClient::OnFleetTuning(int Index, const int *pValues, int Count)
{
	if(Index < 0 || Index >= 5 || !pValues || Count <= 0)
		return;
	if(!m_apFleetWorld[Index])
		m_apFleetWorld[Index] = std::make_unique<CFleetWorld>();
	auto &State = *m_apFleetWorld[Index];

	auto *pTuning = reinterpret_cast<int *>(&State.m_ServerTuning);
	for(int I = 0; I < std::min(Count, static_cast<int>(sizeof(CTuningParams) / sizeof(int))); ++I)
		pTuning[I] = pValues[I];
	State.m_HasTuning = true;
	if(auto *p = State.m_World.GetCharacterById(State.m_Player))
		State.m_Tuning[std::clamp(p->GetOverriddenTuneZone(), 0, 255)] = State.m_ServerTuning;
}
int CGameClient::OnFleetSnapshot(int Index, int Tick, int InputTick, const CSnapshot *pSnapshot, int *pInput)
{
	if(Index < 0 || Index >= 5 || !pSnapshot || !pInput || !m_PredictedWorld.Collision())
		return 0;
	if(!m_apFleetWorld[Index])
		m_apFleetWorld[Index] = std::make_unique<CFleetWorld>();
	auto &State = *m_apFleetWorld[Index];
	State.m_LastSnapshotTime = time_get();
	int Local = -1;
	for(int I = 0; I < pSnapshot->NumItems(); ++I)
		if(pSnapshot->GetItemType(I) == NETOBJTYPE_PLAYERINFO && pSnapshot->GetItemSize(I) == sizeof(CNetObj_PlayerInfo))
		{
			const auto *pInfo = reinterpret_cast<const CNetObj_PlayerInfo *>(pSnapshot->GetItem(I)->Data());
			if(pInfo->m_Local)
				Local = pInfo->m_ClientId;
		}
	if(Local < 0 || Local >= MAX_CLIENTS)
		return 0;
	if(State.m_Player != Local)
	{
		State.m_Player = Local;
		State.m_History.clear();
		State.m_pAgent = std::make_unique<Duel::CAgent>();
		std::copy(m_PredictedWorld.TuningList(), m_PredictedWorld.TuningList() + 256, State.m_Tuning.begin());
	}
	auto &World = State.m_World;
	World.Clear();
	World.Init(Collision(), State.m_Tuning.data(), &m_MapBugs);
	World.m_WorldConfig = m_PredictedWorld.m_WorldConfig;
	World.m_WorldConfig.m_PredictTiles = true;
	World.m_WorldConfig.m_PredictDDRace = true;
	World.m_WorldConfig.m_PredictFreeze = 1;
	World.m_WorldConfig.m_PredictWeapons = true;
	World.m_WorldConfig.m_PredictEvents = false;
	World.m_Core.m_vSwitchers = m_PredictedWorld.m_Core.m_vSwitchers;
	World.m_GameTick = Tick;
	World.NetObjBegin(m_Teams, Local);
	for(int I = 0; I < pSnapshot->NumItems(); ++I)
	{
		if(pSnapshot->GetItemType(I) != NETOBJTYPE_CHARACTER || pSnapshot->GetItemSize(I) != sizeof(CNetObj_Character))
			continue;
		const int Id = pSnapshot->GetItem(I)->Id();
		if(Id < 0 || Id >= MAX_CLIENTS)
			continue;
		auto Character = *reinterpret_cast<const CNetObj_Character *>(pSnapshot->GetItem(I)->Data());
		const auto *pEx = static_cast<const CNetObj_DDNetCharacter *>(pSnapshot->FindItem(NETOBJTYPE_DDNETCHARACTER, Id));
		CNetObj_DDNetCharacter Extended{};
		if(pEx)
			Extended = *pEx;
		if(Character.m_Tick > 0 && Character.m_Tick < Tick && Tick - Character.m_Tick <= 150)
		{
			CWorldCore TempWorld;
			CTeamsCore TempTeams;
			CCharacterCore Core;
			Core.Init(&TempWorld, Collision(), &TempTeams);
			Core.Read(&Character);
			Core.m_ActiveWeapon = Character.m_Weapon;
			for(int Step = Character.m_Tick; Step < Tick; ++Step)
			{
				Core.Tick(false);
				Core.Move();
				Core.Quantize();
			}
			Core.Write(&Character);
			Character.m_Tick = Tick;
		}
		World.NetCharAdd(Id, &Character, pEx ? &Extended : nullptr, IsTeamPlay() ? m_aClients[Id].m_Team : Id, Id == Local);
	}
	for(int I = 0; I < pSnapshot->NumItems(); ++I)
	{
		const int Type = pSnapshot->GetItemType(I), Id = pSnapshot->GetItem(I)->Id();
		if(Type == NETOBJTYPE_CHARACTER || Type == NETOBJTYPE_DDNETCHARACTER || Type == NETOBJTYPE_PLAYERINFO)
			continue;
		const auto *pEx = static_cast<const CNetObj_EntityEx *>(pSnapshot->FindItem(NETOBJTYPE_ENTITYEX, Id));
		World.NetObjAdd(Id, Type, pSnapshot->GetItem(I)->Data(), pEx);
	}
	World.NetObjEnd();
	if(auto *p = World.GetCharacterById(Local))
	{
		if(State.m_HasTuning)
			State.m_Tuning[std::clamp(p->GetOverriddenTuneZone(), 0, 255)] = State.m_ServerTuning;
		const auto *pChar = static_cast<const CNetObj_Character *>(pSnapshot->FindItem(NETOBJTYPE_CHARACTER, Local));
		if(pChar && p->GetActiveWeapon() == WEAPON_HAMMER)
		{
			const int Delay = std::max(6, static_cast<int>(static_cast<float>(World.GetTuning(p->GetOverriddenTuneZone())->m_HammerHitFireDelay) * static_cast<float>(SERVER_TICK_SPEED) / 1000));
			p->SetPredictionReloadTimer(std::max(0, pChar->m_AttackTick + Delay - Tick));
		}
		if(State.m_History.empty())
			State.m_Start = p->Core()->m_Pos;
		State.m_MaxTravel = std::max(State.m_MaxTravel, distance(State.m_Start, p->Core()->m_Pos));
	}
	if(Index == 4)
		return 0;
	return OnFleetTick(Index, InputTick, pInput);
}
int CGameClient::OnFleetTick(int Index, int InputTick, int *pInput)
{
	if(Index < 0 || Index >= 5 || !pInput || !m_apFleetWorld[Index])
		return 0;
	auto &State = *m_apFleetWorld[Index];
	auto &World = State.m_World;
	if(!State.m_pAgent || !World.Collision() || InputTick < World.m_GameTick || InputTick - World.m_GameTick > 25 || (!State.m_History.empty() && InputTick < State.m_History.back().first))
		return 0;
	CNetObj_PlayerInput Output{};
	Output.m_TargetY = -1;
	Output.m_PlayerFlags = PLAYERFLAG_PLAYING;
	Output.m_Fire = (pInput[4] + (pInput[4] & 1)) & INPUT_STATE_MASK;
	while(World.m_GameTick < InputTick)
	{
		CNetObj_PlayerInput Input{};
		Input.m_TargetY = -1;
		for(const auto &[Tick, Value] : State.m_History)
			if(Tick <= World.m_GameTick + 1)
				Input = Value;
			else
				break;
		if(auto *p = World.GetCharacterById(State.m_Player))
		{
			p->OnDirectInput(&Input);
			p->OnPredictedInput(&Input);
		}
		++World.m_GameTick;
		World.Tick();
	}
	m_Controls.EnsureDuelArena();
	if(g_Config.m_ClDummyDuel && !m_Menus.IsActive() && !m_Chat.IsActive() && !IsWorldPaused())
	{
		if(!World.GetCharacterById(State.m_Player))
		{
			const int PreviousFire = State.m_History.empty() ? 0 : State.m_History.back().second.m_Fire;
			Output.m_Fire = (PreviousFire + (PreviousFire & 1)) & INPUT_STATE_MASK;
			if(State.m_LastRespawn < 0 || InputTick - State.m_LastRespawn >= 50)
			{
				Output.m_Fire = (Output.m_Fire + 1) & INPUT_STATE_MASK;
				State.m_LastRespawn = InputTick;
			}
			State.m_pAgent->Reset();
		}
		else if(Index == 4)
		{
			m_Controls.IndependentDuelInput(Output, World, !g_Config.m_ClDummy);
		}
		else
		{
			Duel::CAgentSettings Settings;
			Settings.m_Range = g_Config.m_ClDummyDuelRange;
			Settings.m_FireBase = pInput[4];
			Settings.m_Jump = g_Config.m_ClAutoPvpJump != 0;
			Settings.m_Hook = g_Config.m_ClAutoPvpHook != 0;
			Settings.m_Transit = g_Config.m_ClDummyDuelTransit != 0;
			Settings.m_Roam = g_Config.m_ClDummyDuelRoam != 0;
			Settings.m_Technique = g_Config.m_ClAutoPvpTechnique != 0;
			Settings.m_Transfer = g_Config.m_ClAutoPvpTransfer != 0;
			Settings.m_Seed = (Index + 1) * 31;
			Output = State.m_pAgent->Think(World, State.m_Player, OwnedTeeIds(), m_Controls.DuelArena(), Settings);
		}
	}
	else
	{
		if(!State.m_History.empty())
			Output.m_Fire = (State.m_History.back().second.m_Fire + (State.m_History.back().second.m_Fire & 1)) & INPUT_STATE_MASK;
		State.m_pAgent->Reset();
	}
	if(!State.m_History.empty() && State.m_History.back().first == InputTick)
		State.m_History.back().second = Output;
	else
		State.m_History.emplace_back(InputTick, Output);
	while(State.m_History.size() > 64)
		State.m_History.pop_front();
	mem_copy(pInput, &Output, sizeof(Output));
	if(Index == 4 && InputTick % 100 == 0)
		log_info("fleet-agent", "bot=1 id=%d tick=%d travel=%.1f direction=%d target=%d independent=1", State.m_Player, InputTick, State.m_MaxTravel, Output.m_Direction, m_Controls.CurrentDuelTarget(!g_Config.m_ClDummy));
	if(Index < 4 && InputTick % 100 == Index * 2)
		log_info("fleet-agent", "bot=%d id=%d tick=%d travel=%.1f direction=%d hook=%d target=%d", Index + 2, State.m_Player, InputTick, State.m_MaxTravel, Output.m_Direction, Output.m_Hook, State.m_pAgent->Target());
	return sizeof(Output);
}

void CGameClient::OnInactiveSnapshot(int Conn, int Tick, const CSnapshot *pSnapshot)
{
	if(Conn < 0 || Conn >= NUM_DUMMIES || Conn == g_Config.m_ClDummy)
		return;
	OnFleetTuning(4, m_aTuning[Conn].NetworkArray(), CTuningParams::Num());
	int aInput[10]{};
	aInput[2] = -1;
	OnFleetSnapshot(4, Tick, Tick + 1, pSnapshot, aInput);
}
bool CGameClient::IndependentDummyInput(CNetObj_PlayerInput &Input)
{
	if(!m_apFleetWorld[4] || m_apFleetWorld[4]->m_Player != m_aLocalIds[!g_Config.m_ClDummy])
		return false;
	auto Quiet = [&] {
		const int Fire = Input.m_Fire;
		Input = {};
		Input.m_TargetY = -1;
		Input.m_PlayerFlags = PLAYERFLAG_PLAYING;
		Input.m_Fire = (Fire + (Fire & 1)) & INPUT_STATE_MASK;
	};
	if(time_get() - m_apFleetWorld[4]->m_LastSnapshotTime > time_freq() / 2)
	{
		Quiet();
		return true;
	}
	int aInput[10];
	mem_copy(aInput, &Input, sizeof(Input));
	const int Tick = Client()->PredGameTick(g_Config.m_ClDummy);
	if(OnFleetTick(4, Tick, aInput) != sizeof(Input))
	{
		Quiet();
		return true;
	}
	mem_copy(&Input, aInput, sizeof(Input));
	return true;
}
