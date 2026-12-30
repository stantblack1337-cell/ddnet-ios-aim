#include "menus.h"

#include <engine/shared/config.h>
#include <game/client/gameclient.h>
#include <game/client/ui.h>
#include <game/client/ui_scrollregion.h>
#include <game/localization.h>

#include <algorithm>
#include <cmath>

void CMenus::OnConsoleInit()
{
	Console()->Register("+assist_menu", "", CFGFLAG_CLIENT, [](IConsole::IResult *pResult, void *pUserData) {
		if(!pResult->GetInteger(0))
			return;
		auto *pMenus = static_cast<CMenus *>(pUserData);
		if(pMenus->IsActive() && pMenus->m_AssistQuickMenu)
			pMenus->SetActive(false);
		else
		{
			pMenus->m_AssistQuickMenu = true;
			pMenus->SetActive(true);
		}
	}, this, "Toggle the control menu");
	Console()->Register("assist_menu", "?i[page]", CFGFLAG_CLIENT, [](IConsole::IResult *pResult, void *pUserData) {
		auto *pMenus = static_cast<CMenus *>(pUserData);
		pMenus->m_AssistTab = pResult->NumArguments() ? std::clamp(pResult->GetInteger(0), 0, 4) : 0;
		if(pMenus->m_Popup == POPUP_LANGUAGE)
			pMenus->m_Popup = POPUP_NONE;
		pMenus->m_AssistQuickMenu = true;
		pMenus->SetActive(true);
	}, this, "Open control menu: 0 aim, 1 laser, 2 hammer, 3 movement, 4 visuals");
}

void CMenus::RenderSettingsAim(CUIRect MainView)
{
	const ColorRGBA Background = color_cast<ColorRGBA>(ColorHSLA(g_Config.m_ClAssistBackgroundColor, true));
	const ColorRGBA Accent = color_cast<ColorRGBA>(ColorHSLA(g_Config.m_ClAssistAccentColor, true));
	const ColorRGBA Panel(0.105f, 0.12f, 0.145f, 1.0f);
	const ColorRGBA Rule(0.17f, 0.19f, 0.225f, 1.0f);
	const ColorRGBA Muted(0.55f, 0.59f, 0.66f, 1.0f);
	const ColorRGBA White(0.91f, 0.93f, 0.96f, 1.0f);
	const char *apPages[] = {Localize("Aim"), Localize("Laser"), Localize("Hammer"), Localize("Movement"), Localize("Visuals")};
	m_AssistTab = std::clamp(m_AssistTab, 0, 4);
	MainView.Draw(Background, IGraphics::CORNER_ALL, 6.0f);
	MainView.Margin(16.0f, &MainView);

	CUIRect Header, Brand, Close, Status;
	MainView.HSplitTop(36.0f, &Header, &MainView);
	Header.VSplitRight(36.0f, &Brand, &Close);
	Brand.VSplitRight(108.0f, &Brand, &Status);
	Ui()->DoLabel(&Brand, MainView.w < 440.0f ? "DDNET" : "DDNET  /  CONTROL", 17.0f, TEXTALIGN_ML);
	TextRender()->TextColor(Client()->State() == IClient::STATE_ONLINE ? Accent : Muted);
	Ui()->DoLabel(&Status, Client()->State() == IClient::STATE_ONLINE ? "ONLINE" : "OFFLINE", 11.0f, TEXTALIGN_MC);
	TextRender()->TextColor(White);
	static CButtonContainer s_Close;
	if(DoButton_Menu(&s_Close, "×", 0, &Close, BUTTONFLAG_LEFT, nullptr, IGraphics::CORNER_ALL, 4.0f, 0.0f, Panel))
	{
		SetActive(false);
		return;
	}
	MainView.HSplitTop(12.0f, nullptr, &MainView);
	CUIRect Divider;
	MainView.HSplitTop(1.0f, &Divider, &MainView);
	Divider.Draw(Rule, IGraphics::CORNER_NONE, 0.0f);
	MainView.HSplitTop(16.0f, nullptr, &MainView);

	static CButtonContainer s_aNavigation[5];
	const bool Sidebar = MainView.w >= 620.0f;
	CUIRect Navigation;
	if(Sidebar)
	{
		MainView.VSplitLeft(154.0f, &Navigation, &MainView);
		MainView.VSplitLeft(18.0f, nullptr, &MainView);
	}
	else
	{
		MainView.HSplitTop(34.0f, &Navigation, &MainView);
		MainView.HSplitTop(14.0f, nullptr, &MainView);
	}
	for(int Page = 0; Page < 5; ++Page)
	{
		CUIRect Button;
		if(Sidebar)
		{
			Navigation.HSplitTop(42.0f, &Button, &Navigation);
			Navigation.HSplitTop(6.0f, nullptr, &Navigation);
		}
		else
			Navigation.VSplitLeft(Navigation.w / (5 - Page), &Button, &Navigation);
		const bool Selected = m_AssistTab == Page;
		if(Ui()->DoButtonLogic(&s_aNavigation[Page], Selected, &Button, BUTTONFLAG_LEFT))
			m_AssistTab = Page;
		const bool Hover = Ui()->HotItem() == &s_aNavigation[Page];
		Button.Draw(Selected ? Accent.WithAlpha(0.13f) : (Hover ? Panel : Background), IGraphics::CORNER_ALL, 4.0f);
		CUIRect Text = Button;
		Text.VMargin(Sidebar ? 12.0f : 3.0f, &Text);
		if(Selected && Sidebar)
		{
			CUIRect Mark = Button;
			Mark.w = 2.0f;
			Mark.HMargin(10.0f, &Mark);
			Mark.Draw(Accent, IGraphics::CORNER_ALL, 1.0f);
		}
		TextRender()->TextColor(Selected ? White : Muted);
		Ui()->DoLabel(&Text, apPages[Page], Sidebar ? 14.0f : 11.0f, Sidebar ? TEXTALIGN_ML : TEXTALIGN_MC);
	}
	TextRender()->TextColor(White);

	CUIRect PageTitle;
	MainView.HSplitTop(30.0f, &PageTitle, &MainView);
	Ui()->DoLabel(&PageTitle, apPages[m_AssistTab], 20.0f, TEXTALIGN_ML);
	MainView.HSplitTop(10.0f, nullptr, &MainView);
	static CScrollRegion s_aScroll[5];
	auto &Scroll = s_aScroll[m_AssistTab];
	CScrollRegionParams Params;
	Params.m_ScrollUnit = 84.0f;
	Scroll.Begin(&MainView, &Params);
	CUIRect Left, Right;
	const bool Columns = MainView.w >= 570.0f;
	if(Columns)
		MainView.VSplitMid(&Left, &Right, 14.0f);
	else
		Left = MainView;
	auto Card = [&](CUIRect &Column, const char *pTitle, float Height) {
		CUIRect Rect;
		Column.HSplitTop(Height, &Rect, &Column);
		Column.HSplitTop(12.0f, nullptr, &Column);
		Scroll.AddRect(Rect);
		Rect.Draw(Panel, IGraphics::CORNER_ALL, 5.0f);
		Rect.Margin(14.0f, &Rect);
		CUIRect Title;
		Rect.HSplitTop(28.0f, &Title, &Rect);
		TextRender()->TextColor(Muted);
		Ui()->DoLabel(&Title, pTitle, 11.0f, TEXTALIGN_ML);
		TextRender()->TextColor(White);
		return Rect;
	};
	auto Toggle = [&](CUIRect &View, int *pValue, const char *pLabel) {
		CUIRect Row, Label, Switch;
		View.HSplitTop(40.0f, &Row, &View);
		if(Ui()->DoButtonLogic(pValue, *pValue, &Row, BUTTONFLAG_LEFT))
			*pValue ^= 1;
		Row.VSplitRight(44.0f, &Label, &Switch);
		Switch.HMargin(9.0f, &Switch);
		Switch.Draw(*pValue ? Accent : ColorRGBA(0.23f, 0.26f, 0.31f, 1.0f), IGraphics::CORNER_ALL, 11.0f);
		CUIRect Knob = Switch;
		Knob.w = Knob.h = 14.0f;
		Knob.x = *pValue ? Switch.x + Switch.w - 18.0f : Switch.x + 4.0f;
		Knob.y = Switch.y + 4.0f;
		Knob.Draw(White, IGraphics::CORNER_ALL, 7.0f);
		SLabelProperties Properties;
		Properties.m_MaxWidth = Label.w - 8.0f;
		Ui()->DoLabel(&Label, pLabel, 13.0f, TEXTALIGN_ML, Properties);
	};
	auto Slider = [&](CUIRect &View, int *pValue, const char *pLabel, int Min, int Max, const char *pUnit = "") {
		CUIRect Row, Label, Number, Track;
		View.HSplitTop(58.0f, &Row, &View);
		Row.HSplitTop(24.0f, &Label, &Track);
		Label.VSplitRight(66.0f, &Label, &Number);
		Ui()->DoLabel(&Label, pLabel, 13.0f, TEXTALIGN_ML);
		char aValue[40];
		str_format(aValue, sizeof(aValue), "%d%s", *pValue, pUnit);
		TextRender()->TextColor(Accent);
		Ui()->DoLabel(&Number, aValue, 13.0f, TEXTALIGN_MR);
		TextRender()->TextColor(White);
		Track.HMargin(7.0f, &Track);
		const float Value = Ui()->DoScrollbarH(pValue, &Track, static_cast<float>(*pValue - Min) / (Max - Min), &Accent);
		*pValue = std::clamp(static_cast<int>(std::round(Min + Value * (Max - Min))), Min, Max);
	};
	auto Hint = [&](CUIRect &View, const char *pText) {
		CUIRect Row;
		View.HSplitTop(25.0f, &Row, &View);
		TextRender()->TextColor(Muted);
		SLabelProperties Properties;
		Properties.m_MaxWidth = Row.w;
		Ui()->DoLabel(&Row, pText, 11.0f, TEXTALIGN_ML, Properties);
		TextRender()->TextColor(White);
	};
	auto NextColumn = [&]() { if(!Columns) Right = Left; };
	auto Color = [&](CUIRect &View, CButtonContainer *pId, const char *pLabel, unsigned *pValue, unsigned Default) {
		DoLine_ColorPicker(pId, 32.0f, 13.0f, 8.0f, &View, pLabel, pValue, color_cast<ColorRGBA>(ColorHSLA(Default, true)), false, nullptr, true);
	};
	if(m_AssistTab == 0)
	{
		auto A = Card(Left, Localize("TARGETING"), 256.0f);
		Toggle(A, &g_Config.m_ClAimEnabled, Localize("Enable aim assistance"));
		Toggle(A, &g_Config.m_ClAimFire, Localize("Assist while firing"));
		Toggle(A, &g_Config.m_ClAimHook, Localize("Assist on hook launch"));
		Toggle(A, &g_Config.m_ClAimPrediction, Localize("Predict target movement"));
		Hint(A, Localize("Laser uses its own settings."));
		NextColumn();
		auto B = Card(Right, Localize("LIMITS"), 230.0f);
		Slider(B, &g_Config.m_ClAimFov, Localize("FOV"), 1, 180, "°");
		Slider(B, &g_Config.m_ClAimRange, Localize("Aim range"), 50, 2000);
		Hint(B, Localize("Hold fire or launch hook."));
	}
	else if(m_AssistTab == 1)
	{
		auto A = Card(Left, Localize("LASER TARGETING"), 228.0f);
		Toggle(A, &g_Config.m_ClLaserAim, Localize("Silent laser aim"));
		Toggle(A, &g_Config.m_ClLaserPrediction, Localize("One-tick target prediction"));
		Toggle(A, &g_Config.m_ClLaserShowFov, Localize("Show laser FOV"));
		Hint(A, Localize("Manual fire. Crosshair stays manual."));
		NextColumn();
		auto B = Card(Right, Localize("LASER LIMITS"), 230.0f);
		Slider(B, &g_Config.m_ClLaserFov, Localize("Laser FOV"), 1, 360, "°");
		Slider(B, &g_Config.m_ClLaserRange, Localize("Laser range"), 50, 2000);
		Hint(B, Localize("Server reach and walls still apply."));
	}
	else if(m_AssistTab == 2)
	{
		auto A = Card(Left, Localize("AUTO HAMMER"), 228.0f);
		Toggle(A, &g_Config.m_ClAutoHammer, Localize("Enable auto hammer"));
		Toggle(A, &g_Config.m_ClHammerAutoSwitch, Localize("Auto equip hammer"));
		Toggle(A, &g_Config.m_ClHammerShowRadius, Localize("Show activation zone"));
		Hint(A, Localize("Direction follows your manual aim."));
		NextColumn();
		auto B = Card(Right, Localize("HAMMER ZONE"), 230.0f);
		Slider(B, &g_Config.m_ClHammerFov, Localize("Sector angle"), 1, 360, "°");
		Slider(B, &g_Config.m_ClHammerRadius, Localize("Hammer radius"), 5, 63);
		Hint(B, Localize("360° selects every direction."));
	}
	else if(m_AssistTab == 3)
	{
		auto A = Card(Left, Localize("AVOID FREEZE"), 302.0f);
		Toggle(A, &g_Config.m_ClAvoidFreeze, Localize("Enable avoid freeze"));
		Toggle(A, &g_Config.m_ClAvoidFreezeMode, Localize("Allow counter-steering"));
		Toggle(A, &g_Config.m_ClAvoidFreezeJump, Localize("Allow automatic jump"));
		Toggle(A, &g_Config.m_ClAvoidFreezeHook, Localize("Work while hooking"));
		Toggle(A, &g_Config.m_ClAvoidFreezePath, Localize("Show prediction path"));
		Hint(A, Localize("Ordinary movement inputs only."));
		NextColumn();
		auto B = Card(Right, Localize("PREDICTION"), 250.0f);
		Slider(B, &g_Config.m_ClAvoidFreezeLookahead, Localize("Lookahead"), 40, 240, " ms");
		Slider(B, &g_Config.m_ClAvoidFreezeMargin, Localize("Safety margin"), 0, 10);
		Hint(B, Localize("Brake mode is used by default."));
		Hint(B, Localize("Cannot rescue every falling path."));
	}
	else
	{
		auto A = Card(Left, Localize("OVERLAYS"), 302.0f);
		Toggle(A, &g_Config.m_ClAssistVisuals, Localize("Enable visuals"));
		Toggle(A, &g_Config.m_ClAimShowFov, Localize("Show FOV cone"));
		Toggle(A, &g_Config.m_ClAssistShowTargets, Localize("Highlight selected target"));
		Toggle(A, &g_Config.m_ClAssistBoxes, Localize("Player boxes"));
		Toggle(A, &g_Config.m_ClAssistLines, Localize("Lines to players"));
		NextColumn();
		auto B = Card(Right, Localize("COLORS"), 394.0f);
		static CButtonContainer s_aColors[7];
		Color(B, &s_aColors[0], Localize("FOV color"), &g_Config.m_ClAimColor, DefaultConfig::ClAimColor);
		Color(B, &s_aColors[1], Localize("Laser color"), &g_Config.m_ClLaserColor, DefaultConfig::ClLaserColor);
		Color(B, &s_aColors[2], Localize("Hammer color"), &g_Config.m_ClHammerColor, DefaultConfig::ClHammerColor);
		Color(B, &s_aColors[3], Localize("Marker color"), &g_Config.m_ClAssistTargetColor, DefaultConfig::ClAssistTargetColor);
		Color(B, &s_aColors[4], Localize("Accent color"), &g_Config.m_ClAssistAccentColor, DefaultConfig::ClAssistAccentColor);
		Color(B, &s_aColors[5], Localize("Background color"), &g_Config.m_ClAssistBackgroundColor, DefaultConfig::ClAssistBackgroundColor);
		Color(B, &s_aColors[6], Localize("Prediction color"), &g_Config.m_ClAvoidFreezeColor, DefaultConfig::ClAvoidFreezeColor);
		CUIRect Reset;
		B.HSplitTop(32.0f, &Reset, &B);
		static CButtonContainer s_Reset;
		if(DoButton_Menu(&s_Reset, Localize("Reset colors"), 0, &Reset))
		{
			g_Config.m_ClAimColor = DefaultConfig::ClAimColor;
			g_Config.m_ClLaserColor = DefaultConfig::ClLaserColor;
			g_Config.m_ClHammerColor = DefaultConfig::ClHammerColor;
			g_Config.m_ClAssistTargetColor = DefaultConfig::ClAssistTargetColor;
			g_Config.m_ClAssistAccentColor = DefaultConfig::ClAssistAccentColor;
			g_Config.m_ClAssistBackgroundColor = DefaultConfig::ClAssistBackgroundColor;
			g_Config.m_ClAvoidFreezeColor = DefaultConfig::ClAvoidFreezeColor;
		}
	}
	Scroll.End();
	TextRender()->TextColor(ColorRGBA(1.0f, 1.0f, 1.0f, 1.0f));
}
