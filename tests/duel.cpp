#include <game/client/components/duel_helpers.h>

#include <cassert>
int main()
{
	const vec2 Origin(0, 0), Enemy(60, 0), Trap(120, 0);
	assert(Duel::MayStrike(false, true, Origin, Enemy, Trap));
	assert(!Duel::MayStrike(true, true, Origin, Enemy, Trap));
	assert(!Duel::MayStrike(false, true, Trap, Enemy, Trap));
	assert(!Duel::MayPull(true, true, Origin, Enemy, Trap));
	assert(Duel::MayPull(true, true, Trap, Enemy, Trap));
	assert(!Duel::MayPull(true, false, Trap, Enemy, Trap));
	assert(Duel::Stance(Origin, Enemy, true, Trap).x < Enemy.x);
	assert(Duel::Stance(Trap, Enemy, true, Origin).x > Enemy.x);
	assert(Duel::Better({20, -10000}, {19, 10000}));
	assert(!Duel::Better({19, 10000}, {20, -10000}));
	assert(Duel::Better({20, 10}, {20, 0}));
	assert(distance(Duel::Stance(Origin, Enemy, true, Trap), Enemy) < Duel::StrikeRange);
	assert(Duel::FrozenStandOff >= Duel::StandOff);
	assert(Duel::MaxCandidates == 3 * Duel::Patterns.size() * 2 * 2 * 2);
	assert(Duel::HookCommand(true, false, false));
	assert(!Duel::HookCommand(true, true, false));
	assert(!Duel::HookCommand(true, false, true));
	assert(!Duel::HookCommand(false, false, false));
	const vec2 Lead = Duel::HookAim(Origin, vec2(320, 0), vec2(5, -2), 80);
	assert(Lead.x > 320 && Lead.y < 0);
	assert(Duel::HookAim(Origin, vec2(320, 0), vec2(0, 0), 80) == vec2(320, 0));
	// Engagement wins among equally safe plans; capture wins over merely attacking.
	assert(Duel::Better({20, -1000, 1}, {20, 1000, 0}));
	assert(!Duel::Better({19, 1000, 3}, {20, -1000, 0}));
	assert(Duel::Better({20, -1000, 0, true}, {20, 1000, 3, false}));
	assert(distance(Duel::HookAim(Origin, vec2(200, 0), vec2(30, 0), 80), vec2(320, 0)) < 0.01f);
	for(vec2 Velocity : {vec2(30, 0), vec2(-20, 5), vec2(0, 30), vec2(10, -20)})
	{
		const vec2 Intercept = Duel::HookAim(Origin, vec2(200, 0), Velocity, 80);
		const float Time = length(Intercept) / 80;
		assert(distance(Intercept, vec2(200, 0) + Velocity * Time) < 0.02f);
	}
	for(vec2 Velocity : {vec2(30, 0), vec2(0, 60), vec2(-20, -30)})
	{
		const vec2 Intercept = Duel::HookAim(Origin, vec2(200, 0), Velocity, 80, 42);
		const float Time = (length(Intercept) - 42) / 80;
		assert(distance(Intercept, vec2(200, 0) + Velocity * Time) < 0.02f);
	}
	assert(Duel::Better({20, -1000, 0, true, 15}, {20, 1000, 3, true, 0}));
	assert(!Duel::Better({19, 1000, 3, true, 20}, {20, -1000, 0, true, 0}));
	assert(Duel::FrozenPushSpacing < Duel::StandOff);
	assert(!Duel::MayStrike(true, true, Origin, Enemy, Trap));
	// Frozen status alone is not capture: the strike must return the target to
	// a freeze tile and leave both the local player and capture stable.
	assert(!Duel::TransferStrikeAccepted({20, 0, 0, true, 0, false}, 20));
	assert(!Duel::TransferStrikeAccepted({20, 0, 0, true, 3, true}, 20));
	assert(!Duel::TransferStrikeAccepted({19, 0, 0, true, 8, true}, 20));
	assert(!Duel::TransferStrikeAccepted({20, 0, 0, false, 8, true}, 20));
	assert(Duel::TransferStrikeAccepted({20, 0, 0, true, 4, true}, 20));
	assert(Duel::ReleaseThrow(Origin, Enemy, vec2(5, 0), Trap));
	assert(!Duel::ReleaseThrow(Trap, Enemy, vec2(5, 0), Trap));
	assert(!Duel::ReleaseThrow(Origin, Enemy, vec2(-5, 0), Trap));
	assert(Duel::TransferValue(Enemy, vec2(90, 0), vec2(5, 0), Trap) > Duel::TransferValue(Enemy, Enemy, vec2(0, 0), Trap));
	assert(Duel::TransferValue(Enemy, Enemy, vec2(5, 0), Trap) > Duel::TransferValue(Enemy, Enemy, vec2(-5, 0), Trap));
	// A nearby attacker displaces a captive target under pressure, even with
	// the old captive target lock. Hooking attackers receive urgency too.
	assert(Duel::TargetScore(90, false, false, true, false) < Duel::TargetScore(30, true, true, true, false));
	assert(Duel::TargetScore(220, false, false, true, true) < Duel::TargetScore(90, false, false, true, false));
	// Replaying real ticks must execute the release instead of moving it into
	// the future whenever the planner runs again.
	Duel::CSequence Release{100, 7, 1, 1, 1, true, false, false, vec2(200, 0), {0, 0, 3}};
	for(int Tick = 100; Tick < 106; ++Tick)
	{
		assert(Release.Usable(Tick, 7, true, false, vec2(210, 0)));
		assert(Release.Hook(Tick) == (Tick < 103 ? 1 : 0));
		assert(Release.Jump(Tick) == (Tick == 100 ? 1 : 0));
	}
	assert(!Release.Usable(106, 7, true, false, vec2(200, 0)));
	assert(!Release.Usable(101, 8, true, false, vec2(200, 0)));
	assert(!Release.Usable(101, 7, false, false, vec2(200, 0)));
	assert(!Release.Usable(101, 7, true, true, vec2(200, 0)));
	assert(!Release.Usable(99, 7, true, false, vec2(200, 0)));
	assert(Release.Remaining(102).m_ReleaseAfter == 1);
	assert(Release.Remaining(103).m_ReleaseAfter == 0);
	Duel::CSequence Turn{100, 7, 1, 0, 0, false, false, false, {}, {0, 5, 0}};
	assert(Turn.Direction(104, 0) == 1 && Turn.Direction(105, 0) == -1);
	assert(Turn.Remaining(105).m_TurnAfter == 0);
	vec2 Setup;
	assert(Duel::PullSetup(vec2(0, 0), vec2(300, 0), Setup));
	assert(Setup.x > 0 && Setup.x < 300 - Duel::PullSetupClearance);
	assert(!Duel::PullSetup(vec2(0, 0), vec2(100, 0), Setup));
	assert(Duel::TargetScore(230, false, false, true, false) < Duel::TargetScore(0, true, true, true, false));
	assert(!Duel::PullAligned(vec2(1, -70), vec2(0, 0), vec2(300, 0)));
	assert(Duel::PullAligned(vec2(96, 0), vec2(0, 0), vec2(300, 0)));
	assert(Duel::PullAligned(vec2(160, 0), vec2(0, 0), vec2(64, 0)));
	Duel::CSequence Rehook{100, 7, 1, 0, 1, false, false, false, {}, {0, 0, 2, 4, true}};
	assert(Rehook.Hook(101) == 1 && Rehook.Hook(102) == 0 && Rehook.Hook(103) == 0 && Rehook.Hook(104) == 1);
	assert(Rehook.Remaining(103).m_RehookAfter == 1);
	assert(Rehook.Remaining(104).m_RehookAfter == 0);
	assert(Duel::ApproachValue(vec2(0, 0), vec2(12, 0), vec2(200, 0)) > Duel::ApproachValue(vec2(0, 0), vec2(0, 0), vec2(200, 0)));
	assert(Duel::ApproachValue(vec2(0, 0), vec2(-12, 0), vec2(200, 0)) < Duel::ApproachValue(vec2(0, 0), vec2(0, 0), vec2(200, 0)));
	assert(Duel::Better({20, -100, 0, true, 4, true}, {20, 100, 0, true, 16, false}));
	Duel::CSequence Moving{100, 7, 1, 0, 1, false, false, false, vec2(200, 0), {0, 0, 20}, vec2(100, 0)};
	assert(Moving.Usable(115, 7, false, false, vec2(500, 0), vec2(400, 0)));
	assert(Moving.Hook(119) == 1 && Moving.Hook(120) == 0);
	Duel::COutcome multi{20, -100};
	multi.m_OtherCaptures = 2;
	Duel::COutcome single{20, 100};
	single.m_OtherCaptures = 1;
	assert(Duel::Better(multi, single));
	multi.m_SafeTicks = 19;
	assert(!Duel::Better(multi, single));
	for(bool Terrain : {false, true})
		for(bool Jump : {false, true})
			for(bool Pull : {false, true})
				for(bool Strike : {false, true})
				{
					const auto Actions = Duel::CombatActions(Terrain, Jump, Pull, Strike, true);
					assert(Actions.m_Count > 0 && Actions.m_Count <= Duel::MaxCandidates);
					bool Left = false, Right = false, WallLeft = false, WallRight = false, Attack = false;
					for(int Index = 0; Index < Actions.m_Count; ++Index)
					{
						const auto &A = Actions.m_Actions[Index];
						assert(Jump || (!A.m_Jump && !A.m_Pattern.m_JumpAfter));
						assert(Pull || A.m_Wall || !A.m_Hook);
						assert(Strike || !A.m_Strike);
						Left |= !A.m_Wall && A.m_Direction == -1;
						Right |= !A.m_Wall && A.m_Direction == 1;
						WallLeft |= A.m_Wall && A.m_Direction == -1;
						WallRight |= A.m_Wall && A.m_Direction == 1;
						Attack |= A.m_Strike;
					}
					assert(Left && Right && (!Terrain || (WallLeft && WallRight)) && (!Strike || Attack));
				}
	Duel::CSequence DoubleJump{100, 7, 1, 1, 0, false, false, false, {}, {0, 0, 0, 0, true, 7}};
	for(int Tick = 100; Tick <= 109; ++Tick)
		assert(DoubleJump.Jump(Tick) == (Tick == 100 || Tick == 107));
	assert(DoubleJump.Remaining(106).m_JumpAfter == 1 && DoubleJump.Remaining(107).m_JumpAfter == 0);
	assert(Duel::CombatValue({0, -48}, {}, {0, 0}) > Duel::CombatValue({0, 0}, {}, {0, 0}));
	assert(Duel::CombatValue({0, -200}, {}, {0, 0}) < Duel::CombatValue({0, -48}, {}, {0, 0}));
	Duel::COutcome BodyCapture;
	BodyCapture.m_FrozeEnemy = true;
	BodyCapture.m_BodyContact = true;
	assert(!Duel::TechniqueAccepted(BodyCapture, true));
	assert(Duel::TechniqueAccepted(BodyCapture, false));
	BodyCapture.m_ControlledEnemy = true;
	assert(Duel::TechniqueAccepted(BodyCapture, true));
}
