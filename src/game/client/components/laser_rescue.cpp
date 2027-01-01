#include "laser_rescue.h"

#include "duel_simulation.h"

#include <game/client/prediction/entities/character.h>
#include <game/client/prediction/entities/laser.h>
#include <game/client/prediction/gameworld.h>
#include <game/collision.h>
#include <game/mapitems.h>

#include <algorithm>
#include <cmath>
#include <limits>
namespace LaserRescue
{
	namespace
	{
		bool Frozen(const CCharacter *p) { return p->m_FreezeTime || p->Core()->m_DeepFrozen || p->Core()->m_LiveFrozen; }
		bool Bounded(CGameWorld &World)
		{
			int Count = 0;
			for(int Type = 0; Type < CGameWorld::NUM_ENTTYPES; ++Type)
				if(CGameWorld::IsMovementEntityType(Type))
					for(auto *p = World.FindFirst(Type); p; p = p->TypeNext())
						if(++Count > MaxEntities)
							return false;
			return true;
		}
		int ExitDirection(CGameWorld &World, CCharacter *p, vec2 Position)
		{
			auto *c = World.Collision();
			float best = 1e20f;
			int result = 0;
			for(int side : {-1, 1})
				for(int step = 1; step <= 8; ++step)
				{
					vec2 q = Position + vec2(side * step * 32.0f, 0);
					if(q.x < 16 || q.x >= c->GetWidth() * 32 - 16)
						continue;
					if(!Duel::Hazard(World, c->GetPureMapIndex(q), p->Team()) && !c->TestBox(q, vec2(28, 28)))
					{
						float score = distance(q, Position);
						if(score < best)
						{
							best = score;
							result = side;
						}
						break;
					}
				}
			return result;
		}
	}
	CForecast Forecast(CGameWorld &Source, int Local, CNetObj_PlayerInput Input, int Ticks, vec2 Aim, bool Shoot, int FireDelay, bool Jump, int Exit)
	{
		CForecast result;
		Ticks = std::clamp(Ticks, 1, MaxTicks);
		auto *initial = Source.GetCharacterById(Local);
		if(!initial || !Bounded(Source))
			return result;
		CGameWorld world;
		world.CopyWorld(&Source, CGameWorld::ECopyMode::MOVEMENT_SIMULATION);
		world.m_LocalClientId = Local;
		world.m_WorldConfig.m_PredictTiles = true;
		world.m_WorldConfig.m_PredictDDRace = true;
		world.m_WorldConfig.m_PredictFreeze = 1;
		world.m_WorldConfig.m_PredictWeapons = true;
		world.m_WorldConfig.m_PredictEvents = false;
		world.m_PredictedEvents.clear();
		bool wasFrozen = Frozen(initial);
		result.m_FirstFreeze = wasFrozen ? 0 : -1;
		result.m_Path[0] = initial->Core()->m_Pos;
		int fire = (initial->GetInput().m_Fire + (initial->GetInput().m_Fire & 1)) & INPUT_STATE_MASK;
		for(int step = 0; step < Ticks; ++step)
		{
			auto *p = world.GetCharacterById(Local);
			if(!p)
				return {};
			Input.m_Fire = fire;
			if(Shoot)
			{
				Input.m_WantedWeapon = WEAPON_LASER + 1;
				if(step == FireDelay)
					Input.m_Fire = (fire + 1) & INPUT_STATE_MASK;
			}
			if(length(Aim) > 0.1f)
			{
				auto d = normalize(Aim);
				Input.m_TargetX = static_cast<int>(d.x * 1000);
				Input.m_TargetY = static_cast<int>(d.y * 1000);
			}
			if(Jump && wasFrozen)
			{
				Input.m_Jump = 1;
				Input.m_Direction = Exit;
				Input.m_Hook = 0;
			}
			// Selecting the weapon is a separate first packet when the rifle is not held.
			p->OnPredictedInput(&Input);
			p->OnDirectInput(&Input);
			++world.m_GameTick;
			world.Tick();
			p = world.GetCharacterById(Local);
			if(!p)
				return {};
			vec2 position = p->Core()->m_Pos;
			if(!std::isfinite(position.x) || !std::isfinite(position.y) || position.x < 0 || position.y < 0 || position.x >= world.Collision()->GetWidth() * 32 || position.y >= world.Collision()->GetHeight() * 32)
				return {};
			int entities = 0;
			for(int type = 0; type < CGameWorld::NUM_ENTTYPES; ++type)
				for(auto *e = world.FindFirst(type); e; e = e->TypeNext())
					if(++entities > MaxEntities)
						return {};
			result.m_Path[step + 1] = position;
			result.m_FinalFrozen = Frozen(p);
			if(result.m_FinalFrozen)
			{
				++result.m_FrozenTicks;
				if(result.m_FirstFreeze < 0)
					result.m_FirstFreeze = step + 1;
				wasFrozen = true;
			}
			for(auto *e = world.FindFirst(CGameWorld::ENTTYPE_LASER); e; e = e->TypeNext())
			{
				auto *l = static_cast<CLaser *>(e);
				if(l->GetOwner() == Local && l->GetWeaponType() == WEAPON_LASER && l->GetHitClient() == Local && l->GetHitTick() > Source.m_GameTick && result.m_SelfHit < 0)
					result.m_SelfHit = step + 1;
			}
		}
		result.m_Valid = true;
		return result;
	}
	CPlan Find(CGameWorld &Source, int Local, CNetObj_PlayerInput Input, int Ticks, bool AllowJump)
	{
		CPlan best;
		Ticks = std::clamp(Ticks, 8, MaxTicks);
		auto *p = Source.GetCharacterById(Local);
		if(!p)
			return best;
		if(!Source.m_WorldConfig.m_IsDDRace || Source.m_WorldConfig.m_OldLaser || p->Core()->m_DeepFrozen || p->Core()->m_LiveFrozen)
			return best;
		if(!Bounded(Source))
			return best;
		if(Frozen(p))
		{
			bool Pending = false;
			for(auto *e = Source.FindFirst(CGameWorld::ENTTYPE_LASER); e; e = e->TypeNext())
			{
				auto *l = static_cast<CLaser *>(e);
				Pending |= l->GetOwner() == Local && l->GetWeaponType() == WEAPON_LASER && l->GetHitClient() < 0;
			}
			if(!Pending)
				return best;
		}
		best.m_Baseline = Forecast(Source, Local, Input, Ticks, {}, false, 0, false, 0);
		if(!best.m_Baseline.m_Valid || best.m_Baseline.m_FirstFreeze < 0)
			return best;
		if(best.m_Baseline.m_SelfHit > 0 && !best.m_Baseline.m_FinalFrozen)
		{
			best.m_Found = true;
			best.m_HitTick = best.m_Baseline.m_SelfHit;
			best.m_Outcome = best.m_Baseline;
			return best;
		}
		int exit = ExitDirection(Source, p, best.m_Baseline.m_Path[std::clamp(best.m_Baseline.m_FirstFreeze, 0, Ticks)]);
		auto test = [&](vec2 aim, bool shoot, int delay, bool jump) {
			auto out = Forecast(Source, Local, Input, Ticks, aim, shoot, delay, jump, exit);
			int gain = best.m_Baseline.m_FrozenTicks - out.m_FrozenTicks;
			if(!out.m_Valid || out.m_SelfHit < 0 || out.m_FinalFrozen || gain < 2)
				return;
			if(!best.m_Found || gain > best.m_Gain || (gain == best.m_Gain && out.m_SelfHit < best.m_HitTick))
			{
				best.m_Found = true;
				best.m_Shoot = shoot;
				best.m_SwitchFirst = delay > 0;
				best.m_Aim = aim;
				best.m_Jump = jump;
				best.m_ExitDirection = exit;
				best.m_HitTick = out.m_SelfHit;
				best.m_Gain = gain;
				best.m_Outcome = out;
			}
		};
		// A previously fired return ray can still be used while frozen; no new shot is invented.
		if(best.m_Baseline.m_SelfHit > 0 && AllowJump)
		{
			test({}, false, 0, true);
			if(best.m_Found)
				return best;
		}
		if(Frozen(p))
		{
			if(AllowJump)
				test({}, false, 0, true);
			return best;
		}
		if(!p->GetWeaponGot(WEAPON_LASER) || p->GetWeaponAmmo(WEAPON_LASER) == 0 || p->GetReloadTimer() > 0)
			return best;
		int delay = p->GetActiveWeapon() == WEAPON_LASER ? 0 : 1;
		float reach = static_cast<float>(p->Core()->m_Tuning.m_LaserReach);
		if(!std::isfinite(reach) || reach <= 0 || reach > 4000)
			return best;
		int bounce = std::clamp(static_cast<int>(static_cast<float>(p->Core()->m_Tuning.m_LaserBounceDelay) * static_cast<float>(SERVER_TICK_SPEED) / 1000) + 1 + delay, 1, Ticks);
		vec2 origin = p->Core()->m_Pos, future = best.m_Baseline.m_Path[bounce];
		struct CAngle
		{
			float m_Error = std::numeric_limits<float>::max();
			vec2 m_Aim{}, m_Mirror{};
		};
		std::array<CAngle, Candidates> angles;
		for(int ray = 0; ray < Rays; ++ray)
		{
			float a = ray * 2 * pi / Rays;
			vec2 dir(std::cos(a), std::sin(a)), hit, tile;
			int kind = Source.Collision()->IntersectLineTeleWeapon(origin, origin + dir * reach, &tile, &hit);
			if(!kind)
				continue;
			vec2 pos = hit, reflected = dir * 4.0f;
			Source.Collision()->MovePoint(&pos, &reflected, 1.0f, nullptr);
			if(length(reflected) < 0.1f)
				continue;
			reflected = normalize(reflected);
			float remaining = reach - distance(origin, pos) - static_cast<float>(p->Core()->m_Tuning.m_LaserBounceCost);
			if(remaining < 16)
				continue;
			vec2 closest;
			if(!closest_point_on_line(pos, pos + reflected * remaining, future, closest))
				continue;
			vec2 mirror = future;
			if(dir.x * reflected.x < 0)
				mirror.x = 2 * hit.x - future.x;
			if(dir.y * reflected.y < 0)
				mirror.y = 2 * hit.y - future.y;
			float error = distance(closest, future);
			for(int slot = 0; slot < Candidates; ++slot)
				if(error < angles[slot].m_Error)
				{
					for(int shift = Candidates - 1; shift > slot; --shift)
						angles[shift] = angles[shift - 1];
					angles[slot] = {error, dir, mirror - origin};
					break;
				}
		}
		for(const auto &candidate : angles)
		{
			if(candidate.m_Error == std::numeric_limits<float>::max())
				continue;
			for(vec2 aim : {candidate.m_Aim, candidate.m_Mirror})
			{
				test(aim, true, delay, false);
				if(AllowJump)
					test(aim, true, delay, true);
			}
		}
		return best;
	}
}
