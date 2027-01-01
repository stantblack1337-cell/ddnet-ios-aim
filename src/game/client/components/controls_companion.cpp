#include "controls.h"
#include "duel_simulation.h"

#include <engine/shared/config.h>

#include <game/client/gameclient.h>
#include <game/client/prediction/entities/character.h>
#include <game/collision.h>
#include <game/localization.h>

#include <algorithm>
#include <cmath>

void CControls::SetCompanionTarget()
{
	if(Client()->State() != IClient::STATE_ONLINE)
		return;
	auto &World = GameClient()->m_PredictedWorld;
	auto *p = World.GetCharacterById(GameClient()->m_aLocalIds[g_Config.m_ClDummy]);
	if(!p || !World.Collision())
		return;
	const vec2 Goal = CompanionFreeCamera() && m_FlightView.Active() ? m_FlightView.Center() : m_aTargetPos[g_Config.m_ClDummy];
	auto *c = World.Collision();
	if(!std::isfinite(Goal.x) || !std::isfinite(Goal.y))
		return;
	bool Hazard = false;
	for(vec2 Offset : {vec2(0, 0), vec2(-14, -14), vec2(14, -14), vec2(-14, 14), vec2(14, 14)})
		Hazard |= Duel::Hazard(World, c->GetPureMapIndex(Goal + Offset), p->Team());
	if(!std::isfinite(Goal.x) || !std::isfinite(Goal.y) || Goal.x < 14 || Goal.y < 14 || Goal.x >= c->GetWidth() * 32 - 14 || Goal.y >= c->GetHeight() * 32 - 14 ||
		c->TestBox(Goal, vec2(28, 28)) || Hazard)
	{
		Console()->Print(IConsole::OUTPUT_LEVEL_STANDARD, "companion", Localize("Target must be in open space outside freeze."));
		return;
	}
	m_CompanionTarget = Goal;
	m_CompanionHasTarget = true;
	m_CompanionTick = m_CompanionRouteTick = m_PairTick = -1;
	m_PairHolding = false;
	ResetFreezeTransit();
	m_CompanionRoute = {};
	g_Config.m_ClDummyDuel = 0;
	g_Config.m_ClCompanion = 1;
	g_Config.m_ClCompanionTargetMode = 1;
}

bool CControls::CompanionInput(CNetObj_PlayerInput &Input)
{
	if(DummyDuelInput(Input)) return true;
	if(PairFlightInput(Input, true))
		return true;
	const int Slot = !g_Config.m_ClDummy;
	const int Helper = GameClient()->m_aLocalIds[Slot];
	const int Leader = GameClient()->m_aLocalIds[g_Config.m_ClDummy];
	auto Quiet = [&] {
		Input.m_Direction = Input.m_Jump = Input.m_Hook = 0;
		Input.m_NextWeapon = Input.m_PrevWeapon = Input.m_WantedWeapon = 0;
		Input.m_Fire = (Input.m_Fire + (Input.m_Fire & 1)) & INPUT_STATE_MASK;
	};
	if(!g_Config.m_ClCompanion || Client()->State() != IClient::STATE_ONLINE)
	{
		if(!m_CompanionOwned)
			return false;
		Quiet();
		m_CompanionOwned = false;
		m_CompanionTick = -1;
		m_CompanionStatus = 0;
		m_aInputData[Slot] = Input;
		return true;
	}
	m_CompanionOwned = true;
	auto &World = GameClient()->m_PredictedWorld;
	const int Tick = World.m_GameTick;
	if(Helper < 0 || Leader < 0 || !World.GetCharacterById(Helper) || !World.GetCharacterById(Leader))
	{
		Quiet();
		m_CompanionTick = -1;
		m_CompanionStatus = 2;
		m_aInputData[Slot] = Input;
		return true;
	}
	if(g_Config.m_ClCompanionTargetMode && !m_CompanionHasTarget)
	{
		Quiet();
		m_CompanionTick = -1;
		m_CompanionStatus = 5;
		m_aInputData[Slot] = Input;
		return true;
	}
	Companion::CSettings Settings{g_Config.m_ClCompanionDistance, g_Config.m_ClCompanionPrediction / 20,
		g_Config.m_ClCompanionHook != 0, g_Config.m_ClCompanionJump != 0, g_Config.m_ClCompanionHammer != 0, g_Config.m_ClCompanionBoost != 0};
	Settings.m_TargetMode = g_Config.m_ClCompanionTargetMode != 0;
	if(Settings.m_TargetMode)
	{
		UpdateDuelArena();
		const vec2 Origin = World.GetCharacterById(Helper)->Core()->m_Pos;
		Settings.m_Goal = m_CompanionTarget;
		if(m_DuelArena.Ready())
		{
			if(m_CompanionRouteTick < 0 || Tick < m_CompanionRouteTick || Tick - m_CompanionRouteTick >= 12 || m_CompanionHelper != Helper)
			{
				const int Reach = Settings.m_Hook ? std::clamp(static_cast<int>(World.GetCharacterById(Helper)->Core()->m_Tuning.m_HookLength) / 32, 0, 16) : 0;
				m_CompanionRoute = m_DuelArena.Route(Origin, m_CompanionTarget, Reach, -1, Settings.m_Jump);
				m_CompanionRouteTick = Tick;
			}
			Duel::CArena::Advance(m_CompanionRoute.m_Points, Origin);
			if(!m_CompanionRoute.m_Points.empty())
				Settings.m_Goal = m_CompanionRoute.m_Points.front();
			if(m_DuelArena.LineSafe(Origin, m_CompanionTarget))
				Settings.m_Goal = m_CompanionTarget;
			else if(m_CompanionRoute.m_Points.empty())
			{
				Quiet();
				m_CompanionTick = -1;
				m_CompanionStatus = 2;
				m_aInputData[Slot] = Input;
				return true;
			}
		}
		else if(World.Collision()->IntersectLine(Origin, m_CompanionTarget, nullptr, nullptr))
		{
			Quiet();
			m_CompanionTick = -1;
			m_CompanionStatus = 3;
			m_aInputData[Slot] = Input;
			return true;
		}
	}
	const unsigned Mask = (g_Config.m_ClCompanionTargetMode << 22) | g_Config.m_ClCompanionHook | (g_Config.m_ClCompanionJump << 1) | (g_Config.m_ClCompanionHammer << 2) |
			      (g_Config.m_ClCompanionBoost << 3) | (g_Config.m_ClCompanionDistance << 4) | (g_Config.m_ClCompanionPrediction << 12);
	if(m_CompanionTick < 0 || Tick < m_CompanionTick || Tick - m_CompanionTick >= 3 || m_CompanionHelper != Helper || m_CompanionLeader != Leader || m_CompanionSettings != Mask)
	{
		m_CompanionPlan = Companion::Find(World, Helper, Leader, Input, Settings);
		m_CompanionTick = Tick;
		m_CompanionHelper = Helper;
		m_CompanionLeader = Leader;
		m_CompanionSettings = Mask;
	}
	if(m_CompanionPlan.m_Valid)
	{
		Input = m_CompanionPlan.m_Input;
		m_CompanionStatus = Settings.m_TargetMode && distance(World.GetCharacterById(Helper)->Core()->m_Pos, m_CompanionTarget) < 32 && length(World.GetCharacterById(Helper)->Core()->m_Vel) < 2 ? 4 : 1;
	}
	else
	{
		Quiet();
		m_CompanionStatus = 2;
	}
	m_aInputData[Slot] = Input;
	return true;
}
