#include "companion.h"

#include "duel_simulation.h"

#include <game/client/prediction/entities/character.h>
#include <game/client/prediction/gameworld.h>
#include <game/collision.h>
#include <game/mapitems.h>

#include <algorithm>
#include <array>
#include <cmath>

namespace Companion
{
	namespace
	{
		bool Frozen(const CCharacter *p) { return p->m_FreezeTime || p->Core()->m_DeepFrozen || p->Core()->m_LiveFrozen; }
		bool Unsafe(CGameWorld &World, CCharacter *p)
		{
			const auto Pos = p->Core()->m_Pos;
			auto *c = World.Collision();
			if(Pos.x < 14 || Pos.y < 14 || Pos.x >= c->GetWidth() * 32 - 14 || Pos.y >= c->GetHeight() * 32 - 14)
				return true;
			for(vec2 Offset : {vec2(0, 0), vec2(-10, -10), vec2(10, -10), vec2(-10, 10), vec2(10, 10)})
				if(Duel::Hazard(World, c->GetPureMapIndex(Pos + Offset), p->Team()))
					return true;
			return Frozen(p);
		}
		CPlan Evaluate(CGameWorld &Source, int Helper, int Leader, CNetObj_PlayerInput Input, const CSettings &Settings, bool Brake)
		{
			CGameWorld World;
			World.CopyWorld(&Source, CGameWorld::ECopyMode::MOVEMENT_SIMULATION);
			World.m_LocalClientId = Helper;
			World.m_WorldConfig.m_PredictTiles = true;
			World.m_WorldConfig.m_PredictDDRace = true;
			World.m_WorldConfig.m_PredictFreeze = 1;
			World.m_WorldConfig.m_PredictWeapons = true;
			World.m_WorldConfig.m_PredictEvents = false;
			World.m_PredictedEvents.clear();
			CPlan Plan;
			Plan.m_Input = Input;
			const int Ticks = std::clamp(Settings.m_Ticks, 4, MaxTicks);
			const bool LeaderFrozen = Frozen(Source.GetCharacterById(Leader));
			for(int Step = 0; Step < Ticks; ++Step)
			{
				auto *p = World.GetCharacterById(Helper);
				auto *l = World.GetCharacterById(Leader);
				if(!p || !l)
					return {};
				if(Step > 0)
				{
					Input.m_Jump = 0;
					Input.m_Fire = (Input.m_Fire + (Input.m_Fire & 1)) & INPUT_STATE_MASK;
				}
				if(Brake && Step >= 3)
				{
					Input.m_Direction = p->Core()->m_Vel.x > 0.5f ? -1 : p->Core()->m_Vel.x < -0.5f ? 1 :
															  0;
					Input.m_Hook = 0;
				}
				auto LeadInput = l->GetInput();
				// Replaying the leader's observed input preserves momentum without inventing
				// cooperative actions on the user's behalf.
				LeadInput.m_Fire = (LeadInput.m_Fire + (LeadInput.m_Fire & 1)) & INPUT_STATE_MASK;
				l->OnPredictedInput(&LeadInput);
				l->OnDirectInput(&LeadInput);
				p->OnPredictedInput(&Input);
				p->OnDirectInput(&Input);
				++World.m_GameTick;
				World.Tick();
				p = World.GetCharacterById(Helper);
				l = World.GetCharacterById(Leader);
				if(!p || !l)
					return {};
				Plan.m_OwnUnsafe += Unsafe(World, p);
				Plan.m_LeaderUnsafe += Unsafe(World, l);
				const vec2 Delta = (Settings.m_TargetMode ? Settings.m_Goal : l->Core()->m_Pos) - p->Core()->m_Pos;
				const float Separation = length(Delta);
				const float Error = std::abs(Separation - (Settings.m_TargetMode ? 0 : Settings.m_Distance));
				const float RelativeSpeed = length((Settings.m_TargetMode ? vec2(0, 0) : l->Core()->m_Vel) - p->Core()->m_Vel);
				Plan.m_Score -= Error * 0.1f + RelativeSpeed * 0.4f;
				if(Step == Ticks - 1)
					Plan.m_Score -= Error * 2;
			}
			// An already frozen leader can be rescued, but a healthy leader must never be
			// deliberately pushed into freeze to improve formation distance.
			Plan.m_Score -= Plan.m_OwnUnsafe * 10000.0f + Plan.m_LeaderUnsafe * (LeaderFrozen ? 3000.0f : 20000.0f);
			Plan.m_Score -= Plan.m_Input.m_Hook ? 2.0f : 0.0f;
			Plan.m_Score -= Plan.m_Input.m_Jump ? 1.0f : 0.0f;
			Plan.m_Score -= (Plan.m_Input.m_Fire & 1) ? 3.0f : 0.0f;
			Plan.m_Valid = true;
			return Plan;
		}
	}
	CPlan Find(CGameWorld &Source, int Helper, int Leader, CNetObj_PlayerInput Previous, const CSettings &Settings)
	{
		auto *p = Source.GetCharacterById(Helper);
		auto *l = Source.GetCharacterById(Leader);
		if(!p || !l || Helper == Leader || !Source.Collision() || (!Settings.m_TargetMode && !Source.Teams()->CanCollide(Helper, Leader)))
			return {};
		int Entities = 0;
		for(int Type = 0; Type < CGameWorld::NUM_ENTTYPES; ++Type)
			if(CGameWorld::IsMovementEntityType(Type))
				for(auto *e = Source.FindFirst(Type); e; e = e->TypeNext())
					if(++Entities > MaxEntities)
						return {};
		const vec2 Origin = p->Core()->m_Pos;
		const vec2 LeaderDelta = l->Core()->m_Pos - Origin;
		const vec2 Delta = (Settings.m_TargetMode ? Settings.m_Goal : l->Core()->m_Pos) - Origin;
		if(!std::isfinite(Delta.x) || !std::isfinite(Delta.y))
			return {};
		if((!Settings.m_TargetMode && length(Delta) > 1600) || Frozen(p))
			return {};
		struct CHook
		{
			vec2 m_Aim;
			bool m_Enabled;
		};
		std::array<CHook, 3> Hooks{{{Delta, false}, {LeaderDelta, false}, {vec2(0, -1), false}}};
		const float Reach = std::clamp(static_cast<float>(p->Core()->m_Tuning.m_HookLength), 32.0f, 1000.0f);
		const bool Clear = !Source.Collision()->IntersectLine(Origin, l->Core()->m_Pos, nullptr, nullptr);
		Hooks[1].m_Enabled = Settings.m_Hook && Source.Teams()->CanCollide(Helper, Leader) && Clear && length(LeaderDelta) < Reach && !p->Core()->m_HookHitDisabled &&
				     (length(LeaderDelta) > Settings.m_Distance + 32 || Frozen(l)) &&
				     (!Settings.m_TargetMode || dot(LeaderDelta, Delta) > 0);
		float BestAnchor = -1e20f;
		for(int Ray = 0; Ray < 12 && Settings.m_Hook; ++Ray)
		{
			const float Angle = Ray * 2 * pi / 12;
			const vec2 Direction(std::cos(Angle), std::sin(Angle));
			vec2 Hit, Before;
			int Tele = 0;
			const int Tile = Source.Collision()->IntersectLineTeleHook(Origin, Origin + Direction * Reach, &Hit, &Before, &Tele);
			if(!Tile || Tile == TILE_NOHOOK || Tele || distance(Origin, Hit) < 32)
				continue;
			vec2 CharacterHit;
			if(Source.IntersectCharacter(Origin, Hit, 2.0f, CharacterHit, p, Helper))
				continue;
			const float Score = dot(Direction, normalize(Delta + vec2(0, -0.01f))) * Reach - distance(Hit, Settings.m_TargetMode ? Settings.m_Goal : l->Core()->m_Pos) * 0.3f;
			if(Score > BestAnchor)
			{
				BestAnchor = Score;
				Hooks[2] = {Hit - Origin, true};
			}
		}
		const bool CanHammer = Settings.m_Hammer && Source.Teams()->CanCollide(Helper, Leader) && Clear && length(LeaderDelta) < 63 && p->GetWeaponGot(WEAPON_HAMMER) && !p->HammerHitDisabled() && p->GetReloadTimer() == 0 &&
				       (Frozen(l) || (Settings.m_Boost && !l->IsGrounded() && LeaderDelta.y < -8));
		const int Quiet = (Previous.m_Fire + (Previous.m_Fire & 1)) & INPUT_STATE_MASK;
		CPlan Best;
		for(int Direction : {-1, 0, 1})
			for(int Jump = 0; Jump <= (Settings.m_Jump ? 1 : 0); ++Jump)
				for(int Hook = 0; Hook < 3; ++Hook)
					for(int Strike = 0; Strike <= (CanHammer ? 1 : 0); ++Strike)
						for(int Brake = 0; Brake <= (Settings.m_TargetMode ? 1 : 0); ++Brake)
						{
							if(Hook && (!Hooks[Hook].m_Enabled || p->Core()->m_HookState == HOOK_RETRACTED))
								continue;
							if(Jump && (p->GetInput().m_Jump || (!p->IsGrounded() && (p->Core()->m_Jumped & 2))))
								continue;
							CNetObj_PlayerInput Input{};
							Input.m_PlayerFlags = PLAYERFLAG_PLAYING;
							Input.m_Direction = Direction;
							Input.m_Jump = Jump;
							Input.m_Hook = Hook != 0;
							// Rehook through a release packet when attached to a different object.
							if(Input.m_Hook && p->Core()->m_HookState == HOOK_GRABBED &&
								((Hook == 1 && p->Core()->HookedPlayer() != Leader) || (Hook == 2 && p->Core()->HookedPlayer() >= 0)))
								Input.m_Hook = 0;
							const vec2 Aim = Strike ? LeaderDelta : Hooks[Hook].m_Aim;
							const vec2 Unit = length(Aim) > 0.01f ? normalize(Aim) : vec2(0, -1);
							Input.m_TargetX = static_cast<int>(Unit.x * 1000);
							Input.m_TargetY = static_cast<int>(Unit.y * 1000);
							Input.m_Fire = Strike ? (Quiet + 1) & INPUT_STATE_MASK : Quiet;
							Input.m_WantedWeapon = WEAPON_HAMMER + 1;
							auto Plan = Evaluate(Source, Helper, Leader, Input, Settings, Brake != 0);
							if(Plan.m_Valid && (!Best.m_Valid || Plan.m_OwnUnsafe < Best.m_OwnUnsafe ||
										   (Plan.m_OwnUnsafe == Best.m_OwnUnsafe && (Plan.m_LeaderUnsafe < Best.m_LeaderUnsafe ||
																    (Plan.m_LeaderUnsafe == Best.m_LeaderUnsafe && Plan.m_Score > Best.m_Score)))))
								Best = Plan;
						}
		return Best;
	}
}
