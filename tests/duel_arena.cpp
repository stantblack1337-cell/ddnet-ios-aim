#include <game/client/components/duel_arena.h>

#include <cassert>
#include <limits>

using A = Duel::CArena;
static void Build(A &Map, int W, int H, const std::vector<unsigned char> &Cells)
{
	Map.Begin(W, H);
	int Iterations = 0, Previous = 0;
	while(!Map.Ready() && ++Iterations < 2000000)
	{
		Map.Update([&](int Index, vec2) { return Cells[Index]; }, 17);
		assert(Map.Progress() >= Previous);
		Previous = Map.Progress();
	}
	assert(Map.Ready() && Map.Progress() == 100);
}
int main()
{
	constexpr int W = 30, H = 20;
	std::vector<unsigned char> Cells(W * H, A::SAFE | A::SUPPORTED);
	Cells[4 * W + 4] = A::FREEZE;
	for(int Y = 4; Y <= 12; ++Y)
	{
		Cells[Y * W + 20] = A::FREEZE;
		Cells[Y * W + 19] = Cells[Y * W + 21] = A::SOLID;
	}
	Cells[13 * W + 20] = A::SOLID;
	Cells[10 * W + 25] = A::FREEZE;
	for(int I : {10 * W + 24, 10 * W + 26, 9 * W + 25, 11 * W + 25})
		Cells[I] = A::SOLID;
	A Map;
	Build(Map, W, H, Cells);
	auto Trap = Map.BestTrap(vec2(18 * 32, 3 * 32), vec2(16 * 32, 3 * 32), 1000, [](int) { return true; });
	assert(Trap.m_Found && Trap.m_Interior.y > Trap.m_Entry.y && Trap.m_Interior.x > 500);
	assert(Map.TrapCount() == 3);
	const auto Reachable = Map.BestTrap(vec2(18 * 32, 3 * 32), vec2(16 * 32, 3 * 32), 1000, [](int) { return true; }, [](vec2 Mouth) { return Mouth.x < 500; });
	assert(Reachable.m_Found && Reachable.m_Interior.x < 500);
	assert(!Map.BestTrap(vec2(0, 0), vec2(0, 0), 1000, [](int) { return true; }, [](vec2) { return false; }).m_Found);
	vec2 Deep;
	assert(Map.Interior(Map.Point(4 * W + 20), Deep));
	assert(Deep.y > Map.Point(4 * W + 20).y);
	assert(!Map.Interior(Map.Point(3 * W + 20), Deep));
	Trap = Map.BestTrap(vec2(25 * 32, 10 * 32), vec2(0, 0), 1000, [](int I) { return I == 10 * W + 25; });
	assert(!Trap.m_Found);
	Trap = Map.BestTrap(vec2(0, 0), vec2(0, 0), 1000, [](int) { return false; });
	assert(!Trap.m_Found);
	Cells[3 * W + 20] |= A::ESCAPE;
	Build(Map, W, H, Cells);
	Trap = Map.BestTrap(vec2(18 * 32, 3 * 32), vec2(16 * 32, 3 * 32), 1000, [](int) { return true; });
	assert(Trap.m_Found && Trap.m_Interior.x < 500);
	Cells[3 * W + 20] = A::ESCAPE;
	Build(Map, W, H, Cells);
	Trap = Map.BestTrap(vec2(18 * 32, 3 * 32), vec2(16 * 32, 3 * 32), 1000, [](int) { return true; });
	assert(Trap.m_Found && Trap.m_Interior.x < 500);
	Cells.assign(W * H, A::SAFE | A::SUPPORTED);
	for(int Y = 0; Y < H; ++Y)
		if(Y != 8)
			Cells[Y * W + 10] = A::SOLID;
	Build(Map, W, H, Cells);
	auto Route = Map.Route(Map.Point(5 * W + 5), Map.Point(5 * W + 15), 0);
	assert(Route.m_Reached && Route.m_Expanded <= A::MaxSearchNodes && Route.m_Points.size() <= A::MaxWaypoints);
	bool Gap = false;
	for(vec2 P : Route.m_Points)
	{
		int I = Map.Cell(P);
		assert(Map.Flags(I) & A::SAFE);
		Gap |= I == 8 * W + 10;
	}
	assert(Gap);
	assert(!Map.Route(Map.Point(5 * W + 5), Map.Point(5 * W + 15), 0, -1, false).m_Reached);
	Cells[8 * W + 10] = A::SOLID;
	Build(Map, W, H, Cells);
	Route = Map.Route(Map.Point(5 * W + 5), Map.Point(5 * W + 15), 0);
	assert(!Route.m_Reached);
	constexpr int CW = 5, CH = 12;
	Cells.assign(CW * CH, A::SAFE);
	for(int Y = 0; Y < CH; ++Y)
		Cells[Y * CW] = A::SOLID | A::HOOKABLE;
	Build(Map, CW, CH, Cells);
	assert(Map.Route(Map.Point(10 * CW + 2), Map.Point(2 * CW + 2), 3).m_Reached);
	assert(!Map.Route(Map.Point(10 * CW + 2), Map.Point(2 * CW + 2), 0).m_Reached);
	for(int Y = 0; Y < CH; ++Y)
		Cells[Y * CW] = A::SOLID;
	Build(Map, CW, CH, Cells);
	assert(!Map.Route(Map.Point(10 * CW + 2), Map.Point(2 * CW + 2), 3).m_Reached);
	Map.Begin(std::numeric_limits<int>::max(), 2);
	assert(Map.Stage() == A::EStage::TOO_LARGE && Map.Progress() == 0);
	std::vector<vec2> FastPath;
	for(int X = 0; X < 12; ++X)
		FastPath.emplace_back(X * 32 + 16, 16);
	A::Advance(FastPath, vec2(200, 16));
	assert(!FastPath.empty() && FastPath.front().x > 200);
	std::vector<unsigned char> PatrolCells(40 * 20, A::SAFE | A::SUPPORTED);
	A PatrolMap;
	Build(PatrolMap, 40, 20, PatrolCells);
	std::array<int, 8> Recent{};
	vec2 PatrolGoal;
	assert(PatrolMap.PatrolGoal({300, 300}, 1, Recent, 0, 0, true, PatrolGoal));
	assert(distance(PatrolGoal, vec2(300, 300)) >= 128);
	assert(PatrolMap.Flags(PatrolMap.Cell(PatrolGoal)) & A::SUPPORTED);
	assert(PatrolMap.Route({300, 300}, PatrolGoal, 0).m_Reached);
	PatrolCells.assign(40 * 20, A::SOLID);
	Build(PatrolMap, 40, 20, PatrolCells);
	assert(!PatrolMap.PatrolGoal({300, 300}, 1, Recent, 0, 0, true, PatrolGoal));
}
