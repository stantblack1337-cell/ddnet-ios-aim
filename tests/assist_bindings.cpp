#include <game/client/components/assist_bindings.h>
#include <cassert>

int main()
{
	CConfig Config{};
	Config.m_ClAssistMenuVisible = 1;
	Config.m_ClAssistVisuals = 1;
	Config.m_ClAimFire = Config.m_ClAimHook = 1;
	AssistBindings::Migrate(Config);
	assert(Config.m_ClAimFire == 0 && Config.m_ClAimHook == 0);
	assert(AssistBindings::Toggle(AssistBindings::FIRE, Config));
	assert(Config.m_ClAimFire == 1 && Config.m_ClAimHook == 0 && Config.m_ClLaserAim == 0 && Config.m_ClAimEnabled == 0);
	assert(AssistBindings::Toggle(AssistBindings::LASER, Config));
	assert(Config.m_ClLaserAim == 1 && Config.m_ClAimFire == 1 && Config.m_ClAimHook == 0);
	assert(AssistBindings::Toggle(AssistBindings::HOOK, Config));
	assert(Config.m_ClAimHook == 1 && Config.m_ClLaserAim == 1);
	AssistBindings::Migrate(Config);
	assert(Config.m_ClAimFire == 1 && Config.m_ClAimHook == 1);
	Config.m_ClHookFxStyle = 3;
	assert(AssistBindings::Toggle(AssistBindings::CHAIN, Config) && Config.m_ClHookFxStyle == 0);
	assert(AssistBindings::Toggle(AssistBindings::CHAIN, Config) && Config.m_ClHookFxStyle == 3);
	assert(AssistBindings::Toggle(AssistBindings::PVP, Config) && Config.m_ClAutoPvp == 1);
	assert(Config.m_ClAvoidFreeze == 0);
	assert(!AssistBindings::Toggle(AssistBindings::MENU, Config));
	for(int Id = 0; Id < AssistBindings::COUNT; ++Id)
	{
		assert(AssistBindings::Find(AssistBindings::Buttons[Id].m_pCommand) == Id);
		const auto R = AssistBindings::DefaultRect(Id);
		assert(R.m_X >= 0 && R.m_Y >= 0 && R.m_X + R.m_W <= 1000000 && R.m_Y + R.m_H <= 1000000);
		if(Id > 0) assert(AssistBindings::DefaultRect(Id - 1).m_X + R.m_W < R.m_X);
	}
	assert(AssistBindings::Find("+fire") == -1);
	Config.m_ClTouchControls = 0;
	Config.m_ClAssistQuickBinds = 1;
	Config.m_ClAssistBindMask = 511;
	assert(AssistBindings::Display(AssistBindings::MENU, Config));
	assert(AssistBindings::Display(AssistBindings::FIRE, Config));
	assert(!AssistBindings::Display(-1, Config));
	Config.m_ClAssistQuickBinds = 0;
	Config.m_ClAssistBindMask = 0;
	assert(AssistBindings::Display(AssistBindings::MENU, Config));
	assert(!AssistBindings::Display(AssistBindings::FIRE, Config));
	Config.m_ClTouchControls = 1;
	assert(AssistBindings::Display(-1, Config));
	assert(AssistBindings::Priority(AssistBindings::MENU) > AssistBindings::Priority(AssistBindings::FIRE));
	assert(AssistBindings::Priority(AssistBindings::FIRE) > AssistBindings::Priority(-1));
	auto Hit = [](std::initializer_list<int> Ids) {
		return AssistBindings::HitWinner(static_cast<int>(Ids.size()), [&](int I) { return Ids.begin()[I]; }, [](int) { return true; });
	};
	assert(Hit({-1, AssistBindings::MENU}) == 1);
	assert(Hit({AssistBindings::FIRE, -1, AssistBindings::MENU}) == 2);
	assert(Hit({AssistBindings::MENU, AssistBindings::FIRE}) == 0);
	assert(Hit({-1, AssistBindings::FIRE}) == 1);
	assert(Hit({-1, -1}) == -2);
	assert(Hit({AssistBindings::FIRE, AssistBindings::HOOK}) == -2);
	assert(Hit({}) == -1);
	assert(AssistBindings::HitWinner(2, [](int) { return AssistBindings::MENU; }, [](int) { return false; }) == -1);
	Config.m_ClAssistPanelHidden = 1;
	assert(!AssistBindings::Display(AssistBindings::MENU, Config));
	assert(!AssistBindings::Display(AssistBindings::FIRE, Config));
	Config.m_ClAssistPanelHidden = 0;
	Config.m_ClAssistMenuVisible = 0;
	assert(!AssistBindings::Display(AssistBindings::MENU, Config));
	Config.m_ClAssistMenuVisible = 1;
	assert(AssistBindings::Display(AssistBindings::MENU, Config));
	CConfig Legacy{};
	Legacy.m_ClAssistVisuals = 1;
	Legacy.m_ClLaserAim = 1;
	Legacy.m_ClLaserFov = 70;
	Legacy.m_ClLaserRange = 700;
	Legacy.m_ClLaserPrediction = 1;
	AssistBindings::Migrate(Legacy);
	assert(Legacy.m_ClAimFov == 70 && Legacy.m_ClAimRange == 700 && Legacy.m_ClAimPrediction == 1 && Legacy.m_ClLaserAim == 1);
}
