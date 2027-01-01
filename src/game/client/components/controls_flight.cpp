#include "controls.h"
#include "duel_simulation.h"

#include <engine/shared/config.h>

#include <game/client/gameclient.h>
#include <game/client/prediction/entities/character.h>
#include <game/collision.h>

#include <algorithm>

bool CControls::CompanionFreeCamera() const
{
	return !g_Config.m_ClDummyDuel && g_Config.m_ClCompanion && g_Config.m_ClCompanionFlight && g_Config.m_ClCompanionTargetMode &&
	       Client()->State() == IClient::STATE_ONLINE && Client()->DummyConnected() && GameClient()->m_Snap.m_pLocalCharacter &&
	       GameClient()->m_PredictedWorld.GetCharacterById(GameClient()->m_aLocalIds[0]) && GameClient()->m_PredictedWorld.GetCharacterById(GameClient()->m_aLocalIds[1]);
}
void CControls::CompanionPan(vec2 Delta)
{
	if(CompanionFreeCamera())
		m_FlightView.Pan(Delta, Collision()->GetWidth() * 32.0f, Collision()->GetHeight() * 32.0f);
}
void CControls::CompanionCamera(vec2 &Center, float Dt)
{
	Center = m_FlightView.Update(CompanionFreeCamera(), Center, Dt);
}
bool CControls::PairFlightInput(CNetObj_PlayerInput &Input, bool Inactive)
{
	const int Slot = Inactive ? !g_Config.m_ClDummy : g_Config.m_ClDummy;
	const bool Wanted = !g_Config.m_ClDummyDuel && g_Config.m_ClCompanion && g_Config.m_ClCompanionFlight && g_Config.m_ClCompanionTargetMode && Client()->State() == IClient::STATE_ONLINE && Client()->DummyConnected() &&
			    GameClient()->m_Snap.m_pLocalCharacter && GameClient()->m_PredictedWorld.GetCharacterById(GameClient()->m_aLocalIds[0]) &&
			    GameClient()->m_PredictedWorld.GetCharacterById(GameClient()->m_aLocalIds[1]);
	auto Quiet = [&] {
		const int Fire = Inactive ? Input.m_Fire : m_aLastData[Slot].m_Fire;
		Input = {};
		Input.m_TargetY = -1;
		Input.m_PlayerFlags = PLAYERFLAG_PLAYING;
		Input.m_Fire = (Fire + (Fire & 1)) & INPUT_STATE_MASK;
	};
	if(!Wanted)
	{
		m_PairHasHold = false;
		m_PairHolding = false;
		ResetFreezeTransit();
		if(!m_aPairOwned[Slot])
			return false;
		Quiet();
		m_aPairOwned[Slot] = false;
		m_PairTick = -1;
		return true;
	}
	m_aPairOwned[Slot] = true;
	auto &World = GameClient()->m_PredictedWorld;
	const std::array<int, 2> Players{GameClient()->m_aLocalIds[0], GameClient()->m_aLocalIds[1]};
	auto *a = World.GetCharacterById(Players[0]);
	auto *b = World.GetCharacterById(Players[1]);
	if(!Client()->DummyConnected() || !a || !b)
	{
		Quiet();
		m_PairTick = -1;
		m_CompanionStatus = 2;
		return true;
	}
	const auto Frozen = [](CCharacter *p) { return p->m_FreezeTime || p->Core()->m_DeepFrozen || p->Core()->m_LiveFrozen; };
	if(GameClient()->m_Menus.IsActive() || GameClient()->m_Chat.IsActive())
	{
		ResetFreezeTransit();
		Quiet();
		m_PairTick = -1;
		m_CompanionStatus = Frozen(a) || Frozen(b) ? 7 : 2;
		return true;
	}
	if(ApplyFreezeTransit(Input, Inactive))
		return true;
	if(Frozen(a) && Frozen(b))
	{
		Quiet();
		m_PairTick = -1;
		m_CompanionStatus = a->m_FreezeTime > 0 && b->m_FreezeTime > 0 &&
						    !Duel::Hazard(World, World.Collision()->GetPureMapIndex(a->Core()->m_Pos), a->Team(), false) &&
						    !Duel::Hazard(World, World.Collision()->GetPureMapIndex(b->Core()->m_Pos), b->Team(), false) ?
					    10 :
					    6;
		return true;
	}
	const int Tick = World.m_GameTick;
	Companion::CSettings Settings{g_Config.m_ClCompanionDistance, g_Config.m_ClCompanionPrediction / 20,
		g_Config.m_ClCompanionHook != 0, g_Config.m_ClCompanionJump != 0, g_Config.m_ClCompanionHammer != 0, true};
	const vec2 Center = (a->Core()->m_Pos + b->Core()->m_Pos) * 0.5f;
	if(!m_PairHasHold)
	{
		m_PairHold = Center;
		if(World.Collision()->TestBox(Center, vec2(28, 28)) || Duel::Hazard(World, World.Collision()->GetPureMapIndex(Center), a->Team()))
			m_PairHold = a->m_FreezeTime ? b->Core()->m_Pos : a->Core()->m_Pos;
		m_PairHasHold = true;
	}
	Settings.m_Reserve = g_Config.m_ClCompanionFlightReserve;
	vec2 Goal = m_CompanionHasTarget ? m_CompanionTarget : m_PairHold;
	if(!m_CompanionHasTarget || (distance(Center, Goal) < 48 && length((a->Core()->m_Vel + b->Core()->m_Vel) * 0.5f) < 4))
		m_PairHolding = true;
	Settings.m_Hover = m_PairHolding;
	if(!Settings.m_Hover)
		Settings.m_Ticks = g_Config.m_ClCompanionPrediction / 20;
	const int Commit = Settings.m_Hover ? PairFlight::CommitTicks : 2;
	// A separated pair first reforms before travelling to the marked destination.
	if(distance(a->Core()->m_Pos, b->Core()->m_Pos) > 180)
		Goal = Center;
	else if(m_CompanionHasTarget)
	{
		UpdateDuelArena();
		if(m_DuelArena.Ready() && !m_DuelArena.LineSafe(Center, Goal))
		{
			if(m_CompanionRouteTick < 0 || Tick < m_CompanionRouteTick || Tick - m_CompanionRouteTick >= 12)
			{
				const int Reach = Settings.m_Hook ? std::clamp(static_cast<int>(a->Core()->m_Tuning.m_HookLength) / 32, 0, 16) : 0;
				m_CompanionRoute = m_DuelArena.Route(Center, Goal, Reach, -1, Settings.m_Jump);
				m_CompanionRouteTick = Tick;
			}
			Duel::CArena::Advance(m_CompanionRoute.m_Points, Center);
			if(!m_CompanionRoute.m_Points.empty())
				Goal = g_Config.m_ClCompanionFastRoutes ? PairFlight::Waypoint(World, m_DuelArena, m_CompanionRoute, Players, Goal) : m_CompanionRoute.m_Points.front();
			else
			{
				Quiet();
				m_CompanionStatus = 2;
				m_PairTick = -1;
				return true;
			}
		}
	}
	const unsigned Mask = g_Config.m_ClCompanionHook | (g_Config.m_ClCompanionJump << 1) | (g_Config.m_ClCompanionHammer << 2) | (g_Config.m_ClCompanionPrediction << 3) | (g_Config.m_ClCompanionFlightReserve << 13) | (Settings.m_Hover ? 1u << 21 : 0) | (g_Config.m_ClCompanionFastRoutes << 22) | (g_Config.m_ClCompanionFreezeTransit << 23);
	const int Offset = Tick - m_PairTick;
	bool Drift = false;
	if(m_PairPlan.m_Valid && Offset >= 0 && Offset < Commit)
		for(int n = 0; n < 2; ++n)
		{
			auto *p = World.GetCharacterById(Players[n]);
			const bool Frozen = p->m_FreezeTime || p->Core()->m_DeepFrozen || p->Core()->m_LiveFrozen;
			Drift |= distance(p->Core()->m_Pos, m_PairPlan.m_Positions[Offset][n]) > 20 || Frozen != m_PairPlan.m_Frozen[Offset][n];
		}
	if(m_PairTick < 0 || Tick < m_PairTick || Tick - m_PairTick >= Commit || Drift || Mask != m_PairSettings)
	{
		std::array<CNetObj_PlayerInput, 2> Previous{m_aLastData[0], m_aLastData[1]};
		Previous[!g_Config.m_ClDummy] = GameClient()->m_DummyInput;
		m_PairPlan = PairFlight::Find(World, Players, Previous, Goal, Settings);
		m_PairTick = Tick;
		m_PairSettings = Mask;
	}
	if(m_PairPlan.m_Valid)
	{
		Input = m_PairPlan.m_Sequence[Settings.m_Hover ? std::clamp(Tick - m_PairTick, 0, Commit - 1) : 0][Slot];
		m_CompanionStatus = Frozen(a) || Frozen(b) ? 7 : !m_CompanionHasTarget            ? 5 :
							 Settings.m_Hover                         ? 8 :
							 distance(Center, m_CompanionTarget) < 32 ? 4 :
												    1;
	}
	else
	{
		Quiet();
		m_CompanionStatus = 2;
	}
	if(Inactive)
		m_aInputData[Slot] = Input;
	return true;
}
