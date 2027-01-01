#include "freeze_transit.h"

#include "duel_simulation.h"
#include "hammer_helpers.h"

#include <game/client/prediction/entities/character.h>
#include <game/client/prediction/gameworld.h>
#include <game/collision.h>
#include <game/mapitems.h>

#include <algorithm>
#include <cmath>
namespace FreezeTransit
{
	namespace
	{
		bool Frozen(CCharacter *p) { return p->m_FreezeTime > 0; }
		bool Safe(CGameWorld &w, CCharacter *p)
		{
			if(Frozen(p) || p->Core()->m_DeepFrozen || p->Core()->m_LiveFrozen)
				return false;
			for(vec2 d : {vec2(0, 0), vec2(-14, -14), vec2(14, -14), vec2(-14, 14), vec2(14, 14)})
				if(Duel::Hazard(w, w.Collision()->GetPureMapIndex(p->Core()->m_Pos + d), p->Team()))
					return false;
			return true;
		}
		bool FatalPoint(CGameWorld &w, vec2 q, int Team)
		{
			auto *c = w.Collision();
			if(!std::isfinite(q.x) || !std::isfinite(q.y) || q.x < 0 || q.y < 0 || q.x >= c->GetWidth() * 32 || q.y >= c->GetHeight() * 32)
				return true;
			const int Index = c->GetPureMapIndex(q);
			const auto Dangerous = [](int t) { return t == TILE_DEATH || t == TILE_DFREEZE || t == TILE_LFREEZE; };
			return Dangerous(c->GetTileIndex(Index)) || Dangerous(c->GetFrontTileIndex(Index)) ||
			       (Dangerous(c->GetSwitchType(Index)) && Duel::Hazard(w, Index, Team));
		}
		bool Fatal(CGameWorld &w, CCharacter *p)
		{
			if(p->Core()->m_DeepFrozen || p->Core()->m_LiveFrozen)
				return true;
			for(vec2 d : {vec2(0, 0), vec2(-14, -14), vec2(14, -14), vec2(-14, 14), vec2(14, 14)})
				if(FatalPoint(w, p->Core()->m_Pos + d, p->Team()))
					return true;
			return false;
		}
		// Fast motion must not skip lethal or deep-freeze tiles between endpoints.
		bool SweepSafe(CGameWorld &w, vec2 From, CCharacter *p)
		{
			const float Distance = distance(From, p->Core()->m_Pos);
			if(!std::isfinite(Distance) || Distance > 512)
				return false;
			const int Steps = std::max(1, static_cast<int>(std::ceil(Distance / 8)));
			for(int k = 1; k <= Steps; ++k)
				for(vec2 d : {vec2(0, 0), vec2(-14, -14), vec2(14, -14), vec2(-14, 14), vec2(14, 14)})
					if(FatalPoint(w, From + (p->Core()->m_Pos - From) * (static_cast<float>(k) / Steps) + d, p->Team()))
						return false;
			return true;
		}
		bool Bounded(CGameWorld &w)
		{
			int Count = 0;
			for(int t = 0; t < CGameWorld::NUM_ENTTYPES; ++t)
				if(CGameWorld::IsMovementEntityType(t))
					for(auto *e = w.FindFirst(t); e; e = e->TypeNext())
						if(++Count > MaxEntities)
							return false;
			return true;
		}
		bool FirstBand(CGameWorld &w, vec2 From, vec2 Goal, int Team, float &Exit)
		{
			const float Distance = distance(From, Goal);
			if(Distance < 48)
				return false;
			bool Seen = false;
			for(float s = 0; s <= std::min(Distance, 2400.0f); s += 8)
			{
				const vec2 p = From + (Goal - From) * (s / Distance);
				const bool Hazard = Duel::Hazard(w, w.Collision()->GetPureMapIndex(p), Team, false);
				if(Hazard)
				{
					Seen = true;
					Exit = s;
				}
				else if(Seen)
				{
					Exit = s;
					return true;
				}
			}
			return false;
		}
		CPlan Try(CGameWorld &Source, std::array<int, 2> Players, std::array<CNetObj_PlayerInput, 2> Previous, vec2 Goal, int Mode, float Exit, bool Hammer, bool Hook)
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
			const vec2 Start = (w.GetCharacterById(Players[0])->Core()->m_Pos + w.GetCharacterById(Players[1])->Core()->m_Pos) * 0.5f;
			const vec2 Direction = normalize(Goal - Start);
			std::array<bool, 2> Touched{};
			int Stable = 0;
			for(int Step = 0; Step < MaxTicks; ++Step)
			{
				auto *a = w.GetCharacterById(Players[0]);
				auto *b = w.GetCharacterById(Players[1]);
				if(!a || !b || Fatal(w, a) || Fatal(w, b))
					return {};
				std::array<CNetObj_PlayerInput, 2> Inputs{};
				for(int n = 0; n < 2; ++n)
				{
					auto *p = n ? b : a;
					auto *other = n ? a : b;
					Plan.m_Positions[Step][n] = p->Core()->m_Pos;
					Plan.m_Frozen[Step][n] = Frozen(p);
					Touched[n] |= Frozen(p);
					Plan.m_FrozenTicks += Frozen(p);
					auto &Input = Inputs[n];
					Input.m_PlayerFlags = PLAYERFLAG_PLAYING;
					Input.m_TargetY = -1;
					Input.m_Fire = (Previous[n].m_Fire + (Previous[n].m_Fire & 1)) & INPUT_STATE_MASK;
					Input.m_WantedWeapon = WEAPON_HAMMER + 1;
					const vec2 Delta = other->Core()->m_Pos - p->Core()->m_Pos;
					if(length(Delta) > 0.01f)
					{
						const vec2 Aim = normalize(Delta);
						Input.m_TargetX = static_cast<int>(Aim.x * 1000);
						Input.m_TargetY = static_cast<int>(Aim.y * 1000);
					}
					if(!Frozen(p))
					{
						const float TargetX = Goal.x - p->Core()->m_Pos.x;
						Input.m_Direction = TargetX > 24 ? 1 : TargetX < -24 ? -1 :
												       0;
						Input.m_Jump = Mode == 1 && Step == 0 && !p->GetInput().m_Jump && (p->IsGrounded() || !(p->Core()->m_Jumped & 2));
						if(Hook && !Frozen(other) && ((Touched[0] && Touched[1]) || (Mode == 1 && Step < 8)))
							Input.m_Hook = p->Core()->m_HookState != HOOK_RETRACTED;
						// A later hammer pulse preserves the jump impulse instead of overwriting it.
						const bool Shot = (Mode == 1 && Step == 1) || (Mode == 2 && Step == 0);
						vec2 HammerAim;
						if(Hammer && Shot && !p->HammerHitDisabled() && p->GetWeaponGot(WEAPON_HAMMER) && p->GetReloadTimer() == 0 &&
							!w.Collision()->IntersectLine(p->Core()->m_Pos, other->Core()->m_Pos, nullptr, nullptr) && Assist::HammerTarget(p->Core()->m_Pos, other->Core()->m_Pos, 63, 28, HammerAim))
							Input.m_Fire = (Input.m_Fire + 1) & INPUT_STATE_MASK;
					}
				}
				Plan.m_Inputs[Step] = Inputs;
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
				if(!a || !b || Fatal(w, a) || Fatal(w, b))
					return {};
				if(!SweepSafe(w, Plan.m_Positions[Step][0], a) || !SweepSafe(w, Plan.m_Positions[Step][1], b) || ((Step & 7) == 0 && !Bounded(w)))
					return {};
				const bool Past = dot(a->Core()->m_Pos - Start, Direction) > Exit && dot(b->Core()->m_Pos - Start, Direction) > Exit;
				if(Touched[0] && Touched[1] && Past && Safe(w, a) && Safe(w, b) && distance(a->Core()->m_Pos, b->Core()->m_Pos) < 96 && length(a->Core()->m_Vel - b->Core()->m_Vel) < 6)
					++Stable;
				else
					Stable = 0;
				// Brief contact with an unfreeze edge is insufficient to certify an exit.
				if(Stable >= 4)
				{
					Plan.m_Valid = true;
					Plan.m_Count = Step + 1;
					return Plan;
				}
			}
			return {};
		}
	}
	CPlan Find(CGameWorld &Source, std::array<int, 2> Players, std::array<CNetObj_PlayerInput, 2> Previous, vec2 Goal, bool Jump, bool Hammer, bool Hook)
	{
		auto *a = Source.GetCharacterById(Players[0]);
		auto *b = Source.GetCharacterById(Players[1]);
		if(!a || !b || Players[0] == Players[1] || !Source.Collision() || !Source.Teams()->CanCollide(Players[0], Players[1]) ||
			!std::isfinite(Goal.x) || !std::isfinite(Goal.y))
			return {};
		float Exit = 0;
		const vec2 Start = (a->Core()->m_Pos + b->Core()->m_Pos) * 0.5f;
		if(!FirstBand(Source, Start, Goal, a->Team(), Exit))
			return {};
		int Count = 0;
		for(int t = 0; t < CGameWorld::NUM_ENTTYPES; ++t)
			if(CGameWorld::IsMovementEntityType(t))
				for(auto *e = Source.FindFirst(t); e; e = e->TypeNext())
					if(++Count > MaxEntities)
						return {};
		CPlan Best;
		for(int Mode = 0; Mode < 3; ++Mode)
		{
			if((Mode == 1 && (!Jump || !Hammer)) || (Mode == 2 && !Hammer))
				continue;
			auto Plan = Try(Source, Players, Previous, Goal, Mode, Exit, Hammer, Hook);
			if(Plan.m_Valid && (!Best.m_Valid || Plan.m_Count < Best.m_Count))
				Best = Plan;
		}
		return Best;
	}
}

namespace FreezeTransit
{
	CSoloPlan FindSolo(CGameWorld &Source, int Player, CNetObj_PlayerInput Previous, vec2 Goal, bool Jump)
	{
		CSoloPlan Best;
		auto *pInitial = Source.GetCharacterById(Player);
		if(!pInitial || !Source.Collision() || !Bounded(Source) || !std::isfinite(Goal.x) || !std::isfinite(Goal.y))
			return Best;
		const vec2 Origin = pInitial->Core()->m_Pos;
		if(distance(Origin, Goal) < 32 || Fatal(Source, pInitial))
			return Best;
		const int Wanted = Goal.x > Origin.x ? 1 : -1;
		for(int Direction : {Wanted, 0})
			for(int Hop = 0; Hop <= (Jump ? 1 : 0); ++Hop)
			{
				CGameWorld World;
				World.CopyWorld(&Source, CGameWorld::ECopyMode::MOVEMENT_SIMULATION);
				World.m_LocalClientId = Player;
				World.m_WorldConfig.m_PredictTiles = true;
				World.m_WorldConfig.m_PredictDDRace = true;
				World.m_WorldConfig.m_PredictFreeze = 1;
				World.m_WorldConfig.m_PredictWeapons = true;
				World.m_WorldConfig.m_PredictEvents = false;
				World.m_PredictedEvents.clear();
				CSoloPlan Candidate;
				bool SeenFreeze = pInitial->m_FreezeTime > 0;
				int Settled = 0;
				for(int Step = 0; Step < MaxTicks; ++Step)
				{
					auto *p = World.GetCharacterById(Player);
					if(!p || Fatal(World, p))
						break;
					auto Input = Previous;
					Input.m_Direction = Direction;
					Input.m_Jump = Hop && Step == 0;
					Input.m_Hook = 0;
					Input.m_Fire = (Input.m_Fire + (Input.m_Fire & 1)) & INPUT_STATE_MASK;
					Input.m_WantedWeapon = Input.m_NextWeapon = Input.m_PrevWeapon = 0;
					const vec2 Delta = Goal - p->Core()->m_Pos;
					Input.m_TargetX = static_cast<int>(Delta.x);
					Input.m_TargetY = static_cast<int>(Delta.y);
					if(!Input.m_TargetX && !Input.m_TargetY)
						Input.m_TargetY = -1;
					Input.m_PlayerFlags = PLAYERFLAG_PLAYING;
					Candidate.m_Inputs[Step] = Input;
					Candidate.m_Positions[Step] = p->Core()->m_Pos;
					Candidate.m_Frozen[Step] = p->m_FreezeTime > 0;
					const vec2 Before = p->Core()->m_Pos;
					p->OnDirectInput(&Input);
					p->OnPredictedInput(&Input);
					++World.m_GameTick;
					World.Tick();
					p = World.GetCharacterById(Player);
					if(!p || !Bounded(World) || Fatal(World, p) || !SweepSafe(World, Before, p))
						break;
					SeenFreeze |= p->m_FreezeTime > 0 || Duel::Hazard(World, World.Collision()->GetPureMapIndex(p->Core()->m_Pos), p->Team(), false);
					Settled = SeenFreeze && Safe(World, p) ? Settled + 1 : 0;
					if(Settled >= 4 && distance(Origin, Goal) - distance(p->Core()->m_Pos, Goal) > 32)
					{
						Candidate.m_Valid = true;
						Candidate.m_Count = Step + 1;
						if(!Best.m_Valid || Candidate.m_Count < Best.m_Count)
							Best = Candidate;
						break;
					}
				}
			}
		return Best;
	}
}
