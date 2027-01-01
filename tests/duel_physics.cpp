#include <base/dbg.h>
#include <base/log.h>

#include <engine/map.h>
#include <engine/shared/config.h>

#include <game/client/components/duel_simulation.h>
#include <game/client/prediction/entities/character.h>
#include <game/client/prediction/gameworld.h>
#include <game/collision.h>
#include <game/layers.h>
#include <game/mapbugs.h>
#include <game/mapitems.h>

#include <cassert>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <vector>

// Only rendering, logging and persisted settings are absent in this headless
// harness. Movement, hook, collision, freeze and hammer use production code.
CConfig g_Config;
[[noreturn]] void dbg_assert_imp(const char *file, int line, const char *fmt, ...)
{
	std::fprintf(stderr, "%s:%d: ", file, line);
	va_list args;
	va_start(args, fmt);
	std::vfprintf(stderr, fmt, args);
	va_end(args);
	std::abort();
}
void log_log(LEVEL, const char *, const char *, ...) {}
class CFixtureMap : public IMap
{
public:
	static constexpr int W = 80, H = 40;
	std::vector<CTile> m_Tiles = std::vector<CTile>(W * H);
	CMapItemGroup m_Group{};
	CMapItemLayerTilemap m_Layer{};
	CFixtureMap()
	{
		m_Group.m_Version = 3;
		m_Group.m_NumLayers = 1;
		m_Layer.m_Layer.m_Type = LAYERTYPE_TILES;
		m_Layer.m_Version = 3;
		m_Layer.m_Width = W;
		m_Layer.m_Height = H;
		m_Layer.m_Flags = TILESLAYERFLAG_GAME;
		for(int y = 0; y < H; ++y)
			for(int x = 0; x < W; ++x)
			{
				auto &t = m_Tiles[y * W + x];
				if(x == 0 || x == W - 1 || y == 0 || y >= 30)
					t.m_Index = TILE_SOLID;
				if(x >= 30 && x < 36 && y >= 28 && y < 38)
					t.m_Index = TILE_FREEZE;
			}
	}
	int GetDataSize(int) const override { return static_cast<int>(m_Tiles.size() * sizeof(CTile)); }
	void *GetData(int) override { return m_Tiles.data(); }
	void *GetDataSwapped(int i) override { return GetData(i); }
	const char *GetDataString(int) override { return ""; }
	void UnloadData(int) override {}
	int NumData() const override { return 1; }
	int GetItemSize(int i) override { return i == 0 ? sizeof(m_Group) : sizeof(m_Layer); }
	void *GetItem(int i, int *type = nullptr, int *id = nullptr, CUuid *uuid = nullptr) override
	{
		(void)uuid;
		if(type)
			*type = i == 0 ? MAPITEMTYPE_GROUP : MAPITEMTYPE_LAYER;
		if(id)
			*id = 0;
		return i == 0 ? static_cast<void *>(&m_Group) : static_cast<void *>(&m_Layer);
	}
	void GetType(int type, int *start, int *num) override
	{
		*start = type == MAPITEMTYPE_LAYER ? 1 : 0;
		*num = (type == MAPITEMTYPE_GROUP || type == MAPITEMTYPE_LAYER) ? 1 : 0;
	}
	int FindItemIndex(int type, int) override { return type == MAPITEMTYPE_GROUP ? 0 : type == MAPITEMTYPE_LAYER ? 1 :
														       -1; }
	void *FindItem(int type, int id) override
	{
		int i = FindItemIndex(type, id);
		return i < 0 ? nullptr : GetItem(i);
	}
	int NumItems() const override { return 2; }
	bool Load(const char *, IStorage *, const char *, int) override { return false; }
	bool Load(IStorage *, const char *, int) override { return false; }
	void Unload() override {}
	bool IsLoaded() const override { return true; }
	IOHANDLE File() const override { return nullptr; }
	const char *FullName() const override { return "duel-fixture"; }
	const char *BaseName() const override { return "duel-fixture"; }
	const char *Path() const override { return "duel-fixture"; }
	SHA256_DIGEST Sha256() const override { return {}; }
	unsigned Crc() const override { return 0; }
	int Size() const override { return GetDataSize(0); }
};
struct CFixture
{
	CFixtureMap m_Map;
	CLayers m_Layers;
	CCollision m_Collision;
	CTuningParams m_Tuning[256];
	CMapBugs m_Bugs;
	CGameWorld m_World;
	CFixture(vec2 Hero, vec2 Foe, vec2 HeroVel = {}, vec2 FoeVel = {})
	{
		m_Layers.Init(&m_Map, false, false);
		m_Collision.Init(&m_Layers);
		m_World.m_WorldConfig = {};
		m_World.m_WorldConfig.m_IsDDRace = true;
		m_World.m_WorldConfig.m_PredictDDRace = true;
		m_World.m_WorldConfig.m_PredictTiles = true;
		m_World.m_WorldConfig.m_PredictWeapons = true;
		m_World.m_WorldConfig.m_PredictFreeze = 1;
		assert(!m_Collision.TestBox(Hero, vec2(CCharacterCore::PhysicalSize(), CCharacterCore::PhysicalSize())));
		assert(!m_Collision.TestBox(Foe, vec2(CCharacterCore::PhysicalSize(), CCharacterCore::PhysicalSize())));
		m_World.m_LocalClientId = 0;
		m_World.m_GameTick = 1000;
		m_World.Init(&m_Collision, m_Tuning, &m_Bugs);
		for(int id = 0; id < 2; ++id)
		{
			vec2 p = id ? Foe : Hero, v = id ? FoeVel : HeroVel;
			CNetObj_Character snap{};
			snap.m_Tick = 1000;
			snap.m_X = p.x;
			snap.m_Y = p.y;
			snap.m_VelX = v.x * 256;
			snap.m_VelY = v.y * 256;
			snap.m_Weapon = WEAPON_HAMMER;
			snap.m_AmmoCount = -1;
			snap.m_HookedPlayer = -1;
			snap.m_HookState = HOOK_IDLE;
			m_World.NetCharAdd(id, &snap, nullptr, 0, id == 0);
			auto *c = m_World.GetCharacterById(id);
			assert(c);
			c->m_IsLocal = id == 0;
			c->GiveWeapon(WEAPON_HAMMER);
			c->SetActiveWeapon(WEAPON_HAMMER);
			CNetObj_PlayerInput input{};
			input.m_TargetY = -1;
			c->SetInput(&input);
			c->OnDirectInput(&input);
			c->OnDirectInput(&input);
		}
	}
	void Attach()
	{
		auto *hero = m_World.GetCharacterById(0);
		auto core = hero->GetCore();
		core.m_HookState = HOOK_GRABBED;
		core.SetHookedPlayer(1);
		core.m_HookPos = m_World.GetCharacterById(1)->Core()->m_Pos;
		hero->SetCore(core);
	}
};
int main()
{
#define MACRO_CONFIG_INT(Name, ScriptName, Def, Min, Max, Flags, Desc) g_Config.m_##Name = Def;
#define MACRO_CONFIG_COL(Name, ScriptName, Def, Flags, Desc) g_Config.m_##Name = Def;
#define MACRO_CONFIG_STR(Name, ScriptName, Len, Def, Flags, Desc) std::snprintf(g_Config.m_##Name, Len, "%s", Def);
#include <engine/shared/config_variables.h>
#undef MACRO_CONFIG_INT
#undef MACRO_CONFIG_COL
#undef MACRO_CONFIG_STR

	std::array<int, Duel::MaxThreats> threats;
	threats.fill(-1);
	CFixture single(vec2(1220, 945), vec2(920, 945));
	CNetObj_PlayerInput one{};
	one.m_TargetX = -1000;
	one.m_Hook = 1;
	auto pull = Duel::Simulate(single.m_World, 0, 1, one, vec2(1220, 945), true, vec2(1008, 960), 32, {}, true, true, false, threats);
	assert(pull.m_SafeTicks == 32 && pull.m_EndsInsideFreeze && pull.m_ContainedTicks >= 4);
	auto missed = one;
	missed.m_TargetX = 1000;
	auto miss = Duel::Simulate(single.m_World, 0, 1, missed, vec2(1220, 945), true, vec2(1008, 960), 32, {}, true, true, false, threats);
	auto retry = Duel::Simulate(single.m_World, 0, 1, missed, vec2(1220, 945), true, vec2(1008, 960), 32, {0, 0, 2, 4, true}, true, true, false, threats);
	std::printf("miss_inside=%d rehook_inside=%d rehook_safe=%d\n", miss.m_EndsInsideFreeze, retry.m_EndsInsideFreeze, retry.m_SafeTicks);
	assert(!miss.m_EndsInsideFreeze && retry.m_SafeTicks == 32 && retry.m_EndsInsideFreeze && retry.m_ContainedTicks >= 4);
	CFixture launch(vec2(860, 945), vec2(916, 945), vec2(14, 0));
	CNetObj_PlayerInput hit{};
	hit.m_TargetX = 1000;
	hit.m_Direction = -1;
	hit.m_Fire = 1;
	auto hammer = Duel::Simulate(launch.m_World, 0, 1, hit, vec2(860, 945), true, vec2(1008, 960), 32, {}, true, true, false, threats);
	std::printf("hammer_inside=%d hammer_safe=%d hammer_held=%d\n", hammer.m_EndsInsideFreeze, hammer.m_SafeTicks, hammer.m_ContainedTicks);
	assert(hammer.m_SafeTicks == 32 && hammer.m_EndsInsideFreeze && hammer.m_ContainedTicks >= 4);
	int baseline = 0, refined = 0, total = 0, newWins = 0;
	for(int hx : {800, 870, 1220})
		for(int fv : {-8, 0, 8})
			for(int speed : {-20, -14, 0, 8, 14, 20})
				for(int dir : {-1, 0, 1})
					for(int jump : {0, 1})
						for(int attached : {0, 1})
						{
							CFixture f(vec2(hx, 945), vec2(920, 945), vec2(speed, 0), vec2(fv, 0));
							if(attached)
								f.Attach();
							CNetObj_PlayerInput input{};
							input.m_TargetX = hx < 920 ? 1000 : -1000;
							input.m_Direction = dir;
							input.m_Jump = jump;
							input.m_Hook = 1;
							Duel::COutcome baseBest, fineBest;
							Duel::CPattern bestPattern{};
							for(const auto pattern : Duel::Patterns)
							{
								auto out = Duel::Simulate(f.m_World, 0, 1, input, vec2(1210, 800), true, vec2(1008, 960), 32, pattern, true, true, false, threats);
								if(Duel::Better(out, baseBest))
									baseBest = out;
							}
							fineBest = baseBest;
							for(const auto timing : Duel::HookTimings)
							{
								auto out = Duel::Simulate(f.m_World, 0, 1, input, vec2(1210, 800), true, vec2(1008, 960), 32, timing, true, true, false, threats);
								if(Duel::Better(out, fineBest))
								{
									fineBest = out;
									bestPattern = timing;
								}
							}
							bool baseCapture = baseBest.m_SafeTicks == 32 && baseBest.m_EndsInsideFreeze && baseBest.m_ContainedTicks >= 4;
							bool fineCapture = fineBest.m_SafeTicks == 32 && fineBest.m_EndsInsideFreeze && fineBest.m_ContainedTicks >= 4;
							baseline += baseCapture;
							refined += fineCapture;
							++total;
							if(fineCapture && !baseCapture)
							{
								++newWins;
								if(newWins <= 4)
									std::printf("refined_capture hx=%d foe_vel=%d speed=%d direction=%d attached=%d release=%d rehook=%d held=%d\n", hx, fv, speed, dir, attached, bestPattern.m_ReleaseAfter, bestPattern.m_RehookAfter, fineBest.m_ContainedTicks);
							}
						}
	std::printf("controlled_scenes=%d baseline_captures=%d refined_captures=%d new_captures=%d\n", total, baseline, refined, newWins);
	std::fflush(stdout);
	assert(refined > baseline && baseline > 0);
	std::puts("physics_result=passed");
}
