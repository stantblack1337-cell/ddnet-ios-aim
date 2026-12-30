#include "menus.h"

#include <engine/shared/config.h>
#include <game/client/ui.h>
#include <game/localization.h>

void CMenus::RenderSettingsAim(CUIRect MainView)
{
	CUIRect Row;
	MainView.HSplitTop(30.0f, &Row, &MainView);
	Ui()->DoLabel(&Row, Localize("Aim"), 20.0f, TEXTALIGN_ML);
	auto Checkbox = [&](int *pValue, const char *pLabel) {
		MainView.HSplitTop(28.0f, &Row, &MainView);
		if(DoButton_CheckBox(pValue, pLabel, *pValue, &Row))
			*pValue ^= 1;
	};
	Checkbox(&g_Config.m_ClAimEnabled, Localize("Enable aim assistance"));
	Checkbox(&g_Config.m_ClAimFire, Localize("Assist while firing"));
	Checkbox(&g_Config.m_ClAimHook, Localize("Assist on hook launch"));
	Checkbox(&g_Config.m_ClAimPrediction, Localize("Predict target movement"));
	Checkbox(&g_Config.m_ClAimShowFov, Localize("Show FOV cone"));
	MainView.HSplitTop(28.0f, &Row, &MainView);
	Ui()->DoScrollbarOption(&g_Config.m_ClAimFov, &g_Config.m_ClAimFov, &Row, Localize("FOV (degrees)"), 1, 180);
	MainView.HSplitTop(28.0f, &Row, &MainView);
	Ui()->DoScrollbarOption(&g_Config.m_ClAimRange, &g_Config.m_ClAimRange, &Row, Localize("Range"), 50, 2000);
	MainView.HSplitTop(35.0f, &Row, &MainView);
	Ui()->DoLabel(&Row, Localize("Hold fire or launch hook to assist. Hook takes priority."), 12.0f, TEXTALIGN_ML);
}
