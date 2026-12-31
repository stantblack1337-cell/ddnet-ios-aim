#include "menus.h"
#include "assist_bindings.h"
#include "hook_effects.h"

#include <engine/config.h>
#include <engine/shared/config.h>
#include <game/client/gameclient.h>
#include <game/client/ui.h>
#include <game/client/ui_scrollregion.h>
#include <game/localization.h>

#include <algorithm>
#include <cmath>
#include <map>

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
	}, this, "Toggle compact function menu");
	Console()->Register("assist_menu", "?i[page]", CFGFLAG_CLIENT | CFGFLAG_STORE, [](IConsole::IResult *pResult, void *pUserData) {
		auto *pMenus = static_cast<CMenus *>(pUserData);
		pMenus->m_AssistTab = pResult->NumArguments() ? std::clamp(pResult->GetInteger(0), 0, 3) : 0;
		if(pMenus->m_Popup == POPUP_LANGUAGE)
			pMenus->m_Popup = POPUP_NONE;
		pMenus->m_AssistQuickMenu = true;
		pMenus->SetActive(true);
	}, this, "Open menu: 0 aim, 1 movement, 2 visuals, 3 interface");
	struct SCallback { CMenus *m_pMenus; int m_Id; };
	static std::array<SCallback, AssistBindings::COUNT> s_aCallbacks;
	for(int Id = 1; Id < AssistBindings::COUNT; ++Id)
	{
		s_aCallbacks[Id] = {this, Id};
		Console()->Register(AssistBindings::Buttons[Id].m_pCommand, "", CFGFLAG_CLIENT | CFGFLAG_STORE, [](IConsole::IResult *pResult, void *pUserData) {
			if(!pResult->GetInteger(0))
				return;
			auto *pCallback = static_cast<SCallback *>(pUserData);
			if(AssistBindings::Toggle(pCallback->m_Id, g_Config) && !pCallback->m_pMenus->ConfigManager()->Save())
				pCallback->m_pMenus->Console()->Print(IConsole::OUTPUT_LEVEL_STANDARD, "config", "Could not save function button state");
		}, &s_aCallbacks[Id], "Toggle this function once per press");
	}
}

void CMenus::RenderSettingsAim(CUIRect MainView)
{
	const ColorRGBA Background = color_cast<ColorRGBA>(ColorHSLA(g_Config.m_ClAssistBackgroundColor, true));
	const ColorRGBA Accent = color_cast<ColorRGBA>(ColorHSLA(g_Config.m_ClAssistAccentColor, true));
	const ColorRGBA Surface(0.095f, 0.09f, 0.13f, 0.94f), Raised(0.15f, 0.14f, 0.205f, 1.0f);
	const ColorRGBA Border(0.20f, 0.19f, 0.28f, 0.8f), Muted(0.55f, 0.55f, 0.60f, 1.0f), White(0.90f, 0.90f, 0.93f, 1.0f);
	struct STextRestore
	{
		ITextRender *m_pRender;
		ColorRGBA m_Color, m_Outline;
		~STextRestore() { m_pRender->TextColor(m_Color); m_pRender->TextOutlineColor(m_Outline); }
	} Restore{TextRender(), TextRender()->GetTextColor(), TextRender()->GetTextOutlineColor()};
	TextRender()->TextOutlineColor(ColorRGBA(0, 0, 0, 0));
	TextRender()->TextColor(White);
	auto Text = [&](const CUIRect &Rect, const char *pText, float Size, ColorRGBA Color, int Align = TEXTALIGN_ML) {
		TextRender()->TextColor(Color);
		SLabelProperties Properties;
		Properties.m_MaxWidth = Rect.w;
		Ui()->DoLabel(&Rect, pText, Size, Align, Properties);
		TextRender()->TextColor(White);
	};
	auto Icon = [&](const CUIRect &Rect, const char *pIcon, float Size, ColorRGBA Color) {
		TextRender()->SetFontPreset(EFontPreset::ICON_FONT);
		Text(Rect, pIcon, Size, Color, TEXTALIGN_MC);
		TextRender()->SetFontPreset(EFontPreset::DEFAULT_FONT);
	};
	auto Line = [&](CUIRect Rect) { Rect.h = 1.0f; Rect.Draw(Border, IGraphics::CORNER_NONE, 0.0f); };
	MainView.Draw(Background, IGraphics::CORNER_ALL, 8.0f);
	if(g_Config.m_ClAssistParticles)
	{
		for(int Index = 0; Index < 28; ++Index)
		{
			const float Phase = Client()->LocalTime() * 0.025f;
			CUIRect Dot{MainView.x + 12.0f + std::fmod(Index * 0.618034f, 1.0f) * (MainView.w - 24.0f),
				MainView.y + 8.0f + std::fmod(Index * 0.381966f + Phase, 1.0f) * (MainView.h - 16.0f), 1.5f, 1.5f};
			Dot.Draw(Accent.WithAlpha(0.08f), IGraphics::CORNER_ALL, 0.75f);
		}
	}
	CUIRect AccentLine = MainView;
	AccentLine.h = 1.0f;
	AccentLine.VMargin(10.0f, &AccentLine);
	AccentLine.Draw(Accent.WithAlpha(0.85f), IGraphics::CORNER_NONE, 0.0f);
	MainView.Margin(16.0f, &MainView);
	CUIRect Header, Brand, Close, Status;
	MainView.HSplitTop(30.0f, &Header, &MainView);
	Header.VSplitRight(25.0f, &Brand, &Close);
	Brand.VSplitRight(86.0f, &Brand, &Status);
	CUIRect Logo, Name, Product, Title, Subtitle;
	Brand.VSplitLeft(27.0f, &Logo, &Brand);
	Logo.HMargin(3.0f, &Logo);
	Logo.Draw(Accent.WithAlpha(0.9f), IGraphics::CORNER_ALL, 6.0f);
	Icon(Logo, "\xef\x81\xad", 14.0f, White);
	Brand.VSplitLeft(8.0f, nullptr, &Brand);
	Brand.VSplitLeft(std::min(124.0f, Brand.w), &Name, &Product);
	Name.HSplitMid(&Title, &Subtitle);
	Text(Title, "Crimson Client", 12.5f, White);
	Text(Subtitle, Localize("Control center", "Compact menu"), 8.0f, Muted);
	if(Product.w > 40.0f) Text(Product, "04 / iOS", 9.0f, Accent);
	Text(Status, Client()->State() == IClient::STATE_ONLINE ? "ONLINE" : "OFFLINE", 9.0f, Muted, TEXTALIGN_MC);
	static CButtonContainer s_Close;
	if(Ui()->DoButtonLogic(&s_Close, 0, &Close, BUTTONFLAG_LEFT))
	{
		SetActive(false);
		return;
	}
	if(Ui()->HotItem() == &s_Close)
		Close.Draw(Raised, IGraphics::CORNER_ALL, 3.0f);
	Text(Close, "×", 19.0f, Muted, TEXTALIGN_MC);
	MainView.HSplitTop(5.0f, nullptr, &MainView);
	Line(MainView);
	MainView.HSplitTop(8.0f, nullptr, &MainView);
	const char *apPages[] = {Localize("Aim", "Compact navigation"), Localize("Movement", "Compact navigation"), Localize("Visuals", "Compact navigation"), Localize("Interface", "Compact navigation")};
	const char *apIcons[] = {"\xef\x81\x9b", "\xef\x82\xb2", "\xef\x81\xae", "\xef\x87\x9e"};
	CUIRect Rail;
	MainView.VSplitLeft(43.0f, &Rail, &MainView);
	MainView.VSplitLeft(12.0f, nullptr, &MainView);
	Rail.Draw(Surface, IGraphics::CORNER_ALL, 6.0f);
	Rail.Margin(4.0f, &Rail);
	static CButtonContainer s_aTabs[4];
	m_AssistTab = std::clamp(m_AssistTab, 0, 3);
	for(int Page = 0; Page < 4; ++Page)
	{
		CUIRect Button;
		Rail.HSplitTop(37.0f, &Button, &Rail);
		Rail.HSplitTop(5.0f, nullptr, &Rail);
		if(Ui()->DoButtonLogic(&s_aTabs[Page], m_AssistTab == Page, &Button, BUTTONFLAG_LEFT)) m_AssistTab = Page;
		const bool Selected = m_AssistTab == Page;
		Button.Draw(Selected ? Accent.WithAlpha(0.16f) : Raised.WithAlpha(Ui()->HotItem() == &s_aTabs[Page] ? 0.65f : 0.0f), IGraphics::CORNER_ALL, 5.0f);
		if(Selected)
		{
			CUIRect Mark{Button.x - 3.0f, Button.y + 10.0f, 2.0f, Button.h - 20.0f};
			Mark.Draw(Accent, IGraphics::CORNER_ALL, 1.0f);
		}
		Icon(Button, apIcons[Page], 13.0f, Selected ? Accent : Muted);
		if(Ui()->HotItem() == &s_aTabs[Page]) GameClient()->m_Tooltips.DoToolTip(&s_aTabs[Page], &Button, apPages[Page]);
	}
	CUIRect PageTitle;
	MainView.HSplitTop(27.0f, &PageTitle, &MainView);
	Text(PageTitle, apPages[m_AssistTab], 13.0f, White);
	MainView.HSplitTop(7.0f, nullptr, &MainView);
	CUIRect Footer;
	MainView.HSplitBottom(22.0f, &MainView, &Footer);
	MainView.HSplitBottom(7.0f, &MainView, nullptr);
	Line(Footer);
	Footer.y += 5.0f;
	const float StatusWidth = std::min(54.0f, Footer.w / (AssistBindings::COUNT - 1));
	for(int Id = 1; Id < AssistBindings::COUNT; ++Id)
	{
		CUIRect State;
		Footer.VSplitLeft(std::min(StatusWidth, Footer.w), &State, &Footer);
		Text(State, AssistBindings::Buttons[Id].m_pLabel, 8.5f, AssistBindings::Active(Id, g_Config) ? Accent : Muted);
	}
	if(Footer.w > 80.0f) Text(Footer, "CRIMSON / 04", 8.0f, Muted, TEXTALIGN_MR);
	static CScrollRegion s_aScroll[4];
	auto &Scroll = s_aScroll[m_AssistTab];
	CScrollRegionParams Params;
	Params.m_ScrollUnit = 80.0f;
	Params.m_ScrollbarThickness = 13.0f;
	Params.m_ScrollbarMargin = 4.0f;
	Params.m_RailBgColor = Raised;
	Params.m_SliderColor = Accent.WithAlpha(0.5f);
	Params.m_SliderColorHover = Accent;
	Params.m_SliderColorGrabbed = Accent;
	Scroll.Begin(&MainView, &Params);
	CUIRect Left = MainView, Right;
	const bool Columns = MainView.w >= 510.0f;
	if(Columns)
		MainView.VSplitMid(&Left, &Right, 12.0f);
	auto NextColumn = [&]() { if(!Columns) Right = Left; };
	auto Card = [&](CUIRect &Column, const char *pTitle, float Height) {
		CUIRect Rect;
		Column.HSplitTop(Height, &Rect, &Column);
		Column.HSplitTop(10.0f, nullptr, &Column);
		Scroll.AddRect(Rect);
		Rect.Draw(Border, IGraphics::CORNER_ALL, 6.0f);
		Rect.Margin(1.0f, &Rect);
		Rect.Draw(Surface, IGraphics::CORNER_ALL, 5.0f);
		Rect.Margin(12.0f, &Rect);
		CUIRect Title;
		Rect.HSplitTop(23.0f, &Title, &Rect);
		Text(Title, pTitle, 10.0f, Muted);
		return Rect;
	};
	auto Toggle = [&](CUIRect &View, int *pValue, const char *pLabel, const char *pTag = "") {
		CUIRect Row, Label, Switch, Tag;
		View.HSplitTop(28.0f, &Row, &View);
		if(Ui()->DoButtonLogic(pValue, *pValue, &Row, BUTTONFLAG_LEFT)) *pValue = !*pValue;
		Row.VSplitRight(25.0f, &Label, &Switch);
		Switch.HMargin(7.0f, &Switch);
		Label.VSplitRight(8.0f, &Label, nullptr);
		if(pTag[0])
		{
			Label.VSplitRight(34.0f, &Label, &Tag);
			Text(Tag, pTag, 7.5f, Muted, TEXTALIGN_MR);
		}
		Text(Label, pLabel, 11.0f, White);
		static std::map<const int *, float> s_Animations;
		auto [Iter, Inserted] = s_Animations.try_emplace(pValue, static_cast<float>(*pValue != 0));
		(void)Inserted;
		float &Value = Iter->second;
		Value += (static_cast<float>(*pValue != 0) - Value) * (1.0f - std::exp(-std::clamp(Client()->RenderFrameTime(), 0.0f, 0.1f) * 18.0f));
		Switch.Draw(ColorRGBA(mix(Raised.r, Accent.r, Value), mix(Raised.g, Accent.g, Value), mix(Raised.b, Accent.b, Value), 1.0f), IGraphics::CORNER_ALL, 7.0f);
		CUIRect Knob{Switch.x + 2.0f + Value * 11.0f, Switch.y + 2.0f, 10.0f, 10.0f};
		Knob.Draw(White, IGraphics::CORNER_ALL, 5.0f);
	};
	auto Slider = [&](CUIRect &View, int *pValue, const char *pLabel, int Min, int Max, const char *pUnit = "") {
		CUIRect Row, Label, Number, Track;
		View.HSplitTop(48.0f, &Row, &View);
		Row.HSplitTop(21.0f, &Label, &Track);
		Label.VSplitRight(61.0f, &Label, &Number);
		Number.Draw(Raised, IGraphics::CORNER_ALL, 3.0f);
		Text(Label, pLabel, 11.0f, White);
		char aValue[40];
		str_format(aValue, sizeof(aValue), "%d%s", *pValue, pUnit);
		Text(Number, aValue, 11.0f, Accent, TEXTALIGN_MC);
		const float Value = Ui()->DoScrollbarH(pValue, &Track, static_cast<float>(*pValue - Min) / (Max - Min), &Accent, false);
		*pValue = std::clamp(static_cast<int>(std::round(Min + Value * (Max - Min))), Min, Max);
		CUIRect Rail = Track;
		Rail.x += 4.0f; Rail.w -= 8.0f;
		Rail.y += Rail.h * 0.5f - 1.0f; Rail.h = 2.0f;
		Rail.Draw(Border, IGraphics::CORNER_ALL, 1.0f);
		CUIRect Fill = Rail; Fill.w *= Value;
		if(Fill.w > 0) Fill.Draw(Accent, IGraphics::CORNER_ALL, 1.0f);
		CUIRect Knob = {Rail.x + Rail.w * Value - 4.0f, Rail.y - 3.0f, 8.0f, 8.0f};
		Knob.Draw(White, IGraphics::CORNER_ALL, 3.0f);
	};
	auto Hint = [&](CUIRect &View, const char *pText) {
		CUIRect Row;
		View.HSplitTop(19.0f, &Row, &View);
		Text(Row, pText, 9.0f, Muted);
	};
	auto Choices = [&](CUIRect &View, int *pValue, const char *const *ppNames, int Count, CButtonContainer *pIds) {
		CUIRect Row;
		View.HSplitTop(27.0f, &Row, &View);
		View.HSplitTop(7.0f, nullptr, &View);
		bool Changed = false;
		for(int Index = 0; Index < Count; ++Index)
		{
			CUIRect Button;
			Row.VSplitLeft(Row.w / (Count - Index), &Button, &Row);
			Button.VMargin(1.5f, &Button);
			if(Ui()->DoButtonLogic(&pIds[Index], *pValue == Index, &Button, BUTTONFLAG_LEFT))
			{ *pValue = Index; Changed = true; }
			Button.Draw(*pValue == Index ? Accent.WithAlpha(0.15f) : Raised, IGraphics::CORNER_ALL, 2.0f);
			Text(Button, ppNames[Index], 10.0f, *pValue == Index ? Accent : Muted, TEXTALIGN_MC);
		}
		return Changed;
	};
	auto Color = [&](CUIRect &View, CButtonContainer *pId, const char *pLabel, unsigned *pValue, unsigned Default) {
		CUIRect Row, Label, Reset, Swatch;
		View.HSplitTop(32.0f, &Row, &View);
		Row.HMargin(5.0f, &Row);
		Row.VSplitRight(43.0f, &Label, &Reset);
		Label.VSplitRight(7.0f, &Label, nullptr);
		Label.VSplitRight(25.0f, &Label, &Swatch);
		Label.VSplitRight(8.0f, &Label, nullptr);
		Text(Label, pLabel, 11.0f, White);
		const ColorHSLA Hsla(*pValue, true);
		Swatch.Draw(color_cast<ColorRGBA>(Hsla), IGraphics::CORNER_ALL, 3.0f);
		if(Ui()->DoButtonLogic(pValue, 0, &Swatch, BUTTONFLAG_LEFT))
		{
			m_ColorPickerPopupContext.m_pHslaColor = pValue;
			m_ColorPickerPopupContext.m_HslaColor = Hsla;
			m_ColorPickerPopupContext.m_HsvaColor = color_cast<ColorHSVA>(Hsla);
			m_ColorPickerPopupContext.m_RgbaColor = color_cast<ColorRGBA>(m_ColorPickerPopupContext.m_HsvaColor);
			m_ColorPickerPopupContext.m_Alpha = true;
			Ui()->ShowPopupColorPicker(Ui()->MouseX(), Ui()->MouseY(), &m_ColorPickerPopupContext);
		}
		if(Ui()->DoButtonLogic(pId, 0, &Reset, BUTTONFLAG_LEFT)) *pValue = Default;
		Reset.Draw(Raised, IGraphics::CORNER_ALL, 3.0f);
		Text(Reset, Localize("Reset"), 9.0f, Muted, TEXTALIGN_MC);
	};
	if(m_AssistTab == 0)
	{
		auto A = Card(Left, Localize("FUNCTIONS", "Compact menu"), 190.0f);
		Toggle(A, &g_Config.m_ClAimFire, Localize("Fire aim", "Compact menu"), "FIRE");
		Toggle(A, &g_Config.m_ClAimHook, Localize("Hook aim", "Compact menu"), "HOOK");
		Toggle(A, &g_Config.m_ClLaserAim, Localize("Silent laser", "Compact menu"), "LSR");
		Toggle(A, &g_Config.m_ClAutoHammer, Localize("Auto hammer", "Compact menu"), "HMR");
		Hint(A, Localize("Each function is independent.", "Compact menu"));
		NextColumn();
		auto B = Card(Right, Localize("SHARED AIM PARAMETERS", "Compact menu"), 190.0f);
		Slider(B, &g_Config.m_ClAimFov, Localize("Field of view"), 1, 360, "°");
		Slider(B, &g_Config.m_ClAimRange, Localize("Maximum distance"), 50, 2000);
		Toggle(B, &g_Config.m_ClAimPrediction, Localize("Target prediction"));
		Hint(B, Localize("One FOV for fire, hook and laser.", "Compact menu"));
		CUIRect Bottom = Columns ? MainView : Right;
		if(Columns) Bottom.y += 200.0f;
		auto C = Card(Bottom, Localize("HAMMER ZONE", "Compact menu"), Columns ? 124.0f : 226.0f);
		if(Columns)
		{
			CUIRect Options, Angle, Radius;
			C.VSplitLeft(C.w * 0.34f, &Options, &C);
			C.VSplitLeft(12.0f, nullptr, &C);
			C.VSplitMid(&Angle, &Radius, 16.0f);
			Toggle(Options, &g_Config.m_ClHammerAutoSwitch, Localize("Equip automatically"));
			Toggle(Options, &g_Config.m_ClHammerShowRadius, Localize("Show activation zone"));
			Slider(Angle, &g_Config.m_ClHammerFov, Localize("Sector angle"), 1, 360, "°");
			Slider(Radius, &g_Config.m_ClHammerRadius, Localize("Activation radius"), 5, 63);
		}
		else
		{
			Toggle(C, &g_Config.m_ClHammerAutoSwitch, Localize("Equip automatically"));
			Toggle(C, &g_Config.m_ClHammerShowRadius, Localize("Show activation zone"));
			Slider(C, &g_Config.m_ClHammerFov, Localize("Sector angle"), 1, 360, "°");
			Slider(C, &g_Config.m_ClHammerRadius, Localize("Activation radius"), 5, 63);
		}
	}
	else if(m_AssistTab == 1)
	{
		auto A = Card(Left, Localize("AVOID FREEZE"), 312.0f);
		Toggle(A, &g_Config.m_ClAvoidFreeze, Localize("Avoid freeze"), "AF");
		Toggle(A, &g_Config.m_ClAvoidFreezeMode, Localize("Counter-steering"));
		Toggle(A, &g_Config.m_ClAvoidFreezeJump, Localize("Automatic jump"));
		Toggle(A, &g_Config.m_ClAvoidFreezeHook, Localize("While hooking"));
		Toggle(A, &g_Config.m_ClAvoidFreezeReleaseHook, Localize("Emergency hook release"));
		Toggle(A, &g_Config.m_ClAvoidFreezePath, Localize("Path comparison"));
		Toggle(A, &g_Config.m_ClAvoidFreezePvp, Localize("PvP braking", "Compact menu"));
		Toggle(A, &g_Config.m_ClAvoidFreezeRescueHook, Localize("Rescue hook", "Compact menu"));
		Hint(A, Localize("Ordinary movement inputs only."));
		NextColumn();
		auto B = Card(Right, Localize("RESPONSE PROFILE"), 100.0f);
		static CButtonContainer s_aPresets[3];
		const char *apProfiles[] = {Localize("Soft"), Localize("Balanced"), Localize("Rescue")};
		int Profile = -1;
		for(int Index = 0; Index < 3; ++Index)
			if(g_Config.m_ClAvoidFreezeLookahead == (Index == 0 ? 180 : Index == 1 ? 320 : 600) && g_Config.m_ClAvoidFreezeMargin == (Index == 0 ? 3 : Index == 1 ? 8 : 14) && g_Config.m_ClAvoidFreezeMode == (Index != 0) && g_Config.m_ClAvoidFreezeJump == (Index != 0) && g_Config.m_ClAvoidFreezeHook && g_Config.m_ClAvoidFreezeReleaseHook == (Index == 2) && g_Config.m_ClAvoidFreezeMinGain == (Index == 0 ? 2 : 1)) Profile = Index;
		if(Choices(B, &Profile, apProfiles, 3, s_aPresets))
		{
			g_Config.m_ClAvoidFreezeLookahead = Profile == 0 ? 180 : Profile == 1 ? 320 : 600;
			g_Config.m_ClAvoidFreezeMargin = Profile == 0 ? 3 : Profile == 1 ? 8 : 14;
			g_Config.m_ClAvoidFreezeMode = g_Config.m_ClAvoidFreezeJump = Profile != 0;
			g_Config.m_ClAvoidFreezeHook = 1;
			g_Config.m_ClAvoidFreezeReleaseHook = Profile == 2;
			g_Config.m_ClAvoidFreezeMinGain = Profile == 0 ? 2 : 1;
		}
		Hint(B, Localize("Start with Balanced, then fine-tune below."));
		auto C = Card(Right, Localize("FINE TUNING"), 252.0f);
		Slider(C, &g_Config.m_ClAvoidFreezeLookahead, Localize("Prediction horizon"), 80, 800, " ms");
		Slider(C, &g_Config.m_ClAvoidFreezeMargin, Localize("Safety margin"), 0, 24);
		Slider(C, &g_Config.m_ClAvoidFreezeMinGain, Localize("Minimum improvement"), 1, 6, " t");
		Slider(C, &g_Config.m_ClAvoidFreezeRescueTime, Localize("Rescue hold", "Compact menu"), 400, 2500, " ms");
	}
	else if(m_AssistTab == 2)
	{
		auto A = Card(Left, Localize("HOOK STYLE", "Compact menu"), 207.0f);
		static CButtonContainer s_aStyles[6];
		const char *apStyles[] = {Localize("Original"), Localize("Crimson"), Localize("Prism"), Localize("Pulse"), Localize("Nebula", "Compact menu"), Localize("Orbit", "Compact menu")};
		if(Choices(A, &g_Config.m_ClHookFxStyle, apStyles, 6, s_aStyles) && g_Config.m_ClHookFxStyle > 0) g_Config.m_ClAssistLastHookStyle = g_Config.m_ClHookFxStyle;
		CUIRect Preview;
		A.HSplitTop(58.0f, &Preview, &A);
		Preview.Draw(Background, IGraphics::CORNER_ALL, 3.0f);
		if(g_Config.m_ClHookFxStyle)
		{
			const auto Tint = HookEffects::ChainColor(color_cast<ColorRGBA>(ColorHSLA(g_Config.m_ClHookFxColor, true)), Client()->LocalTime(), g_Config.m_ClHookFxStyle, g_Config.m_ClHookFxSpeed);
			HookEffects::Render(Graphics(), vec2(Preview.x + 14, Preview.y + 26), vec2(Preview.x + Preview.w - 14, Preview.y + 12), Tint.WithMultipliedAlpha(g_Config.m_ClHookFxAlpha / 100.0f), Client()->LocalTime(), g_Config.m_ClHookFxStyle, g_Config.m_ClHookFxWidth, g_Config.m_ClHookFxSpeed);
		}
		Toggle(A, &g_Config.m_ClHookFxOthers, Localize("Other players"));
		static CButtonContainer s_HookColor;
		Color(A, &s_HookColor, Localize("Chain color"), &g_Config.m_ClHookFxColor, DefaultConfig::ClHookFxColor);
		NextColumn();
		auto B = Card(Right, Localize("ENERGY & MOTION"), 198.0f);
		Slider(B, &g_Config.m_ClHookFxWidth, Localize("Ribbon width"), 1, 10);
		Slider(B, &g_Config.m_ClHookFxSpeed, Localize("Animation speed"), 0, 200);
		Slider(B, &g_Config.m_ClHookFxAlpha, Localize("Effect opacity"), 0, 100, "%");
		CUIRect Bottom = Columns ? MainView : Right;
		if(Columns) Bottom.y += 208.0f;
		auto C = Card(Bottom, Localize("INDICATORS", "Compact menu"), Columns ? 160.0f : 295.0f);
		CUIRect D = C, E;
		if(Columns) C.VSplitMid(&D, &E, 18.0f);
		Toggle(D, &g_Config.m_ClAimShowFov, Localize("Shared aim FOV", "Compact menu"));
		Toggle(D, &g_Config.m_ClAssistShowTargets, Localize("Selected target"));
		Toggle(D, &g_Config.m_ClAssistVelocity, Localize("Velocity vector"));
		Toggle(D, &g_Config.m_ClAssistCrosshair, Localize("Precision reticle"));
		if(!Columns) E = D;
		Toggle(E, &g_Config.m_ClAssistBoxes, Localize("Player frames"));
		Toggle(E, &g_Config.m_ClAssistLines, Localize("Connection lines"));
		Toggle(E, &g_Config.m_ClHammerShowRadius, Localize("Show activation zone"));
		Toggle(E, &g_Config.m_ClAvoidFreezePath, Localize("Path comparison"));
	}
	else
	{
		auto A = Card(Left, Localize("ON-SCREEN BINDS", "Compact menu"), 176.0f);
		Toggle(A, &g_Config.m_ClAssistQuickBinds, Localize("Show compact buttons", "Compact menu"));
		Slider(A, &g_Config.m_ClAssistQuickAlpha, Localize("Button opacity", "Compact menu"), 25, 100, "%");
		CUIRect Preview;
		A.HSplitTop(29.0f, &Preview, &A);
		GameClient()->m_TouchControls.RenderAssistBindPreview(Preview);
		Hint(A, Localize("Separate button for each function.", "Compact menu"));
		auto B = Card(Left, Localize("APPEARANCE", "Compact menu"), 174.0f);
		static CButtonContainer s_aColors[7];
		Color(B, &s_aColors[0], Localize("Accent color"), &g_Config.m_ClAssistAccentColor, DefaultConfig::ClAssistAccentColor);
		Color(B, &s_aColors[1], Localize("Background color"), &g_Config.m_ClAssistBackgroundColor, DefaultConfig::ClAssistBackgroundColor);
		static CButtonContainer s_aMarkerStyles[2];
		const char *apMarkers[] = {Localize("Ring", "Compact menu"), Localize("Brackets", "Compact menu")};
		Choices(B, &g_Config.m_ClAssistOrbit, apMarkers, 2, s_aMarkerStyles);
		Toggle(B, &g_Config.m_ClAssistParticles, Localize("Background particles", "Compact menu"));
		NextColumn();
		auto C = Card(Right, Localize("OVERLAY PALETTE"), 230.0f);
		Color(C, &s_aColors[2], Localize("Shared aim FOV", "Compact menu"), &g_Config.m_ClAimColor, DefaultConfig::ClAimColor);
		Color(C, &s_aColors[3], Localize("Hammer zone"), &g_Config.m_ClHammerColor, DefaultConfig::ClHammerColor);
		Color(C, &s_aColors[4], Localize("Target markers"), &g_Config.m_ClAssistTargetColor, DefaultConfig::ClAssistTargetColor);
		Color(C, &s_aColors[5], Localize("Safe trajectory"), &g_Config.m_ClAvoidFreezeColor, DefaultConfig::ClAvoidFreezeColor);
		Color(C, &s_aColors[6], Localize("Hook chain"), &g_Config.m_ClHookFxColor, DefaultConfig::ClHookFxColor);
		Hint(C, Localize("Move buttons with the touch layout editor.", "Compact menu"));
	}
	Scroll.End();
}
