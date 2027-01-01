#include "pair_flight.h"

#include "duel_simulation.h"
#include "hammer_helpers.h"

#include <game/client/prediction/entities/character.h>
#include <game/client/prediction/gameworld.h>
#include <game/collision.h>

#include <algorithm>
#include <cmath>
namespace PairFlight
{
	namespace
	{
		bool Frozen(CCharacter *p) { return p->m_FreezeTime || p->Core()->m_DeepFrozen || p->Core()->m_LiveFrozen; }
		bool Unsafe(CGameWorld &w, CCharacter *p)
		{
			const vec2 q = p->Core()->m_Pos;
			auto *c = w.Collision();
			if(q.x < 14 || q.y < 14 || q.x >= c->GetWidth() * 32 - 14 || q.y >= c->GetHeight() * 32 - 14 || Frozen(p))
				return true;
			for(vec2 d : {vec2(0, 0), vec2(-10, -10), vec2(10, -10), vec2(-10, 10), vec2(10, 10)})
				if(Duel::Hazard(w, c->GetPureMapIndex(q + d), p->Team()))
					return true;
			return false;
		}
		CPlan Evaluate(CGameWorld &Source, std::array<int, 2> Players, std::array<CNetObj_PlayerInput, 2> Previous, vec2 Goal, const Companion::CSettings &Settings, int Steer, int Jumps, int Hooks, int Strikes)
		{
			CGameWorld w;
			w.CopyWorld(&Source, CGameWorld::ECopyMode::MOVEMENT_SIMULATION);
			w.m_LocalClientId = Players[0];
			w.m_WorldConfig.m_PredictTiles = true;
			w.m_WorldConfig.m_PredictDDRace = true;
			w.m_WorldConfig.m_PredictFreeze = 1;
			w.m_WorldConfig.m_PredictWeapons = true;
			w.m_WorldConfig.m_PredictEvents = false;
			w.m_PredictedEvents.clear();
			CPlan Plan;
			const int Ticks = std::clamp(Settings.m_Ticks, 8, MaxTicks);
			for(int Step = 0; Step < Ticks; ++Step)
			{
				auto *a = w.GetCharacterById(Players[0]);
				auto *b = w.GetCharacterById(Players[1]);
				if(!a || !b)
					return {};
				const vec2 Center = (a->Core()->m_Pos + b->Core()->m_Pos) * 0.5f;
				const vec2 Velocity = (a->Core()->m_Vel + b->Core()->m_Vel) * 0.5f;
				const vec2 ToGoal = Goal - Center;
				std::array<CNetObj_PlayerInput, 2> Inputs{};
				for(int n = 0; n < 2; ++n)
				{
					auto *p = n ? b : a;
					auto *other = n ? a : b;
					const vec2 Delta = other->Core()->m_Pos - p->Core()->m_Pos;
					auto &Input = Inputs[n];
					Input.m_PlayerFlags = PLAYERFLAG_PLAYING;
					Input.m_Fire = (Previous[n].m_Fire + (Previous[n].m_Fire & 1)) & INPUT_STATE_MASK;
					Input.m_WantedWeapon = WEAPON_HAMMER + 1;
					Input.m_Direction = Steer;
					// Formation takes priority when the partners are about to leave hammer range.
					if(std::abs(Delta.x) > 44)
						Input.m_Direction = Delta.x > 0 ? 1 : -1;
					else if(std::abs(ToGoal.x) < std::max(16.0f, std::abs(Velocity.x) * 4))
						Input.m_Direction = Velocity.x > 0.6f ? -1 : Velocity.x < -0.6f ? 1 :
														  0;
					Input.m_Jump = Settings.m_Jump && Step == 0 && (Jumps & (1 << n)) && !p->GetInput().m_Jump &&
						       (p->IsGrounded() || !(p->Core()->m_Jumped & 2));
					const vec2 Aim = length(Delta) > 0.01f ? normalize(Delta) : vec2(n ? 1 : -1, 0);
					Input.m_TargetX = static_cast<int>(Aim.x * 1000);
					Input.m_TargetY = static_cast<int>(Aim.y * 1000);
					const bool Clear = !w.Collision()->IntersectLine(p->Core()->m_Pos, other->Core()->m_Pos, nullptr, nullptr);
					Input.m_Hook = Settings.m_Hook && Hooks && Clear && !p->Core()->m_HookHitDisabled &&
						       length(Delta) < static_cast<float>(p->Core()->m_Tuning.m_HookLength) && p->Core()->m_HookState != HOOK_RETRACTED;
					if(Input.m_Hook && p->Core()->m_HookState == HOOK_GRABBED && p->Core()->HookedPlayer() != other->GetCid())
						Input.m_Hook = 0;
					const float DesiredY = std::clamp(ToGoal.y * 0.1f, -8.0f, 8.0f);
					const bool Lift = ToGoal.y < 80 && Velocity.y > DesiredY + 1.0f;
					const bool Allowed = Strikes == 3 || (Strikes == 1 && n == 0) || (Strikes == 2 && n == 1);
					vec2 HammerAim;
					if(Settings.m_Hammer && Allowed && (Lift || Frozen(other)) && !Frozen(p) && Clear && !p->HammerHitDisabled() && p->GetWeaponGot(WEAPON_HAMMER) &&
						p->GetReloadTimer() == 0 && Assist::HammerTarget(p->Core()->m_Pos, other->Core()->m_Pos, 63, 28, HammerAim))
						Input.m_Fire = (Input.m_Fire + 1) & INPUT_STATE_MASK;
				}
				if(Step == 0)
					Plan.m_Inputs = Inputs;
				// Match server client-id ordering, including asymmetric weak/strong hooks.
				for(int order = 0; order < 2; ++order)
				{
					const int n = Players[0] < Players[1] ? order : 1 - order;
					auto *p = w.GetCharacterById(Players[n]);
					p->OnPredictedInput(&Inputs[n]);
					p->OnDirectInput(&Inputs[n]);
				}
				Previous = Inputs;
				++w.m_GameTick;
				w.Tick();
				a = w.GetCharacterById(Players[0]);
				b = w.GetCharacterById(Players[1]);
				if(!a || !b)
					return {};
				Plan.m_Unsafe += Unsafe(w, a) + Unsafe(w, b);
				const vec2 NewCenter = (a->Core()->m_Pos + b->Core()->m_Pos) * 0.5f;
				const float Separation = distance(a->Core()->m_Pos, b->Core()->m_Pos);
				const float Error = distance(NewCenter, Goal);
				if(Step == 0)
					Plan.m_Score = 0;
				Plan.m_Score -= Error * 0.2f + std::max(0.0f, Separation - 38) * 1.5f;
				if(Step == Ticks - 1)
					Plan.m_Score -= Error * 3 + length((a->Core()->m_Vel + b->Core()->m_Vel) * 0.5f) * 0.5f;
			}
			Plan.m_Valid = true;
			return Plan;
		}
	}
	CPlan Find(CGameWorld &Source, std::array<int, 2> Players, std::array<CNetObj_PlayerInput, 2> Previous, vec2 Goal, const Companion::CSettings &Settings)
	{
		auto *a = Source.GetCharacterById(Players[0]);
		auto *b = Source.GetCharacterById(Players[1]);
		if(!a || !b || Players[0] == Players[1] || !Source.Collision() || !Source.Teams()->CanCollide(Players[0], Players[1]) ||
			!std::isfinite(Goal.x) || !std::isfinite(Goal.y))
			return {};
		int Count = 0;
		for(int t = 0; t < CGameWorld::NUM_ENTTYPES; ++t)
			if(CGameWorld::IsMovementEntityType(t))
				for(auto *e = Source.FindFirst(t); e; e = e->TypeNext())
					if(++Count > Companion::MaxEntities)
						return {};
		CPlan Best;
		for(int Steer : {-1, 0, 1})
			for(int Jumps = 0; Jumps < 4; ++Jumps)
				for(int Hooks = 0; Hooks < 2; ++Hooks)
					for(int Strikes = 0; Strikes < 4; ++Strikes)
					{
						if((!Settings.m_Jump && Jumps) || (!Settings.m_Hook && Hooks) || (!Settings.m_Hammer && Strikes))
							continue;
						auto Plan = Evaluate(Source, Players, Previous, Goal, Settings, Steer, Jumps, Hooks, Strikes);
						if(Plan.m_Valid && (!Best.m_Valid || Plan.m_Unsafe < Best.m_Unsafe || (Plan.m_Unsafe == Best.m_Unsafe && Plan.m_Score > Best.m_Score)))
							Best = Plan;
					}
		return Best;
	}
}
