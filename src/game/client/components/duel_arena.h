#ifndef GAME_CLIENT_COMPONENTS_DUEL_ARENA_H
#define GAME_CLIENT_COMPONENTS_DUEL_ARENA_H
#include <base/vmath.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
#include <queue>
#include <unordered_map>
#include <vector>

namespace Duel
{
	class CArena
	{
	public:
		enum : unsigned char
		{
			SOLID = 1,
			FREEZE = 2,
			DEATH = 4,
			SAFE = 8,
			SUPPORTED = 16,
			HOOKABLE = 32,
			ESCAPE = 64
		};
		enum class EStage
		{
			EMPTY,
			SCAN,
			REGIONS,
			DEPTH,
			FINISH,
			READY,
			TOO_LARGE
		};
		static constexpr int MaxCells = 4 * 1024 * 1024;
		static constexpr int MaxRegions = 8192;
		static constexpr int MaxEntries = 32;
		static constexpr int WorkPerTick = 4096;
		static constexpr int MaxSearchNodes = 4096;
		static constexpr int MaxOpenNodes = 32768;
		static constexpr int MaxWaypoints = 64;
		static constexpr float Tile = 32.0f;
		struct CEntry
		{
			int m_Freeze;
			int m_Safe;
		};
		struct CRegion
		{
			int m_Escapes = 0, m_Area = 0, m_Walls = 0, m_NoHookWalls = 0, m_OpenEdges = 0, m_Deepest = -1, m_Depth = 0, m_Top = std::numeric_limits<int>::max();
			std::vector<CEntry> m_Entries;
			float m_Quality = 0;
		};
		struct CTrap
		{
			bool m_Found = false;
			vec2 m_Interior{}, m_Entry{}, m_Mouth{};
			float m_Score = -1e20f;
			int m_Region = -1;
		};
		struct CRoute
		{
			bool m_Reached = false;
			int m_Expanded = 0;
			std::vector<vec2> m_Points;
		};

	private:
		int m_Width = 0, m_Height = 0, m_Cursor = 0, m_Head = 0, m_Region = -1, m_FrozenCells = 0;
		EStage m_Stage = EStage::EMPTY;
		std::vector<unsigned char> m_Cells;
		std::vector<int> m_Regions, m_Queue, m_Boundary;
		std::vector<std::uint16_t> m_Depth;
		std::vector<CRegion> m_Traps;
		std::vector<int> m_PatrolPoints;
		unsigned m_PatrolSeen = 0;
		bool Valid(int X, int Y) const { return X >= 0 && Y >= 0 && X < m_Width && Y < m_Height; }
		int Id(int X, int Y) const { return Y * m_Width + X; }
		template<class T>
		void Neighbours(int Index, T Callback) const
		{
			const int X = Index % m_Width, Y = Index / m_Width;
			for(const auto D : {std::array<int, 2>{-1, 0}, {1, 0}, {0, -1}, {0, 1}})
				if(Valid(X + D[0], Y + D[1]))
					Callback(Id(X + D[0], Y + D[1]));
		}
		bool ClearArc(int From, int To, bool Jump) const
		{
			const vec2 A = Point(From), B = Point(To);
			const int Steps = std::max(4, static_cast<int>(distance(A, B) / 12));
			for(int I = 1; I <= Steps; ++I)
			{
				const float T = static_cast<float>(I) / Steps;
				vec2 P = A + (B - A) * T;
				if(Jump)
					P.y -= std::sin(T * 3.14159265359f) * Tile * 3;
				const int Index = Cell(P);
				if(Index < 0 || !(m_Cells[Index] & SAFE))
					return false;
			}
			return true;
		}
		bool CanHook(int Index, int Reach) const
		{
			const int X = Index % m_Width, Y = Index / m_Width;
			for(const auto D : {std::array<int, 2>{-1, 0}, {1, 0}, {0, -1}})
				for(int Step = 1; Step <= Reach; ++Step)
				{
					if(!Valid(X + D[0] * Step, Y + D[1] * Step))
						break;
					const auto Flags = m_Cells[Id(X + D[0] * Step, Y + D[1] * Step)];
					if(Flags & SOLID)
					{
						if(Flags & HOOKABLE)
							return true;
						break;
					}
				}
			return false;
		}

	public:
		void Reset() { *this = CArena(); }
		bool Matches(int Width, int Height) const { return Width == m_Width && Height == m_Height && m_Stage != EStage::EMPTY; }
		void Begin(int Width, int Height)
		{
			Reset();
			m_Width = Width;
			m_Height = Height;
			const std::int64_t Count = static_cast<std::int64_t>(Width) * Height;
			if(Width <= 0 || Height <= 0 || Count > MaxCells)
			{
				m_Stage = EStage::TOO_LARGE;
				return;
			}
			m_Cells.resize(static_cast<size_t>(Count));
			m_Regions.assign(static_cast<size_t>(Count), -1);
			m_Depth.resize(static_cast<size_t>(Count));
			m_Stage = EStage::SCAN;
		}
		EStage Stage() const { return m_Stage; }
		bool Ready() const { return m_Stage == EStage::READY; }
		int TrapCount() const { return static_cast<int>(m_Traps.size()); }
		int Progress() const
		{
			const int Count = std::max(1, static_cast<int>(m_Cells.size()));
			switch(m_Stage)
			{
			case EStage::SCAN: return m_Cursor * 45 / Count;
			case EStage::REGIONS: return 45 + m_Cursor * 30 / Count;
			case EStage::DEPTH: return 75 + std::min(19, m_Head * 19 / std::max(1, m_FrozenCells));
			case EStage::FINISH: return 95;
			case EStage::READY: return 100;
			default: return 0;
			}
		}
		int Cell(vec2 P) const
		{
			if(!std::isfinite(P.x) || !std::isfinite(P.y) || P.x < 0 || P.y < 0 || P.x >= m_Width * Tile || P.y >= m_Height * Tile)
				return -1;
			return Id(static_cast<int>(P.x / Tile), static_cast<int>(P.y / Tile));
		}
		vec2 Point(int Index) const
		{
			if(m_Width <= 0 || Index < 0 || static_cast<size_t>(Index) >= m_Cells.size())
				return vec2(0, 0);
			return vec2((Index % m_Width + 0.5f) * Tile, (Index / m_Width + 0.5f) * Tile);
		}
		unsigned char Flags(int Index) const { return Index >= 0 && static_cast<size_t>(Index) < m_Cells.size() ? m_Cells[Index] : static_cast<unsigned char>(SOLID); }
		template<class TProvider>
		void Update(TProvider Provider, int Budget = WorkPerTick)
		{
			int Work = 0;
			const int Count = static_cast<int>(m_Cells.size());
			while(Work < Budget)
			{
				if(m_Stage == EStage::SCAN)
				{
					if(m_Cursor == Count)
					{
						m_Cursor = 0;
						m_Stage = EStage::REGIONS;
						continue;
					}
					m_Cells[m_Cursor] = Provider(m_Cursor, Point(m_Cursor));
					if((m_Cells[m_Cursor] & (SAFE | SUPPORTED)) == (SAFE | SUPPORTED))
					{
						++m_PatrolSeen;
						if(m_PatrolPoints.size() < 4096)
							m_PatrolPoints.push_back(m_Cursor);
						else
						{
							const unsigned Slot = (static_cast<unsigned>(m_Cursor) * 2654435761u) % m_PatrolSeen;
							if(Slot < m_PatrolPoints.size())
								m_PatrolPoints[Slot] = m_Cursor;
						}
					}

					if((m_Cells[m_Cursor] & (SOLID | FREEZE)) == FREEZE)
						++m_FrozenCells;
					++m_Cursor;
					++Work;
				}
				else if(m_Stage == EStage::REGIONS)
				{
					if(m_Head < static_cast<int>(m_Queue.size()))
					{
						const int Index = m_Queue[m_Head++];
						auto &Region = m_Traps[m_Region];
						++Region.m_Area;
						if(m_Cells[Index] & ESCAPE)
							++Region.m_Escapes;
						bool Boundary = false;
						Neighbours(Index, [&](int Next) {
							const auto Flags = m_Cells[Next];
							if(Flags & ESCAPE)
								++Region.m_Escapes;
							if(Flags & SOLID)
							{
								++Region.m_Walls;
								if(!(Flags & HOOKABLE))
									++Region.m_NoHookWalls;
							}
							else if(Flags & FREEZE)
							{
								if(m_Regions[Next] == -1)
								{
									m_Regions[Next] = m_Region;
									m_Queue.push_back(Next);
								}
							}
							else if(Flags & SAFE)
							{
								++Region.m_OpenEdges;
								if(Flags & ESCAPE)
									++Region.m_Escapes;
								Boundary = true;
								Region.m_Top = std::min(Region.m_Top, Index / m_Width);
								if(static_cast<int>(Region.m_Entries.size()) < MaxEntries)
									Region.m_Entries.push_back({Index, Next});
							}
						});
						if(Boundary && m_Depth[Index] == 0)
						{
							m_Depth[Index] = 1;
							m_Boundary.push_back(Index);
						}
						++Work;
					}
					else
					{
						m_Queue.clear();
						m_Head = 0;
						if(m_Cursor == Count)
						{
							m_Queue.swap(m_Boundary);
							m_Head = 0;
							m_Cursor = 0;
							m_Stage = EStage::DEPTH;
							continue;
						}
						const int Index = m_Cursor++;
						++Work;
						if((m_Cells[Index] & (SOLID | FREEZE)) == FREEZE && m_Regions[Index] == -1)
						{
							if(static_cast<int>(m_Traps.size()) >= MaxRegions)
							{
								m_Regions[Index] = -2;
								continue;
							}
							m_Region = static_cast<int>(m_Traps.size());
							m_Traps.emplace_back();
							m_Traps.back().m_Deepest = Index;
							m_Regions[Index] = m_Region;
							m_Queue.push_back(Index);
						}
					}
				}
				else if(m_Stage == EStage::DEPTH)
				{
					if(m_Head == static_cast<int>(m_Queue.size()))
					{
						m_Cursor = 0;
						m_Queue.clear();
						m_Head = 0;
						m_Stage = EStage::FINISH;
						continue;
					}
					const int Index = m_Queue[m_Head++], RegionId = m_Regions[Index];
					auto &Region = m_Traps[RegionId];
					if(m_Depth[Index] > Region.m_Depth || (m_Depth[Index] == Region.m_Depth && Index / m_Width > Region.m_Deepest / m_Width))
					{
						Region.m_Depth = m_Depth[Index];
						Region.m_Deepest = Index;
					}
					Neighbours(Index, [&](int Next) {
						if(m_Regions[Next] == RegionId && m_Depth[Next] == 0)
						{
							m_Depth[Next] = static_cast<std::uint16_t>(std::min(65535, static_cast<int>(m_Depth[Index]) + 1));
							m_Queue.push_back(Next);
						}
					});
					++Work;
				}
				else if(m_Stage == EStage::FINISH)
				{
					if(m_Cursor == static_cast<int>(m_Traps.size()))
					{
						m_Stage = EStage::READY;
						m_Queue.shrink_to_fit();
						std::vector<int>().swap(m_Boundary);
						return;
					}
					auto &R = m_Traps[m_Cursor++];
					if(R.m_OpenEdges && R.m_Depth && !R.m_Escapes)
						R.m_Quality = R.m_Depth * 10.0f + std::min(R.m_Area, 256) * 0.3f + std::max(0, R.m_Deepest / m_Width - R.m_Top) * 4.0f +
							      std::min(R.m_NoHookWalls, 80) * 0.25f - std::min(R.m_OpenEdges, 100) * 1.5f;
					else
						R.m_Quality = -1e20f;
					++Work;
				}
				else
					return;
			}
		}
		template<class TActive>
		CTrap BestTrap(vec2 Enemy, vec2 Hero, float Range, TActive Active) const
		{
			return BestTrap(Enemy, Hero, Range, Active, [](vec2) { return true; });
		}
		template<class TActive, class TReachable>
		CTrap BestTrap(vec2 Enemy, vec2 Hero, float Range, TActive Active, TReachable Reachable) const
		{
			CTrap Best;
			if(!Ready())
				return Best;
			for(size_t I = 0; I < m_Traps.size(); ++I)
			{
				const auto &R = m_Traps[I];
				if(R.m_Quality <= -1e19f || !Active(R.m_Deepest))
					continue;
				for(const auto Entry : R.m_Entries)
				{
					if(!Active(Entry.m_Freeze))
						continue;
					const vec2 Mouth = Point(Entry.m_Safe);
					const float Distance = distance(Enemy, Mouth);
					if(Distance > Range || !Reachable(Mouth))
						continue;
					const float Score = R.m_Quality - Distance * 0.08f - distance(Hero, Mouth) * 0.015f;
					if(Score > Best.m_Score)
					{
						Best.m_Found = true;
						Best.m_Score = Score;
						Best.m_Region = static_cast<int>(I);
						Best.m_Interior = Point(R.m_Deepest);
						Best.m_Entry = Point(Entry.m_Freeze);
						Best.m_Mouth = Mouth;
					}
				}
			}
			return Best;
		}
		bool Interior(vec2 Position, vec2 &Result) const
		{
			if(!Ready())
				return false;
			const int Index = Cell(Position);
			if(Index < 0 || m_Regions[Index] < 0)
				return false;
			const auto &Region = m_Traps[m_Regions[Index]];
			if(Region.m_Quality <= -1e19f)
				return false;
			Result = Point(Region.m_Deepest);
			return true;
		}
		bool LineSafe(vec2 A, vec2 B) const
		{
			if(!Ready())
				return false;
			const int Steps = std::max(1, static_cast<int>(distance(A, B) / 12));
			if(Steps > 1024)
				return false;
			for(int I = 0; I <= Steps; ++I)
				if(!(Flags(Cell(A + (B - A) * (static_cast<float>(I) / Steps))) & SAFE))
					return false;
			return true;
		}
		static void Advance(std::vector<vec2> &Points, vec2 Origin)
		{
			size_t Closest = 0;
			float Span = 48.0f;
			for(size_t I = 0; I < Points.size(); ++I)
				if(distance(Origin, Points[I]) < Span)
				{
					Closest = I;
					Span = distance(Origin, Points[I]);
				}
			if(Closest)
				Points.erase(Points.begin(), Points.begin() + static_cast<std::ptrdiff_t>(Closest));
			while(Points.size() > 1 && distance(Origin, Points.front()) < 28)
				Points.erase(Points.begin());
		}

		bool PatrolGoal(vec2 Origin, unsigned Sequence, const std::array<int, 8> &Recent, int RecentCount, int HookReach, bool Jump, vec2 &Goal) const
		{
			if(!Ready() || m_PatrolPoints.empty() || !std::isfinite(Origin.x) || !std::isfinite(Origin.y))
				return false;
			struct CChoice
			{
				int m_Cell = -1;
				float m_Value = -1e20f;
			};
			std::array<CChoice, 8> Choices;
			for(unsigned I = 0; I < 64; ++I)
			{
				const int CellId = m_PatrolPoints[(Sequence * 2654435761u + I * 2246822519u) % m_PatrolPoints.size()];
				const vec2 P = Point(CellId);
				const float Span = distance(Origin, P);
				if(Span < 128 || Span > 1536)
					continue;
				float Score = std::min(Span, 768.0f) - Span * 0.2f;
				for(int R = 0; R < std::clamp(RecentCount, 0, 8); ++R)
					if(Recent[R] >= 0 && distance(P, Point(Recent[R])) < 160)
						Score -= 512;
				bool Duplicate = false;
				for(const auto &C : Choices)
					Duplicate |= C.m_Cell == CellId;
				if(Duplicate)
					continue;
				for(int C = 0; C < 8; ++C)
					if(Score > Choices[C].m_Value)
					{
						for(int K = 7; K > C; --K)
							Choices[K] = Choices[K - 1];
						Choices[C] = {CellId, Score};
						break;
					}
			}
			for(const auto &C : Choices)
				if(C.m_Cell >= 0)
				{
					const auto Path = Route(Origin, Point(C.m_Cell), HookReach, -1, Jump);
					if(Path.m_Reached && Path.m_Points.size() > 1)
					{
						Goal = Point(C.m_Cell);
						return true;
					}
				}
			return false;
		}
		CRoute Route(vec2 Start, vec2 Goal, int HookReach, int Blocked = -1, bool AllowJump = true) const
		{
			CRoute Result;
			if(!Ready())
				return Result;
			auto NearestSafe = [&](vec2 P) {
				if(P.x < -4 * Tile || P.y < -4 * Tile || P.x >= (m_Width + 4) * Tile || P.y >= (m_Height + 4) * Tile)
					return -1;
				int Best = -1;
				float Distance = 1e20f;
				const int X = static_cast<int>(P.x / Tile), Y = static_cast<int>(P.y / Tile);
				for(int Dy = -4; Dy <= 4; ++Dy)
					for(int Dx = -4; Dx <= 4; ++Dx)
						if(Valid(X + Dx, Y + Dy))
						{
							const int Index = Id(X + Dx, Y + Dy);
							const float D = distance(P, Point(Index));
							if((m_Cells[Index] & SAFE) && D < Distance)
							{
								Best = Index;
								Distance = D;
							}
						}
				return Best;
			};
			if(!std::isfinite(Start.x) || !std::isfinite(Start.y) || !std::isfinite(Goal.x) || !std::isfinite(Goal.y))
				return Result;
			const int From = NearestSafe(Start), Target = NearestSafe(Goal);
			if(From < 0 || Target < 0)
				return Result;
			struct CNode
			{
				int m_Cell;
				int m_Cost;
				int m_Parent;
				bool m_Closed = false;
			};
			struct COpen
			{
				int m_Priority;
				int m_Node;
				bool operator<(const COpen &Other) const { return m_Priority > Other.m_Priority; }
			};
			std::vector<CNode> Nodes;
			Nodes.reserve(MaxSearchNodes);
			std::unordered_map<int, int> Lookup;
			Lookup.reserve(MaxSearchNodes);
			std::priority_queue<COpen> Open;
			auto Heuristic = [&](int Index) { return std::abs(Index % m_Width - Target % m_Width) + std::abs(Index / m_Width - Target / m_Width); };
			Nodes.push_back({From, 0, -1});
			Lookup.emplace(From, 0);
			Open.push({Heuristic(From), 0});
			int Best = 0;
			while(!Open.empty() && Result.m_Expanded < MaxSearchNodes)
			{
				const int Current = Open.top().m_Node;
				Open.pop();
				if(Nodes[Current].m_Closed)
					continue;
				Nodes[Current].m_Closed = true;
				++Result.m_Expanded;
				const int Index = Nodes[Current].m_Cell, X = Index % m_Width, Y = Index / m_Width;
				if(Heuristic(Index) < Heuristic(Nodes[Best].m_Cell))
					Best = Current;
				if(Index == Target)
				{
					Best = Current;
					Result.m_Reached = true;
					break;
				}
				auto Add = [&](int Dx, int Dy, bool Jump) {
					if(!Valid(X + Dx, Y + Dy))
						return;
					const int Next = Id(X + Dx, Y + Dy);
					if(!(m_Cells[Next] & SAFE) || Next == Blocked || !ClearArc(Index, Next, Jump))
						return;
					const int Cost = Nodes[Current].m_Cost + std::abs(Dx) + std::abs(Dy) + ((m_Cells[Next] & SUPPORTED) ? 0 : 2);
					auto It = Lookup.find(Next);
					int N;
					if(It == Lookup.end())
					{
						if(static_cast<int>(Nodes.size()) >= MaxSearchNodes)
							return;
						N = static_cast<int>(Nodes.size());
						Nodes.push_back({Next, Cost, Current});
						Lookup.emplace(Next, N);
					}
					else
					{
						N = It->second;
						if(Cost >= Nodes[N].m_Cost || Nodes[N].m_Closed)
							return;
						Nodes[N].m_Cost = Cost;
						Nodes[N].m_Parent = Current;
					}
					if(static_cast<int>(Open.size()) < MaxOpenNodes)
						Open.push({Cost + Heuristic(Next), N});
				};
				Add(-1, 0, false);
				Add(1, 0, false);
				Add(0, 1, false);
				Add(-1, 1, false);
				Add(1, 1, false);
				if(HookReach > 0 && CanHook(Index, HookReach))
					Add(0, -1, false);
				if(AllowJump && (m_Cells[Index] & SUPPORTED))
					for(int Dy = -1; Dy >= -4; --Dy)
						for(int Dx = -2; Dx <= 2; ++Dx)
							Add(Dx, Dy, true);
			}
			std::vector<vec2> Reverse;
			for(int N = Best; N >= 0 && static_cast<int>(Reverse.size()) < MaxSearchNodes; N = Nodes[N].m_Parent)
				Reverse.push_back(Point(Nodes[N].m_Cell));
			for(auto It = Reverse.rbegin(); It != Reverse.rend() && static_cast<int>(Result.m_Points.size()) < MaxWaypoints; ++It)
				Result.m_Points.push_back(*It);
			return Result;
		}
	};
}
#endif
