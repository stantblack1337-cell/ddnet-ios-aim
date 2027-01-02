#include "duel_simulation.h"

#include "avoid_helpers.h"
#include "hammer_helpers.h"

#include <engine/shared/config.h>

#include <game/client/prediction/entities/character.h>
#include <game/client/prediction/gameworld.h>
#include <game/collision.h>
#include <game/mapitems.h>
namespace Duel
{
	bool TerrainAnchor(CGameWorld &World, int Player, vec2 Goal, float Reach, vec2 &Anchor)
	{
		auto *pLocal = World.GetCharacterById(Player);
		if(!pLocal)
			return false;
		const vec2 Origin = pLocal->Core()->m_Pos;
		if(length(Goal - Origin) < 1 || Reach < 32)
			return false;
		const vec2 Desired = normalize(Goal - Origin);
		float Best = -1e20f;
		bool Found = false;
		for(int Ray = -4; Ray < 4; ++Ray)
		{
			const float Angle = std::atan2(Desired.y, Desired.x) + Ray * pi / 4;
			const vec2 Direction(std::cos(Angle), std::sin(Angle));
			vec2 Hit, Before;
			int Tele = 0;
			const int Tile = World.Collision()->IntersectLineTeleHook(Origin, Origin + Direction * Reach, &Hit, &Before, &Tele);
			if(!Tile || Tile == TILE_NOHOOK || Tele || dot(Direction, Desired) < 0.15f || distance(Origin, Hit) < 32)
				continue;
			vec2 CharacterHit;
			if(World.IntersectCharacter(Origin, Hit, 2.0f, CharacterHit, pLocal, pLocal->GetCid()))
				continue;
			const float Score = dot(Direction, Desired) * Reach - distance(Hit, Goal) * 0.25f + (Hit.y < Origin.y ? 24.0f : 0.0f);
			if(Score > Best)
			{
				Best = Score;
				Anchor = Hit;
				Found = true;
			}
		}
		if(pLocal->Core()->m_HookState == HOOK_GRABBED && pLocal->Core()->HookedPlayer() < 0)
		{
			const vec2 Delta = pLocal->Core()->m_HookPos - Origin;
			if(length(Delta) > 1 && dot(normalize(Delta), Desired) > 0.15f)
			{
				Anchor = pLocal->Core()->m_HookPos;
				Found = true;
			}
		}
		return Found;
	}
	int NearestOpponent(CGameWorld &World, int Player, int OtherLocal, float Range, std::span<const int> Excluded)
	{
		auto *p = World.GetCharacterById(Player);
		if(!p || !std::isfinite(Range) || Range <= 0)
			return -1;
		int Best = -1;
		for(int Id = 0; Id < MAX_CLIENTS; ++Id)
		{
			if(Id == Player || Id == OtherLocal || std::find(Excluded.begin(), Excluded.end(), Id) != Excluded.end() || !p->CanCollide(Id))
				continue;
			auto *e = World.GetCharacterById(Id);
			if(!e || e->Core()->m_Super || e->Core()->m_Invincible)
				continue;
			const float Span = distance(p->Core()->m_Pos, e->Core()->m_Pos);
			if(std::isfinite(Span) && Span < Range)
			{
				Range = Span;
				Best = Id;
			}
		}
		return Best;
	}
	bool Hazard(CGameWorld &World, int Index, int Team, bool IncludeDeath)
	{
		if(Index < 0)
			return true;
		const auto *pCollision = World.Collision();
		const auto Dangerous = [IncludeDeath](int Tile) { return Tile == TILE_FREEZE || Tile == TILE_DFREEZE || Tile == TILE_LFREEZE || (IncludeDeath && Tile == TILE_DEATH); };
		if(Dangerous(pCollision->GetTileIndex(Index)) || Dangerous(pCollision->GetFrontTileIndex(Index)))
			return true;
		const int Type = pCollision->GetSwitchType(Index);
		if(!Dangerous(Type) || (Type == TILE_FREEZE && pCollision->GetSwitchDelay(Index) <= 0))
			return false;
		const int Number = pCollision->GetSwitchNumber(Index);
		return Number == 0 || (Number > 0 && static_cast<size_t>(Number) < World.Switchers().size() && Team >= 0 && Team < NUM_DDRACE_TEAMS && World.Switchers()[Number].m_aStatus[Team]);
	}
	Duel::COutcome Simulate(CGameWorld &Source, int Local, int Enemy, CNetObj_PlayerInput Input, vec2 Goal, bool HasHazard, vec2 Trap, int Ticks, Duel::CPattern Pattern, bool Contain, bool Guarding, bool TransferStrike, const std::array<int, Duel::MaxThreats> &Threats)
	{
		CGameWorld World;
		World.CopyWorld(&Source, CGameWorld::ECopyMode::MOVEMENT_SIMULATION);
		World.m_LocalClientId = Local;
		World.m_WorldConfig.m_PredictTiles = true;
		World.m_WorldConfig.m_PredictDDRace = true;
		World.m_WorldConfig.m_PredictFreeze = 1;
		World.m_WorldConfig.m_PredictWeapons = true;
		World.m_WorldConfig.m_PredictEvents = false;
		World.m_PredictedEvents.clear();
		Duel::COutcome Result{0, 0};
		const auto *pInitialEnemy = Source.GetCharacterById(Enemy);
		const vec2 InitialEnemy = pInitialEnemy ? pInitialEnemy->Core()->m_Pos : Goal;
		const int InitialDirection = Input.m_Direction;
		std::array<bool, Duel::MaxThreats> CaptureEligible{};
		for(int Slot = 0; Slot < Duel::MaxThreats; ++Slot)
			if(auto *pOther = Source.GetCharacterById(Threats[Slot]); pOther && !pOther->m_FreezeTime && !pOther->Core()->m_DeepFrozen && !pOther->Core()->m_LiveFrozen)
				CaptureEligible[Slot] = !Hazard(Source, Source.Collision()->GetPureMapIndex(pOther->Core()->m_Pos), pOther->Team(), false);

		for(int Step = 0; Step < Ticks; ++Step)
		{
			auto *pLocal = World.GetCharacterById(Local);
			if(!pLocal)
				return Result;
			const vec2 Previous = pLocal->Core()->m_Pos;
			// Releasing after the first tick predicts the real jump edge rather than a held auto-jump.
			if(Step > 0)
			{
				Input.m_Jump = Pattern.m_JumpAfter > 0 && Step == Pattern.m_JumpAfter ? 1 : 0;
				Input.m_Fire = (Input.m_Fire + (Input.m_Fire & 1)) & INPUT_STATE_MASK;
			}
			if(Pattern.m_TurnAfter > 0 && Step >= Pattern.m_TurnAfter)
				Input.m_Direction = -InitialDirection;
			if(Pattern.m_RehookAfter > 0 && Step >= Pattern.m_RehookAfter)
				Input.m_Hook = 1;
			else if(Pattern.m_ReleaseAfter > 0 && Step >= Pattern.m_ReleaseAfter)
				Input.m_Hook = 0;
			if(Pattern.m_BrakeAfter > 0 && Step >= Pattern.m_BrakeAfter)
				Input.m_Direction = Assist::BrakeDirection(pLocal->Core()->m_Vel.x);
			if(Contain && Input.m_Hook && pLocal->Core()->HookedPlayer() == Enemy)
				if(auto *pCaptive = World.GetCharacterById(Enemy); pCaptive &&
										   (pCaptive->m_FreezeTime || pCaptive->Core()->m_DeepFrozen || pCaptive->Core()->m_LiveFrozen || Hazard(World, World.Collision()->GetPureMapIndex(pCaptive->Core()->m_Pos), pLocal->Team(), false)) &&
										   !Duel::MayPull(true, HasHazard, pLocal->Core()->m_Pos, pCaptive->Core()->m_Pos, Trap))
					Input.m_Hook = 0;
			if(HasHazard && Input.m_Hook && pLocal->Core()->HookedPlayer() == Enemy)
				if(auto *pCaptive = World.GetCharacterById(Enemy); pCaptive && Duel::ReleaseThrow(pLocal->Core()->m_Pos, pCaptive->Core()->m_Pos, pCaptive->Core()->m_Vel, Trap))
					Input.m_Hook = 0;
			// Stress the plan against nearby opponents approaching, hooking and using
			// their currently held hammer. These inputs affect only the copied world.
			for(int Id : Threats)
			{
				auto *pThreat = World.GetCharacterById(Id);
				if(!pThreat || pThreat->m_FreezeTime || pThreat->Core()->m_DeepFrozen || pThreat->Core()->m_LiveFrozen)
					continue;
				auto ThreatInput = pThreat->GetInput();
				const vec2 Delta = pLocal->Core()->m_Pos - pThreat->Core()->m_Pos;
				const vec2 Aim = Duel::HookAim(pThreat->Core()->m_Pos, pLocal->Core()->m_Pos, pLocal->Core()->m_Vel, static_cast<float>(pThreat->Core()->m_Tuning.m_HookFireSpeed), CCharacterCore::PhysicalSize() * Duel::HookMuzzleScale);
				if(length(Aim) > 1)
				{
					ThreatInput.m_TargetX = static_cast<int>(normalize(Aim).x * 1000);
					ThreatInput.m_TargetY = static_cast<int>(normalize(Aim).y * 1000);
				}
				ThreatInput.m_Direction = std::abs(Delta.x) > 28 ? (Delta.x > 0 ? 1 : -1) : 0;
				ThreatInput.m_Jump = Step == 0 && Delta.y < -48 && pThreat->IsGrounded();
				const bool ThreatHookAllowed = length(Delta) < static_cast<float>(pThreat->Core()->m_Tuning.m_HookLength) && !pThreat->Core()->m_HookHitDisabled &&
							       !World.Collision()->IntersectLine(pThreat->Core()->m_Pos, pLocal->Core()->m_Pos, nullptr, nullptr);
				ThreatInput.m_Hook = Duel::HookCommand(ThreatHookAllowed, pThreat->Core()->m_HookState == HOOK_RETRACTED, pThreat->Core()->m_HookState == HOOK_GRABBED && pThreat->Core()->HookedPlayer() != Local);
				const bool Attack = pThreat->GetActiveWeapon() == WEAPON_HAMMER && !pThreat->HammerHitDisabled() && pThreat->GetReloadTimer() == 0 && length(Delta) < Duel::StrikeRange;
				if(Attack && length(Delta) > 1)
				{
					ThreatInput.m_TargetX = static_cast<int>(normalize(Delta).x * 1000);
					ThreatInput.m_TargetY = static_cast<int>(normalize(Delta).y * 1000);
				}
				ThreatInput.m_Fire = (ThreatInput.m_Fire + ((ThreatInput.m_Fire & 1) ? 1 : Attack ? 1 :
														    0)) &
						     INPUT_STATE_MASK;
				pThreat->OnDirectInput(&ThreatInput);
				pThreat->OnPredictedInput(&ThreatInput);
			}
			if(TransferStrike)
				if(auto *pCaptive = World.GetCharacterById(Enemy))
				{
					auto Escape = pCaptive->GetInput();
					Escape.m_Direction = Trap.x > pCaptive->Core()->m_Pos.x ? -1 : 1;
					Escape.m_Jump = Step % 2;
					Escape.m_Hook = 0;
					Escape.m_Fire = (Escape.m_Fire + (Escape.m_Fire & 1)) & INPUT_STATE_MASK;
					pCaptive->OnDirectInput(&Escape);
					pCaptive->OnPredictedInput(&Escape);
				}
			if(Pattern.m_TrackTarget && Step > 0)
				if(auto *pTarget = World.GetCharacterById(Enemy))
				{
					const vec2 Aim = Duel::HookAim(pLocal->Core()->m_Pos, pTarget->Core()->m_Pos, pTarget->Core()->m_Vel, static_cast<float>(pLocal->Core()->m_Tuning.m_HookFireSpeed), CCharacterCore::PhysicalSize() * Duel::HookMuzzleScale);
					if(length(Aim) > 1)
					{
						Input.m_TargetX = static_cast<int>(normalize(Aim).x * 1000);
						Input.m_TargetY = static_cast<int>(normalize(Aim).y * 1000);
					}
				}
			bool HammerContact = false;
			if(auto *pTarget = World.GetCharacterById(Enemy))
			{
				Result.m_HookedEnemy |= pLocal->Core()->HookedPlayer() == Enemy;
				Result.m_ControlledEnemy |= Result.m_HookedEnemy;
				Result.m_BodyContact |= distance(pLocal->Core()->m_Pos, pTarget->Core()->m_Pos) < CCharacterCore::PhysicalSize() + 2;
				vec2 HammerDirection;
				HammerContact = (Input.m_Fire & 1) && pLocal->GetActiveWeapon() == WEAPON_HAMMER && pLocal->GetReloadTimer() == 0 && !pLocal->HammerHitDisabled() && pLocal->CanCollide(Enemy) &&
						Assist::HammerTarget(pLocal->Core()->m_Pos, pTarget->Core()->m_Pos, Duel::StrikeRange, CCharacterCore::PhysicalSize(), HammerDirection) &&
						!World.Collision()->IntersectLine(pLocal->Core()->m_Pos, pTarget->Core()->m_Pos, nullptr, nullptr);
			}
			pLocal->OnDirectInput(&Input);
			pLocal->OnPredictedInput(&Input);
			++World.m_GameTick;
			World.Tick();
			int Entities = 0;
			for(int Type = 0; Type < CGameWorld::NUM_ENTTYPES; ++Type)
				for(auto *pEntity = World.FindFirst(Type); pEntity; pEntity = pEntity->TypeNext())
					if(++Entities > Duel::MaxEntities)
						return {};
			pLocal = World.GetCharacterById(Local);
			if(!pLocal || pLocal->m_FreezeTime || pLocal->Core()->m_DeepFrozen || pLocal->Core()->m_LiveFrozen)
				return Result;
			Result.m_HookedEnemy |= pLocal->Core()->HookedPlayer() == Enemy;
			Result.m_HammeredEnemy |= HammerContact && pLocal->GetReloadTimer() > 0;
			Result.m_ControlledEnemy |= Result.m_HookedEnemy || Result.m_HammeredEnemy;
			const vec2 Position = pLocal->Core()->m_Pos;
			if(!std::isfinite(Position.x) || !std::isfinite(Position.y))
				return {};
			if(Position.x < 0 || Position.y < 0 || Position.x >= World.Collision()->GetWidth() * 32 || Position.y >= World.Collision()->GetHeight() * 32)
				return Result;
			for(vec2 Offset : {vec2(0, 0), vec2(-Duel::SafetyPadding, 0), vec2(Duel::SafetyPadding, 0), vec2(0, -Duel::SafetyPadding), vec2(0, Duel::SafetyPadding)})
			{
				if(Hazard(World, World.Collision()->GetPureMapIndex(Position + Offset), pLocal->Team()))
					return Result;
				for(int Index : World.Collision()->GetMapIndices(Previous + Offset, Position + Offset, 32))
					if(Hazard(World, Index, pLocal->Team()))
						return Result;
			}
			++Result.m_SafeTicks;
			Result.m_LocalPosition = Position;
			Result.m_LocalVelocity = pLocal->Core()->m_Vel;
			Result.m_OtherCaptures = 0;
			for(int Slot = 0; Slot < Duel::MaxThreats; ++Slot)
				if(CaptureEligible[Slot])
					if(auto *pOther = World.GetCharacterById(Threats[Slot]); pOther && Hazard(World, World.Collision()->GetPureMapIndex(pOther->Core()->m_Pos), pOther->Team(), false))
						++Result.m_OtherCaptures;

			Result.m_Value = -Duel::PositionWeight * distance(Position, Goal) + Duel::ApproachValue(Position, pLocal->Core()->m_Vel, Goal);
			if(auto *pEnemy = World.GetCharacterById(Enemy))
			{
				if(!Guarding)
					Result.m_Value += Duel::PositionWeight * (distance(Position, Goal) - distance(Position, Goal + pEnemy->Core()->m_Pos - InitialEnemy));

				if(g_Config.m_ClAutoPvpMotion && !Guarding && !pEnemy->m_FreezeTime && !pEnemy->Core()->m_DeepFrozen && !pEnemy->Core()->m_LiveFrozen)
					Result.m_Value += Duel::CombatValue(Position, pLocal->Core()->m_Vel, pEnemy->Core()->m_Pos);
				if(g_Config.m_ClAutoPvpTechnique && Result.m_HookedEnemy && Result.m_HammeredEnemy)
					Result.m_Value += Duel::HookHammerReward;
				Result.m_EnemyPosition = pEnemy->Core()->m_Pos;
				Result.m_EnemyVelocity = pEnemy->Core()->m_Vel;
				const bool InsideFreeze = Hazard(World, World.Collision()->GetPureMapIndex(pEnemy->Core()->m_Pos), pLocal->Team(), false);
				Result.m_EndsInsideFreeze = InsideFreeze;
				if(Contain && InsideFreeze)
					++Result.m_ContainedTicks;
				Result.m_FrozeEnemy = (Contain && InsideFreeze) || pEnemy->m_FreezeTime || pEnemy->Core()->m_DeepFrozen || pEnemy->Core()->m_LiveFrozen;
				if(Result.m_FrozeEnemy)
					Result.m_Value += Duel::FrozenReward;
				if(HasHazard && !InsideFreeze)
					Result.m_Value += Duel::TransferValue(InitialEnemy, pEnemy->Core()->m_Pos, pEnemy->Core()->m_Vel, Trap);
				for(int Id : Threats)
					if(auto *pThreat = World.GetCharacterById(Id); pThreat && !pThreat->m_FreezeTime && !pThreat->Core()->m_DeepFrozen && !pThreat->Core()->m_LiveFrozen)
						Result.m_Value -= std::max(0.0f, Duel::ThreatClearance - distance(Position, pThreat->Core()->m_Pos)) * Duel::ThreatWeight;
			}
		}
		return Result;
	}
}
