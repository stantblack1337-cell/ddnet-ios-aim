#include <base/dbg.h>
#include <base/log.h>

#include <engine/map.h>
#include <engine/shared/config.h>

#include <game/client/components/companion.h>
#include <game/client/components/duel_agent.h>
#include <game/client/components/duel_simulation.h>
#include <game/client/components/flight_view.h>
#include <game/client/components/freeze_transit.h>
#include <game/client/components/laser_rescue.h>
#include <game/client/components/pair_flight.h>
#include <game/client/prediction/entities/character.h>
#include <game/client/prediction/entities/laser.h>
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

	// Cooperative plans are evaluated against the real hook, hammer and tile code.
	{
		Companion::CSettings settings;
		CNetObj_PlayerInput previous{};
		CFixture follow(vec2(700, 945), vec2(900, 945));
		auto plan = Companion::Find(follow.m_World, 0, 1, previous, settings);
		assert(plan.m_Valid && plan.m_Input.m_Direction == 1 && plan.m_OwnUnsafe == 0 && plan.m_LeaderUnsafe == 0);
		CFixture left(vec2(900, 945), vec2(700, 945));
		auto reverse = Companion::Find(left.m_World, 0, 1, previous, settings);
		assert(reverse.m_Valid && reverse.m_Input.m_Direction == -1);
		settings.m_TargetMode = true;
		settings.m_Goal = vec2(550, 945);
		auto marked = Companion::Find(follow.m_World, 0, 1, previous, settings);
		assert(marked.m_Valid && marked.m_Input.m_Direction == -1);
		CNetObj_PlayerInput travel{};
		for(int tick = 0; tick < 100; ++tick)
		{
			if(tick % 3 == 0)
			{
				auto next = Companion::Find(follow.m_World, 0, 1, travel, settings);
				assert(next.m_Valid && next.m_OwnUnsafe == 0);
				travel = next.m_Input;
			}
			auto *moving = follow.m_World.GetCharacterById(0);
			moving->OnPredictedInput(&travel);
			moving->OnDirectInput(&travel);
			++follow.m_World.m_GameTick;
			follow.m_World.Tick();
		}
		const float remaining = distance(follow.m_World.GetCharacterById(0)->Core()->m_Pos, settings.m_Goal);
		std::printf("companion_target_distance=%.2f\n", remaining);
		assert(remaining < 32 && length(follow.m_World.GetCharacterById(0)->Core()->m_Vel) < 2);
		settings.m_TargetMode = false;
		CFixture rescue(vec2(800, 945), vec2(850, 945));
		auto *leader = rescue.m_World.GetCharacterById(1);
		leader->m_FreezeTime = 100;
		auto saved = Companion::Find(rescue.m_World, 0, 1, previous, settings);
		assert(saved.m_Valid && (saved.m_Input.m_Fire & 1) && saved.m_LeaderUnsafe < settings.m_Ticks);
		assert(leader->m_FreezeTime == 100 && leader->Core()->m_Pos == vec2(850, 945));
		settings.m_Hammer = false;
		auto noHammer = Companion::Find(rescue.m_World, 0, 1, previous, settings);
		assert(noHammer.m_Valid && !(noHammer.m_Input.m_Fire & 1) && noHammer.m_LeaderUnsafe == settings.m_Ticks);
		assert(!Companion::Find(rescue.m_World, 0, 0, previous, settings).m_Valid);
		assert(!Companion::Find(rescue.m_World, 0, 12, previous, settings).m_Valid);
		rescue.m_World.GetCharacterById(0)->m_FreezeTime = 100;
		assert(!Companion::Find(rescue.m_World, 0, 1, previous, settings).m_Valid);
		std::printf("companion_follow=passed companion_rescue_ticks=%d companion_no_hammer_ticks=%d\n", saved.m_LeaderUnsafe, noHammer.m_LeaderUnsafe);
		std::puts("companion_physics=passed");
	}
	{
		CFixture flight(vec2(700, 945), vec2(735, 945));
		Companion::CSettings settings;
		settings.m_Ticks = 16;
		std::array<CNetObj_PlayerInput, 2> inputs{};
		const vec2 goal(800, 600);
		PairFlight::CPlan flightPlan;
		for(int tick = 0; tick < 150; ++tick)
		{
			if(tick % 2 == 0)
			{
				auto plan = PairFlight::Find(flight.m_World, {0, 1}, inputs, goal, settings);
				flightPlan = plan;
				assert(plan.m_Valid);
				inputs = plan.m_Inputs;
			}
			inputs = flightPlan.m_Inputs;
			for(int n = 0; n < 2; ++n)
			{
				auto *p = flight.m_World.GetCharacterById(n);
				p->OnPredictedInput(&inputs[n]);
				p->OnDirectInput(&inputs[n]);
			}
			++flight.m_World.m_GameTick;
			flight.m_World.Tick();
		}
		auto a = flight.m_World.GetCharacterById(0)->Core()->m_Pos, b = flight.m_World.GetCharacterById(1)->Core()->m_Pos;
		std::printf("pair_flight a=(%.1f,%.1f) b=(%.1f,%.1f) separation=%.1f\n", a.x, a.y, b.x, b.y, distance(a, b));
		std::fflush(stdout);
		assert(a.y < 750 && b.y < 750 && distance(a, b) < 100);
		assert(distance((a + b) * 0.5f, goal) < 40);
		const vec2 second(600, 700);
		for(int tick = 0; tick < 180; ++tick)
		{
			if(tick % 2 == 0)
			{
				auto plan = PairFlight::Find(flight.m_World, {0, 1}, inputs, second, settings);
				flightPlan = plan;
				assert(plan.m_Valid && plan.m_Unsafe == 0);
				inputs = plan.m_Inputs;
			}
			inputs = flightPlan.m_Inputs;
			for(int n = 0; n < 2; ++n)
			{
				auto *p = flight.m_World.GetCharacterById(n);
				p->OnPredictedInput(&inputs[n]);
				p->OnDirectInput(&inputs[n]);
			}
			++flight.m_World.m_GameTick;
			flight.m_World.Tick();
		}
		a = flight.m_World.GetCharacterById(0)->Core()->m_Pos;
		b = flight.m_World.GetCharacterById(1)->Core()->m_Pos;
		std::printf("pair_retarget center=(%.1f,%.1f) separation=%.1f\n", (a.x + b.x) * 0.5f, (a.y + b.y) * 0.5f, distance(a, b));
		std::fflush(stdout);
		assert(distance((a + b) * 0.5f, second) < 50 && distance(a, b) < 100);
		assert(!PairFlight::Find(flight.m_World, {0, 0}, inputs, second, settings).m_Valid);
		assert(!PairFlight::Find(flight.m_World, {0, 18}, inputs, second, settings).m_Valid);
		PairFlight::CView view;
		const vec2 normal(100, 100);
		assert(view.Update(true, normal, 0.016f) == normal);
		view.Pan(vec2(300, -80), 1000, 1000);
		for(int n = 0; n < 60; ++n)
			view.Update(true, vec2(900, 900), 1.0f / 60);
		assert(distance(view.Center(), vec2(400, 20)) < 0.1f);
		assert(view.Update(false, vec2(700, 945), 0.016f) == vec2(700, 945) && !view.Active());
		assert(view.Update(true, normal, 0.016f) == normal);
		std::puts("flight_camera_state=passed");
		settings.m_Ticks = 16;
		settings.m_Hover = true;
		CFixture hovering(vec2(820, 800), vec2(855, 800));
		for(int x = 24; x < 30; ++x)
		{
			hovering.m_Map.m_Tiles[28 * CFixtureMap::W + x].m_Index = TILE_FREEZE;
			hovering.m_Map.m_Tiles[21 * CFixtureMap::W + x].m_Index = TILE_SOLID;
		}
		inputs = {};
		float lowest = 0, widest = 0;
		int frozen = 0;
		for(int tick = 0; tick < 1000; ++tick)
		{
			if(tick % PairFlight::CommitTicks == 0)
			{
				auto plan = PairFlight::Find(hovering.m_World, {0, 1}, inputs, vec2(850, 800), settings);
				flightPlan = plan;
				assert(plan.m_Valid);
				inputs = plan.m_Inputs;
			}
			inputs = flightPlan.m_Sequence[tick % PairFlight::CommitTicks];
			for(int n = 0; n < 2; ++n)
			{
				auto *p = hovering.m_World.GetCharacterById(n);
				p->OnPredictedInput(&inputs[n]);
				p->OnDirectInput(&inputs[n]);
			}
			widest = std::max(widest, distance(hovering.m_World.GetCharacterById(0)->Core()->m_Pos, hovering.m_World.GetCharacterById(1)->Core()->m_Pos));
			++hovering.m_World.m_GameTick;
			hovering.m_World.Tick();
			for(int n = 0; n < 2; ++n)
			{
				auto *p = hovering.m_World.GetCharacterById(n);
				lowest = std::max(lowest, p->Core()->m_Pos.y);
				frozen += p->m_FreezeTime > 0;
			}
		}
		auto ha = hovering.m_World.GetCharacterById(0)->Core()->m_Pos, hb = hovering.m_World.GetCharacterById(1)->Core()->m_Pos;
		std::printf("hover_end %.1f %.1f %.1f %.1f\n", ha.x, ha.y, hb.x, hb.y);
		std::printf("pair_hover lowest=%.1f freeze_top=896 frozen_ticks=%d max_separation=%.1f\n", lowest, frozen, widest);
		std::fflush(stdout);
		assert(lowest < 870 && frozen == 0 && widest < 200);
		CFixture rescuePair(vec2(800, 800), vec2(835, 800));
		rescuePair.m_World.GetCharacterById(0)->m_FreezeTime = 100;
		inputs = {};
		auto rescuePlan = PairFlight::Find(rescuePair.m_World, {0, 1}, inputs, vec2(900, 700), settings);
		assert(rescuePlan.m_Valid && (rescuePlan.m_Inputs[1].m_Fire & 1));
		for(int n = 0; n < 2; ++n)
		{
			auto *p = rescuePair.m_World.GetCharacterById(n);
			p->OnPredictedInput(&rescuePlan.m_Inputs[n]);
			p->OnDirectInput(&rescuePlan.m_Inputs[n]);
		}
		assert(!rescuePair.m_World.GetCharacterById(0)->m_FreezeTime);
		rescuePair.m_World.GetCharacterById(0)->m_FreezeTime = 100;
		rescuePair.m_World.GetCharacterById(1)->m_FreezeTime = 100;
		auto locked = PairFlight::Find(rescuePair.m_World, {0, 1}, {}, vec2(900, 700), settings);
		assert(locked.m_Valid && !(locked.m_Inputs[0].m_Fire & 1) && !(locked.m_Inputs[1].m_Fire & 1));
		std::puts("pair_hover_rescue=passed");
		CFixture band(vec2(800, 480), vec2(835, 480));
		for(int y = 18; y < 23; ++y)
			for(int x = 24; x < 40; ++x)
				band.m_Map.m_Tiles[y * CFixtureMap::W + x].m_Index = TILE_FREEZE;
		for(int x = 24; x < 40; ++x)
			band.m_Map.m_Tiles[23 * CFixtureMap::W + x].m_Index = TILE_UNFREEZE;
		auto passive = FreezeTransit::Find(band.m_World, {0, 1}, {}, vec2(820, 880), false, false, false);
		assert(passive.m_Valid);
		for(int k = 0; k < passive.m_Count; ++k)
			for(const auto &in : passive.m_Inputs[k])
				assert(!in.m_Jump && !in.m_Hook && !(in.m_Fire & 1));
		auto crossing = FreezeTransit::Find(band.m_World, {0, 1}, {}, vec2(820, 880), true, true);
		std::printf("five_vertical_freeze valid=%d ticks=%d frozen=%d\n", crossing.m_Valid, crossing.m_Count, crossing.m_FrozenTicks);
		std::fflush(stdout);
		assert(crossing.m_Valid && crossing.m_Count < 100);
		for(int t = 0; t < crossing.m_Count; ++t)
		{
			for(int n = 0; n < 2; ++n)
			{
				auto *p = band.m_World.GetCharacterById(n);
				p->OnPredictedInput(&crossing.m_Inputs[t][n]);
				p->OnDirectInput(&crossing.m_Inputs[t][n]);
			}
			++band.m_World.m_GameTick;
			band.m_World.Tick();
		}
		assert(!band.m_World.GetCharacterById(0)->m_FreezeTime && !band.m_World.GetCharacterById(1)->m_FreezeTime);
		assert(band.m_World.GetCharacterById(0)->Core()->m_Pos.y > 749 && band.m_World.GetCharacterById(1)->Core()->m_Pos.y > 749);
		CFixture ascent(vec2(820, 900), vec2(820, 865));
		for(int y = 18; y < 23; ++y)
			for(int x = 24; x < 40; ++x)
				ascent.m_Map.m_Tiles[y * CFixtureMap::W + x].m_Index = TILE_FREEZE;
		for(int x = 24; x < 40; ++x)
			ascent.m_Map.m_Tiles[17 * CFixtureMap::W + x].m_Index = TILE_UNFREEZE;
		auto launch = FreezeTransit::Find(ascent.m_World, {0, 1}, {}, vec2(820, 450), true, true);
		std::printf("five_vertical_up valid=%d ticks=%d\n", launch.m_Valid, launch.m_Count);
		std::fflush(stdout);
		assert(launch.m_Valid && launch.m_Count < 100);
		assert(!FreezeTransit::Find(ascent.m_World, {0, 1}, {}, vec2(820, 450), false, false).m_Valid);
		for(int t = 0; t < launch.m_Count; ++t)
		{
			for(int n = 0; n < 2; ++n)
			{
				auto *p = ascent.m_World.GetCharacterById(n);
				p->OnPredictedInput(&launch.m_Inputs[t][n]);
				p->OnDirectInput(&launch.m_Inputs[t][n]);
			}
			++ascent.m_World.m_GameTick;
			ascent.m_World.Tick();
		}
		assert(!ascent.m_World.GetCharacterById(0)->m_FreezeTime && !ascent.m_World.GetCharacterById(1)->m_FreezeTime);
		std::array<CNetObj_PlayerInput, 2> resumeInputs = launch.m_Inputs[launch.m_Count - 1];
		settings.m_Hover = false;
		for(int k = 0; k < 100; ++k)
		{
			if(k % 2 == 0)
			{
				auto plan = PairFlight::Find(ascent.m_World, {0, 1}, resumeInputs, vec2(820, 450), settings);
				assert(plan.m_Valid);
				resumeInputs = plan.m_Inputs;
			}
			for(int n = 0; n < 2; ++n)
			{
				auto *p = ascent.m_World.GetCharacterById(n);
				p->OnPredictedInput(&resumeInputs[n]);
				p->OnDirectInput(&resumeInputs[n]);
			}
			++ascent.m_World.m_GameTick;
			ascent.m_World.Tick();
		}
		assert(!ascent.m_World.GetCharacterById(0)->m_FreezeTime && !ascent.m_World.GetCharacterById(1)->m_FreezeTime);
		assert((ascent.m_World.GetCharacterById(0)->Core()->m_Pos.y + ascent.m_World.GetCharacterById(1)->Core()->m_Pos.y) * 0.5f < 520);
		CFixture trapped(vec2(820, 900), vec2(820, 865));
		for(int y = 18; y < 23; ++y)
			for(int x = 24; x < 40; ++x)
				trapped.m_Map.m_Tiles[y * CFixtureMap::W + x].m_Index = TILE_FREEZE;
		assert(!FreezeTransit::Find(trapped.m_World, {0, 1}, {}, vec2(820, 450), true, true).m_Valid);
		CFixture deadly(vec2(800, 480), vec2(835, 480));
		for(int y = 18; y < 23; ++y)
			for(int x = 24; x < 40; ++x)
				deadly.m_Map.m_Tiles[y * CFixtureMap::W + x].m_Index = TILE_FREEZE;
		for(int x = 24; x < 40; ++x)
			deadly.m_Map.m_Tiles[23 * CFixtureMap::W + x].m_Index = TILE_DEATH;
		assert(!FreezeTransit::Find(deadly.m_World, {0, 1}, {}, vec2(820, 880), true, true).m_Valid);
		CFixture corridor(vec2(500, 700), vec2(535, 700));
		CFixture fastDeath(vec2(800, 480), vec2(835, 480), vec2(0, 180), vec2(0, 180));
		for(int y = 18; y < 23; ++y)
			for(int x = 24; x < 40; ++x)
				fastDeath.m_Map.m_Tiles[y * CFixtureMap::W + x].m_Index = TILE_FREEZE;
		for(int x = 24; x < 40; ++x)
		{
			fastDeath.m_Map.m_Tiles[19 * CFixtureMap::W + x].m_Index = TILE_DEATH;
			fastDeath.m_Map.m_Tiles[23 * CFixtureMap::W + x].m_Index = TILE_UNFREEZE;
		}
		assert(!FreezeTransit::Find(fastDeath.m_World, {0, 1}, {}, vec2(820, 880), false, false, false).m_Valid);
		Duel::CArena routeMap;
		routeMap.Begin(CFixtureMap::W, CFixtureMap::H);
		while(!routeMap.Ready())
			routeMap.Update([&](int i, vec2 q) {
				if(corridor.m_Collision.CheckPoint(q))
					return static_cast<unsigned char>(Duel::CArena::SOLID);
				if(Duel::Hazard(corridor.m_World, i, 0))
					return static_cast<unsigned char>(Duel::CArena::FREEZE);
				return static_cast<unsigned char>(Duel::CArena::SAFE);
			});

		Duel::CArena::CRoute route;
		for(int x = 17; x < 25; ++x)
			route.m_Points.push_back(vec2(x * 32, 700));
		const vec2 far = PairFlight::Waypoint(corridor.m_World, routeMap, route, {0, 1}, vec2(800, 700));
		assert(far.x >= 740);
		std::puts("fast_pair_route=passed");
		std::puts("freeze_transit_physics=passed");
		std::puts("pair_flight_physics=passed");
	}
	std::array<int, Duel::MaxThreats> threats;
	threats.fill(-1);

	{
		CFixture arena(vec2(700, 945), vec2(840, 945));
		CNetObj_PlayerInput jump{};
		jump.m_TargetX = 1000;
		jump.m_Jump = 1;
		const auto Single = Duel::Simulate(arena.m_World, 0, 1, jump, {780, 945}, false, {}, 24, {}, false, false, false, threats);
		Duel::CPattern DoublePattern{};
		DoublePattern.m_JumpAfter = 7;
		const auto Double = Duel::Simulate(arena.m_World, 0, 1, jump, {780, 945}, false, {}, 24, DoublePattern, false, false, false, threats);
		std::printf("combat_jump single_y=%.1f double_y=%.1f safe=%d/%d\n", Single.m_LocalPosition.y, Double.m_LocalPosition.y, Single.m_SafeTicks, Double.m_SafeTicks);
		assert(Single.m_SafeTicks == 24 && Double.m_SafeTicks == 24 && Double.m_LocalPosition.y < Single.m_LocalPosition.y - 20);
		for(int X = 16; X <= 28; ++X)
			arena.m_Map.m_Tiles[20 * CFixtureMap::W + X].m_Index = TILE_SOLID;
		CNetObj_PlayerInput wall{};
		wall.m_TargetY = -1000;
		wall.m_Hook = 1;
		const auto Lift = Duel::Simulate(arena.m_World, 0, 1, wall, {700, 800}, false, {}, 24, {}, false, false, false, threats);
		std::printf("combat_wall y=%.1f safe=%d\n", Lift.m_LocalPosition.y, Lift.m_SafeTicks);
		assert(Lift.m_SafeTicks == 24 && Lift.m_LocalPosition.y < 900);
		// The actual bounded production action set must find movement on either side.
		for(int Direction : {-1, 1})
		{
			const auto Actions = Duel::CombatActions(true, true, true, false, true);
			Duel::COutcome Best;
			Duel::CAction Chosen;
			const vec2 Goal(700 + Direction * 100, 820);
			for(int I = 0; I < Actions.m_Count; ++I)
			{
				const auto &A = Actions.m_Actions[I];
				auto Input = wall;
				Input.m_Direction = A.m_Direction;
				Input.m_Jump = A.m_Jump;
				Input.m_Hook = A.m_Hook;
				if(!A.m_Wall)
				{
					Input.m_TargetX = 1000;
					Input.m_TargetY = 0;
				}
				auto Out = Duel::Simulate(arena.m_World, 0, 1, Input, Goal, false, {}, 24, A.m_Pattern, false, true, false, threats);
				if(Duel::Better(Out, Best))
				{
					Best = Out;
					Chosen = A;
				}
			}
			std::printf("combat_plan requested=%d actual=%d x=%.1f y=%.1f safe=%d\n", Direction, Chosen.m_Direction, Best.m_LocalPosition.x, Best.m_LocalPosition.y, Best.m_SafeTicks);
			assert(Best.m_SafeTicks == 24 && (Best.m_LocalPosition.x - 700) * Direction > 24);
		}

		for(int X = 16; X <= 28; ++X)
			arena.m_Map.m_Tiles[24 * CFixtureMap::W + X].m_Index = TILE_FREEZE;
		const auto UnsafeLift = Duel::Simulate(arena.m_World, 0, 1, wall, {700, 800}, false, {}, 24, {}, false, false, false, threats);
		auto WaitInput = wall;
		WaitInput.m_Hook = 0;
		const auto Ground = Duel::Simulate(arena.m_World, 0, 1, WaitInput, {700, 800}, false, {}, 24, {}, false, false, false, threats);
		assert(UnsafeLift.m_SafeTicks < 24 && Ground.m_SafeTicks == 24 && Duel::Better(Ground, UnsafeLift));
		assert(arena.m_World.GetCharacterById(0)->Core()->m_Pos == vec2(700, 945));
		std::puts("combat_mobility_physics=passed");
	}

	{
		CFixture Solo({600, 945}, {820, 480});
		for(int Y = 18; Y < 23; ++Y)
			for(int X = 24; X < 40; ++X)
				Solo.m_Map.m_Tiles[Y * CFixtureMap::W + X].m_Index = TILE_FREEZE;
		for(int X = 24; X < 40; ++X)
			Solo.m_Map.m_Tiles[23 * CFixtureMap::W + X].m_Index = TILE_UNFREEZE;
		const vec2 MainStart = Solo.m_World.GetCharacterById(0)->Core()->m_Pos;
		auto Plan = FreezeTransit::FindSolo(Solo.m_World, 1, {}, vec2(820, 880), true);
		std::printf("solo_dummy_freeze valid=%d ticks=%d\n", Plan.m_Valid, Plan.m_Count);
		assert(Plan.m_Valid && Plan.m_Count > 0 && Plan.m_Count < 100);
		assert(Solo.m_World.GetCharacterById(0)->Core()->m_Pos == MainStart);
		for(int K = 0; K < Plan.m_Count; ++K)
		{
			auto *P = Solo.m_World.GetCharacterById(1);
			assert(distance(P->Core()->m_Pos, Plan.m_Positions[K]) < 1);
			P->OnDirectInput(&Plan.m_Inputs[K]);
			P->OnPredictedInput(&Plan.m_Inputs[K]);
			++Solo.m_World.m_GameTick;
			Solo.m_World.Tick();
		}
		assert(Solo.m_World.GetCharacterById(1)->Core()->m_Pos.y > 749 && Solo.m_World.GetCharacterById(1)->m_FreezeTime == 0);
		assert(!Solo.m_World.GetCharacterById(0)->m_FreezeTime);
		CFixture FatalBand({600, 945}, {820, 480});
		for(int Y = 18; Y < 23; ++Y)
			for(int X = 24; X < 40; ++X)
				FatalBand.m_Map.m_Tiles[Y * CFixtureMap::W + X].m_Index = TILE_DEATH;
		assert(!FreezeTransit::FindSolo(FatalBand.m_World, 1, {}, vec2(820, 880), true).m_Valid);
		CFixture LockedBand({600, 945}, {820, 480});
		for(int Y = 18; Y < 30; ++Y)
			for(int X = 24; X < 40; ++X)
				LockedBand.m_Map.m_Tiles[Y * CFixtureMap::W + X].m_Index = TILE_FREEZE;
		assert(!FreezeTransit::FindSolo(LockedBand.m_World, 1, {}, vec2(820, 945), false).m_Valid);
		assert(!FreezeTransit::FindSolo(Solo.m_World, -1, {}, vec2(820, 880), true).m_Valid);
		std::puts("dummy_duel_physics=passed");
	}

 {
  CFixture Targets({700,945},{740,945});
  for(int Id : {2,3})
  {
   CNetObj_Character Snapshot{};Snapshot.m_Tick=1000;Snapshot.m_X=Id==2 ? 1100 : 900;Snapshot.m_Y=945;
   Snapshot.m_HookedPlayer=-1;Snapshot.m_HookState=HOOK_IDLE;Snapshot.m_Weapon=WEAPON_HAMMER;Snapshot.m_AmmoCount=-1;
   Targets.m_World.NetCharAdd(Id,&Snapshot,nullptr,0,false);
  }
  assert(Duel::NearestOpponent(Targets.m_World,1,0,4000)==3);
  assert(Duel::NearestOpponent(Targets.m_World,0,1,4000)==3);
  assert(Duel::NearestOpponent(Targets.m_World,1,0,100)==-1);
  Targets.m_World.GetCharacterById(3)->m_FreezeTime=100;
  assert(Duel::NearestOpponent(Targets.m_World,1,0,4000)==3);
 }

 {
	 CFixture SoloMain({820, 480}, {600, 945});
	 for(int Y = 18; Y < 23; ++Y)
		 for(int X = 24; X < 40; ++X)
			 SoloMain.m_Map.m_Tiles[Y * CFixtureMap::W + X].m_Index = TILE_FREEZE;
	 for(int X = 24; X < 40; ++X)
		 SoloMain.m_Map.m_Tiles[23 * CFixtureMap::W + X].m_Index = TILE_UNFREEZE;
	 const auto Crossing = FreezeTransit::FindSolo(SoloMain.m_World, 0, {}, vec2(820, 880), true);
	 assert(Crossing.m_Valid && Crossing.m_Count < 100);
	 std::puts("active_pvp_transit=passed");
 }
 {
	 CFixture Arena({700, 945}, {500, 945});
	 Duel::CArena Map;
	 Map.Begin(CFixtureMap::W, CFixtureMap::H);
	 while(!Map.Ready())
		 Map.Update([&](int Id, vec2 P) {
			 if(Arena.m_Collision.CheckPoint(P))
				 return static_cast<unsigned char>(Duel::CArena::SOLID | Duel::CArena::HOOKABLE);
			 if(Duel::Hazard(Arena.m_World, Id, 0))
				 return static_cast<unsigned char>(Duel::CArena::FREEZE);
			 return static_cast<unsigned char>(Duel::CArena::SAFE | (Arena.m_Collision.IsOnGround(P, 28) ? Duel::CArena::SUPPORTED : 0));
		 });
	 Duel::CAgent Agent;
	 Duel::CAgentSettings Settings;
	 const std::array<int, 6> Owned{0, 1, -1, -1, -1, -1};
	 float Travel = 0;
	 for(int Tick = 0; Tick < 70; ++Tick)
	 {
		 const auto Input = Agent.Think(Arena.m_World, 0, Owned, Map, Settings);
		 assert(Agent.Target() == -1 && !(Input.m_Fire & 1));
		 auto *P = Arena.m_World.GetCharacterById(0);
		 P->OnDirectInput(&Input);
		 P->OnPredictedInput(&Input);
		 ++Arena.m_World.m_GameTick;
		 Arena.m_World.Tick();
		 P = Arena.m_World.GetCharacterById(0);
		 assert(P && !P->m_FreezeTime);
		 Travel = std::max(Travel, distance(P->Core()->m_Pos, vec2(700, 945)));
	 }
	 std::printf("patrol_agent travel=%.1f\n", Travel);
	 std::fflush(stdout);
	 assert(Travel > 64);
	 std::puts("patrol_physics=passed");
	 CFixture Group({600, 945}, {640, 945});
	 for(int Id = 2; Id <= 6; ++Id)
	 {
		 CNetObj_Character Snapshot{};
		 Snapshot.m_Tick = 1000;
		 Snapshot.m_X = Id == 6 ? 900 : 660 + Id * 40;
		 Snapshot.m_Y = 945;
		 Snapshot.m_HookedPlayer = -1;
		 Snapshot.m_HookState = HOOK_IDLE;
		 Snapshot.m_Weapon = WEAPON_HAMMER;
		 Snapshot.m_AmmoCount = -1;
		 Group.m_World.NetCharAdd(Id, &Snapshot, nullptr, 0, false);
		 auto *P = Group.m_World.GetCharacterById(Id);
		 P->GiveWeapon(WEAPON_HAMMER);
		 P->SetActiveWeapon(WEAPON_HAMMER);
	 }
	 std::array<Duel::CAgent, 4> Agents;
	 const std::array<int, 6> AllOwned{0, 1, 2, 3, 4, 5};
	 Settings.m_Jump = false;
	 Settings.m_Hook = false;
	 Settings.m_Transit = false;
	 for(int Index = 0; Index < 4; ++Index)
	 {
		 Agents[Index].Think(Group.m_World, Index + 2, AllOwned, Map, Settings);
		 assert(Agents[Index].Target() == 6);
	 }
	 std::puts("fleet_agents_physics=passed");
 }
	CFixture single(vec2(1220, 945), vec2(920, 945));
	CNetObj_PlayerInput one{};
	one.m_TargetX = -1000;
	one.m_Hook = 1;
	auto pull = Duel::Simulate(single.m_World, 0, 1, one, vec2(1220, 945), true, vec2(1008, 960), 32, {}, true, true, false, threats);
	assert(pull.m_HookedEnemy);
	assert(Duel::NearestOpponent(single.m_World, 0, -1, 800) == 1);
	assert(Duel::NearestOpponent(single.m_World, 0, 1, 800) == -1);
	assert(Duel::NearestOpponent(single.m_World, 1, -1, 800) == 0);
	assert(Duel::NearestOpponent(single.m_World, -1, -1, 800) == -1);
	assert(pull.m_ControlledEnemy && Duel::TechniqueAccepted(pull, true));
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
	assert(hammer.m_ControlledEnemy && Duel::TechniqueAccepted(hammer, true));
	CFixture Combo({860, 945}, {916, 945}, {14, 0});
	Combo.Attach();
	auto HookHit = hit;
	HookHit.m_Hook = 1;
	bool ComboFound = false;
	for(const auto Timing : Duel::HookTimings)
	{
		const auto Combination = Duel::Simulate(Combo.m_World, 0, 1, HookHit, {860, 945}, true, {1008, 960}, 32, Timing, true, true, false, threats);
		std::printf("combo release=%d safe=%d hook=%d hammer=%d inside=%d\n", Timing.m_ReleaseAfter, Combination.m_SafeTicks, Combination.m_HookedEnemy, Combination.m_HammeredEnemy, Combination.m_EndsInsideFreeze);
		ComboFound |= Combination.m_SafeTicks == 32 && Combination.m_HookedEnemy && Combination.m_HammeredEnemy && Combination.m_EndsInsideFreeze;
	}
	std::fflush(stdout);
	assert(ComboFound);
	std::puts("hook_hammer_capture=passed");
	CFixture rescue(vec2(930, 850), vec2(1500, 945), vec2(12, 0));
	for(int y = 1; y < CFixtureMap::H; ++y)
		for(int x = 1; x < CFixtureMap::W - 1; ++x)
			rescue.m_Map.m_Tiles[y * CFixtureMap::W + x].m_Index = y >= 30 ? TILE_SOLID : TILE_AIR;
	for(int y = 20; y < 30; ++y)
		rescue.m_Map.m_Tiles[y * CFixtureMap::W + 30].m_Index = TILE_FREEZE;
	for(int y = 20; y < 30; ++y)
		rescue.m_Map.m_Tiles[y * CFixtureMap::W + 26].m_Index = TILE_SOLID;
	auto *r = rescue.m_World.GetCharacterById(0);
	r->GiveWeapon(WEAPON_LASER);
	r->SetActiveWeapon(WEAPON_LASER);
	CNetObj_PlayerInput travel{};
	travel.m_TargetX = 1000;
	travel.m_Direction = 1;
	auto rescuePlan = LaserRescue::Find(rescue.m_World, 0, travel, 30, true);
	std::printf("laser_found=%d jump=%d baseline_frozen=%d candidate_frozen=%d hit=%d final=%d aim=(%.2f,%.2f)\n", rescuePlan.m_Found, rescuePlan.m_Jump, rescuePlan.m_Baseline.m_FrozenTicks, rescuePlan.m_Outcome.m_FrozenTicks, rescuePlan.m_HitTick, rescuePlan.m_Outcome.m_FinalFrozen, rescuePlan.m_Aim.x, rescuePlan.m_Aim.y);
	std::fflush(stdout);
	assert(rescuePlan.m_Found);
	assert(rescuePlan.m_Shoot && rescuePlan.m_HitTick > 0 && !rescuePlan.m_Outcome.m_FinalFrozen && rescuePlan.m_Gain >= 2);
	r->SetActiveWeapon(WEAPON_HAMMER);
	auto equipPlan = LaserRescue::Find(rescue.m_World, 0, travel, 30, true);
	assert(equipPlan.m_Found && equipPlan.m_SwitchFirst);
	r->SetActiveWeapon(WEAPON_LASER);
	auto rifleCore = r->GetCore();
	rifleCore.m_LaserHitDisabled = true;
	r->SetCore(rifleCore);
	assert(LaserRescue::Find(rescue.m_World, 0, travel, 30, true).m_Found);
	rifleCore.m_LaserHitDisabled = false;
	r->SetCore(rifleCore);
	rescue.m_World.m_WorldConfig.m_OldLaser = true;
	assert(!LaserRescue::Find(rescue.m_World, 0, travel, 30, true).m_Found);
	rescue.m_World.m_WorldConfig.m_OldLaser = false;
	r->SetWeaponAmmo(WEAPON_LASER, 0);
	assert(!LaserRescue::Find(rescue.m_World, 0, travel, 30, true).m_Found);
	r->SetWeaponAmmo(WEAPON_LASER, -1);
	r->SetWeaponGot(WEAPON_LASER, false);
	assert(!LaserRescue::Find(rescue.m_World, 0, travel, 30, true).m_Found);
	r->SetWeaponGot(WEAPON_LASER, true);
	r->Freeze(3);
	assert(!LaserRescue::Find(rescue.m_World, 0, travel, 30, true).m_Found);
	r->Unfreeze();
	for(auto &tile : rescue.m_Map.m_Tiles)
		if(tile.m_Index == TILE_SOLID || tile.m_Index == TILE_NOHOOK)
			tile.m_Index = TILE_AIR;
	assert(!LaserRescue::Find(rescue.m_World, 0, travel, 30, true).m_Found);
	CFixture crowd(vec2(860, 945), vec2(916, 945), vec2(14, 0));
	CNetObj_Character third{};
	third.m_Tick = 1000;
	third.m_X = 1040;
	third.m_Y = 850;
	third.m_VelX = 14 * 256;
	third.m_Weapon = WEAPON_HAMMER;
	third.m_AmmoCount = -1;
	third.m_HookedPlayer = -1;
	third.m_HookState = HOOK_IDLE;
	crowd.m_World.NetCharAdd(2, &third, nullptr, 0, false);
	auto *other = crowd.m_World.GetCharacterById(2);
	assert(other);
	auto otherCore = other->GetCore();
	otherCore.m_HookHitDisabled = true;
	other->SetCore(otherCore);
	std::array<int, Duel::MaxThreats> group{2, -1, -1, -1};
	auto crowdResult = Duel::Simulate(crowd.m_World, 0, 1, hit, vec2(860, 945), true, vec2(1008, 960), 32, {}, true, true, false, group);
	std::printf("crowd_captures=%d crowd_safe=%d\n", crowdResult.m_OtherCaptures, crowdResult.m_SafeTicks);
	assert(crowdResult.m_SafeTicks == 32 && crowdResult.m_OtherCaptures >= 1);
	CFixture pending(vec2(930, 850), vec2(1500, 945), vec2(12, 0));
	for(int y = 1; y < CFixtureMap::H; ++y)
		for(int x = 1; x < CFixtureMap::W - 1; ++x)
			pending.m_Map.m_Tiles[y * CFixtureMap::W + x].m_Index = y >= 30 ? TILE_SOLID : TILE_AIR;
	for(int y = 20; y < 30; ++y)
	{
		pending.m_Map.m_Tiles[y * CFixtureMap::W + 30].m_Index = TILE_FREEZE;
		pending.m_Map.m_Tiles[y * CFixtureMap::W + 26].m_Index = TILE_SOLID;
	}
	auto *waiting = pending.m_World.GetCharacterById(0);
	waiting->GiveWeapon(WEAPON_LASER);
	waiting->SetActiveWeapon(WEAPON_LASER);
	auto shot = travel;
	auto ray = normalize(rescuePlan.m_Aim);
	shot.m_TargetX = static_cast<int>(ray.x * 1000);
	shot.m_TargetY = static_cast<int>(ray.y * 1000);
	shot.m_Fire = 1;
	for(int step = 0; step < 5; ++step)
	{
		if(step)
			shot.m_Fire = 2;
		waiting->OnPredictedInput(&shot);
		waiting->OnDirectInput(&shot);
		++pending.m_World.m_GameTick;
		pending.m_World.Tick();
	}
	assert(waiting->m_FreezeTime > 0);
	auto returnPlan = LaserRescue::Find(pending.m_World, 0, travel, 30, true);
	assert(returnPlan.m_Found && !returnPlan.m_Shoot && !returnPlan.m_Outcome.m_FinalFrozen);
	std::puts("existing_return_ray=passed");
	std::puts("laser_rescue=passed");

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
