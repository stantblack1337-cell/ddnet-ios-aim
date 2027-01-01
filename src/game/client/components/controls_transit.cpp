#include "controls.h"
#include "duel_simulation.h"

#include <engine/shared/config.h>

#include <game/client/gameclient.h>
#include <game/client/prediction/entities/character.h>

#include <algorithm>

void CControls::ResetFreezeTransit()
{
	m_TransitPlan.m_Valid = false;
	m_TransitTick = m_TransitScanTick = -1;
}
bool CControls::ApplyFreezeTransit(CNetObj_PlayerInput &Input, bool Inactive)
{
	if(!g_Config.m_ClCompanionFreezeTransit || !m_CompanionHasTarget)
	{
		ResetFreezeTransit();
		return false;
	}
	auto &World = GameClient()->m_PredictedWorld;
	const int Tick = World.m_GameTick;
	const std::array<int, 2> Players{GameClient()->m_aLocalIds[0], GameClient()->m_aLocalIds[1]};
	auto *a = World.GetCharacterById(Players[0]);
	auto *b = World.GetCharacterById(Players[1]);
	if(!a || !b)
		return false;
	const int Slot = Inactive ? !g_Config.m_ClDummy : g_Config.m_ClDummy;
	const vec2 Center = (a->Core()->m_Pos + b->Core()->m_Pos) * 0.5f;
	const unsigned Settings = g_Config.m_ClCompanionJump | (g_Config.m_ClCompanionHammer << 1) | (g_Config.m_ClCompanionHook << 2);
	if(m_TransitPlan.m_Valid)
	{
		const int Offset = Tick - m_TransitTick;
		bool Drift = Offset < 0 || Offset >= m_TransitPlan.m_Count || Settings != m_TransitSettings;
		if(!Drift)
			for(int n = 0; n < 2; ++n)
			{
				auto *p = n ? b : a;
				Drift |= distance(p->Core()->m_Pos, m_TransitPlan.m_Positions[Offset][n]) > 24 ||
					 (p->m_FreezeTime > 0) != m_TransitPlan.m_Frozen[Offset][n] || p->Core()->m_DeepFrozen || p->Core()->m_LiveFrozen;
			}
		if(Drift)
		{
			ResetFreezeTransit();
			m_PairTick = -1;
			m_PairHolding = false;
			m_CompanionRouteTick = -1;
			m_CompanionRoute = {};
		}
	}
	if(!m_TransitPlan.m_Valid && (m_TransitScanTick < 0 || Tick < m_TransitScanTick || Tick - m_TransitScanTick >= 25 || distance(Center, m_TransitScanOrigin) > 64 || Settings != m_TransitSettings))
	{
		std::array<CNetObj_PlayerInput, 2> Previous{m_aLastData[0], m_aLastData[1]};
		Previous[!g_Config.m_ClDummy] = GameClient()->m_DummyInput;
		m_TransitPlan = FreezeTransit::Find(World, Players, Previous, m_CompanionTarget, g_Config.m_ClCompanionJump != 0, g_Config.m_ClCompanionHammer != 0, g_Config.m_ClCompanionHook != 0);
		m_TransitTick = Tick;
		m_TransitScanTick = Tick;
		m_TransitScanOrigin = Center;
		m_TransitSettings = Settings;
	}
	if(!m_TransitPlan.m_Valid)
		return false;
	const int Offset = Tick - m_TransitTick;
	if(Offset < 0 || Offset >= m_TransitPlan.m_Count)
		return false;
	Input = m_TransitPlan.m_Inputs[Offset][Slot];
	m_CompanionStatus = a->m_FreezeTime > 0 && b->m_FreezeTime > 0 &&
					    !Duel::Hazard(World, World.Collision()->GetPureMapIndex(a->Core()->m_Pos), a->Team(), false) &&
					    !Duel::Hazard(World, World.Collision()->GetPureMapIndex(b->Core()->m_Pos), b->Team(), false) ?
				    10 :
				    9;
	if(Inactive)
		m_aInputData[Slot] = Input;
	return true;
}
