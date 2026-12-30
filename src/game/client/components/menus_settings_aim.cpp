#include "menus.h"

#include <engine/shared/config.h>
#include <game/client/gameclient.h>
#include <game/client/ui.h>
#include <game/client/ui_scrollregion.h>
#include <game/localization.h>

void CMenus::OnConsoleInit()
{
	Console()->Register("+assist_menu", "", CFGFLAG_CLIENT, [](IConsole::IResult *pResult, void *pUserData) {
		if(!pResult->GetInteger(0))
			return;
		auto *pMenus = static_cast<CMenus *>(pUserData);
		if(pMenus->IsActive() && pMenus->m_AssistQuickMenu)
		{
			pMenus->SetActive(false);
			return;
		}
		pMenus->m_AssistQuickMenu = true;
		pMenus->SetActive(true);
	}, this, "Open the Aim / Visuals touch menu");
}

void CMenus::RenderSettingsAim(CUIRect MainView)
{
	const ColorRGBA Background = color_cast<ColorRGBA>(ColorHSLA(g_Config.m_ClAssistBackgroundColor, true));
	const ColorRGBA Accent = color_cast<ColorRGBA>(ColorHSLA(g_Config.m_ClAssistAccentColor, true));
	const ColorRGBA Inactive = Accent.WithAlpha(0.15f);
	const ColorRGBA Hover = Accent.WithAlpha(0.6f);
	MainView.Draw(Background, IGraphics::CORNER_ALL, 12.0f);
	MainView.Margin(14.0f, &MainView);

	CUIRect AccentBar;
	MainView.HSplitTop(3.0f, &AccentBar, &MainView);
	AccentBar.Draw(Accent, IGraphics::CORNER_ALL, 1.5f);
	MainView.HSplitTop(9.0f, nullptr, &MainView);
	CUIRect Header, Title, Close;
	MainView.HSplitTop(34.0f, &Header, &MainView);
	Header.VSplitRight(90.0f, &Title, &Close);
	Ui()->DoLabel(&Title, Localize("Cheat"), 22.0f, TEXTALIGN_ML);
	static CButtonContainer s_Close;
	if(DoButton_Menu(&s_Close, Localize("Close"), 0, &Close, BUTTONFLAG_LEFT, nullptr, IGraphics::CORNER_ALL, 7.0f, 0.0f, Accent))
	{
		SetActive(false);
		return;
	}
	MainView.HSplitTop(10.0f, nullptr, &MainView);
	CUIRect Tabs, AimTab, VisualsTab;
	MainView.HSplitTop(34.0f, &Tabs, &MainView);
	Tabs.VSplitMid(&AimTab, &VisualsTab, 8.0f);
	static CButtonContainer s_AimTab, s_VisualsTab;
	if(DoButton_MenuTab(&s_AimTab, Localize("Aim"), m_AssistTab == 0, &AimTab, IGraphics::CORNER_ALL, nullptr, &Inactive, &Accent, &Hover, 7.0f))
		m_AssistTab = 0;
	if(DoButton_MenuTab(&s_VisualsTab, Localize("Visuals"), m_AssistTab == 1, &VisualsTab, IGraphics::CORNER_ALL, nullptr, &Inactive, &Accent, &Hover, 7.0f))
		m_AssistTab = 1;
	MainView.HSplitTop(12.0f, nullptr, &MainView);

	static CScrollRegion s_aScroll[2];
	auto &Scroll = s_aScroll[m_AssistTab];
	CScrollRegionParams Params;
	Params.m_ScrollUnit = 96.0f;
	Scroll.Begin(&MainView, &Params);
	CUIRect Left, Right;
	const bool TwoColumns = MainView.w >= 520.0f;
	if(TwoColumns)
		MainView.VSplitMid(&Left, &Right, 20.0f);
	else
		Left = MainView;

	auto Row = [&](CUIRect &View, float Height = 32.0f) {
		CUIRect Result;
		View.HSplitTop(Height, &Result, &View);
		Scroll.AddRect(Result);
		return Result;
	};
	auto Heading = [&](CUIRect &View, const char *pLabel) {
		CUIRect Label = Row(View, 36.0f);
		TextRender()->TextColor(Accent);
		Ui()->DoLabel(&Label, pLabel, 18.0f, TEXTALIGN_ML);
		TextRender()->TextColor(1.0f, 1.0f, 1.0f, 1.0f);
	};
	auto Checkbox = [&](CUIRect &View, int *pValue, const char *pLabel) {
		CUIRect Button = Row(View);
		if(DoButton_CheckBox(pValue, pLabel, *pValue, &Button))
			*pValue ^= 1;
	};
	auto Slider = [&](CUIRect &View, int *pValue, const char *pLabel, int Min, int Max) {
		CUIRect Button = Row(View);
		Ui()->DoScrollbarOption(pValue, pValue, &Button, pLabel, Min, Max);
	};
	auto Note = [&](CUIRect &View, const char *pText) {
		CUIRect Label = Row(View, 24.0f);
		Ui()->DoLabel(&Label, pText, 12.0f, TEXTALIGN_ML);
	};
	auto Color = [&](CUIRect &View, CButtonContainer *pId, const char *pLabel, unsigned *pValue, unsigned Default) {
		const float Top = View.y;
		DoLine_ColorPicker(pId, 30.0f, 14.0f, 8.0f, &View, pLabel, pValue,
			color_cast<ColorRGBA>(ColorHSLA(Default, true)), false, nullptr, true);
		CUIRect Area = View;
		Area.y = Top;
		Area.h = View.y - Top;
		Scroll.AddRect(Area);
	};

	if(m_AssistTab == 0)
	{
		Heading(Left, Localize("Aim assistance"));
		Checkbox(Left, &g_Config.m_ClAimEnabled, Localize("Enable aim assistance"));
		Checkbox(Left, &g_Config.m_ClAimFire, Localize("Assist while firing"));
		Checkbox(Left, &g_Config.m_ClAimHook, Localize("Assist on hook launch"));
		Checkbox(Left, &g_Config.m_ClAimPrediction, Localize("Predict target movement"));
		Slider(Left, &g_Config.m_ClAimFov, Localize("FOV (degrees)"), 1, 180);
		Slider(Left, &g_Config.m_ClAimRange, Localize("Aim range"), 50, 2000);
		Note(Left, Localize("Fire / launch hook to activate aim."));
		if(!TwoColumns)
			Right = Left;
		Heading(Right, Localize("Auto hammer 360"));
		Checkbox(Right, &g_Config.m_ClAutoHammer, Localize("Enable auto hammer"));
		Checkbox(Right, &g_Config.m_ClHammerAutoSwitch, Localize("Auto equip hammer"));
		Slider(Right, &g_Config.m_ClHammerRadius, Localize("Hammer radius"), 5, 63);
		Note(Right, Localize("Aims and swings in all directions."));
		Note(Right, Localize("Server reach and reload still apply."));
		Note(Right, Localize("Disabled while frozen or in menus."));
	}
	else
	{
		Heading(Left, Localize("Visuals"));
		Checkbox(Left, &g_Config.m_ClAssistVisuals, Localize("Enable visuals"));
		Checkbox(Left, &g_Config.m_ClAimShowFov, Localize("Show FOV cone"));
		Checkbox(Left, &g_Config.m_ClHammerShowRadius, Localize("Show hammer radius"));
		Checkbox(Left, &g_Config.m_ClAssistShowTargets, Localize("Highlight selected target"));
		Checkbox(Left, &g_Config.m_ClAssistBoxes, Localize("Player boxes"));
		Checkbox(Left, &g_Config.m_ClAssistLines, Localize("Lines to players"));
		static CButtonContainer s_FovColor, s_HammerColor, s_TargetColor, s_AccentColor, s_BackgroundColor;
		Color(Left, &s_FovColor, Localize("FOV color"), &g_Config.m_ClAimColor, DefaultConfig::ClAimColor);
		Color(Left, &s_HammerColor, Localize("Hammer color"), &g_Config.m_ClHammerColor, DefaultConfig::ClHammerColor);
		Color(Left, &s_TargetColor, Localize("Marker color"), &g_Config.m_ClAssistTargetColor, DefaultConfig::ClAssistTargetColor);
		if(!TwoColumns)
			Right = Left;
		Heading(Right, Localize("Menu colors"));
		Color(Right, &s_AccentColor, Localize("Accent color"), &g_Config.m_ClAssistAccentColor, DefaultConfig::ClAssistAccentColor);
		Color(Right, &s_BackgroundColor, Localize("Background color"), &g_Config.m_ClAssistBackgroundColor, DefaultConfig::ClAssistBackgroundColor);
		CUIRect Reset = Row(Right);
		static CButtonContainer s_ResetColors;
		if(DoButton_Menu(&s_ResetColors, Localize("Reset colors"), 0, &Reset))
		{
			g_Config.m_ClAimColor = DefaultConfig::ClAimColor;
			g_Config.m_ClHammerColor = DefaultConfig::ClHammerColor;
			g_Config.m_ClAssistTargetColor = DefaultConfig::ClAssistTargetColor;
			g_Config.m_ClAssistAccentColor = DefaultConfig::ClAssistAccentColor;
			g_Config.m_ClAssistBackgroundColor = DefaultConfig::ClAssistBackgroundColor;
		}
		Note(Right, Localize("Tap a color to edit hue and opacity."));
		Note(Right, Localize("Settings saved when closing menu."));
	}
	Scroll.End();
}
