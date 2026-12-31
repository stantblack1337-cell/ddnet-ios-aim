#include "menus.h"
#include "hook_effects.h"

#include <engine/shared/config.h>
#include <game/client/gameclient.h>
#include <game/client/ui.h>
#include <game/client/ui_scrollregion.h>
#include <game/localization.h>

#include <algorithm>
#include <array>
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
	Console()->Register("assist_menu", "?i[page]", CFGFLAG_CLIENT | CFGFLAG_STORE, [](IConsole::IResult *pResult, void *pUserData) {
		auto *pMenus = static_cast<CMenus *>(pUserData);
		pMenus->m_AssistTab = pResult->NumArguments() ? std::clamp(pResult->GetInteger(0), 0, 6) : 0;
		if(pMenus->m_Popup == POPUP_LANGUAGE)
			pMenus->m_Popup = POPUP_NONE;
		pMenus->m_AssistQuickMenu = true;
		pMenus->SetActive(true);
	}, this, "Open Crimson: 0 aim, 1 laser, 2 hammer, 3 movement, 4 hook, 5 visuals, 6 appearance");
}

void CMenus::RenderSettingsAim(CUIRect MainView)
{
	const ColorRGBA Background = color_cast<ColorRGBA>(ColorHSLA(g_Config.m_ClAssistBackgroundColor, true));
	const ColorRGBA Accent = color_cast<ColorRGBA>(ColorHSLA(g_Config.m_ClAssistAccentColor, true));
	const ColorRGBA Surface(0.074f, 0.065f, 0.078f, 1.0f);
	const ColorRGBA Raised(0.105f, 0.083f, 0.098f, 1.0f);
	const ColorRGBA Border(0.18f, 0.135f, 0.155f, 1.0f);
	const ColorRGBA Muted(0.57f, 0.53f, 0.57f, 1.0f);
	const ColorRGBA White(0.95f, 0.92f, 0.93f, 1.0f);
	const char *apPages[] = {Localize("Aim", "Crimson navigation"), Localize("Laser", "Crimson navigation"), Localize("Hammer", "Crimson navigation"), Localize("Movement", "Crimson navigation"), Localize("Hook", "Crimson navigation"), Localize("Visuals", "Crimson navigation"), Localize("Appearance", "Crimson navigation")};
	const char *apShort[] = {"AI", "LS", "HM", "MV", "HK", "FX", "UI"};
	const char *apDetails[] = {Localize("Input correction"), Localize("Silent targeting"), Localize("Close combat"), Localize("Freeze avoidance"), Localize("Chain effects"), Localize("On-screen details"), Localize("Colors & theme")};
	const char *apDescriptions[] = {
		Localize("Precision assistance. Your movement, your control."),
		Localize("Independent laser targeting. Keep your crosshair free."),
		Localize("Control every angle of your close-range zone."),
		Localize("Read the path ahead. React before the freeze."),
		Localize("Give your actual hook chain a signature look."),
		Localize("Small details. Clear feedback. Nothing excessive."),
		Localize("A personal palette, down to the last detail.")};
	m_AssistTab = std::clamp(m_AssistTab, 0, 6);
	TextRender()->TextColor(White);
	auto Text = [&](const CUIRect &Rect, const char *pText, float Size, ColorRGBA Color, int Align = TEXTALIGN_ML) {
		TextRender()->TextColor(Color);
		SLabelProperties Properties;
		Properties.m_MaxWidth = Rect.w;
		Ui()->DoLabel(&Rect, pText, Size, Align, Properties);
		TextRender()->TextColor(White);
	};
	auto Rule = [&](CUIRect Rect) { Rect.h = 1.0f; Rect.Draw(Border, IGraphics::CORNER_NONE, 0.0f); };
	MainView.Draw(Background, IGraphics::CORNER_ALL, 12.0f);
	MainView.Margin(22.0f, &MainView);
	CUIRect Header, Logo, Brand, Close, Session;
	MainView.HSplitTop(48.0f, &Header, &MainView);
	Header.VSplitLeft(38.0f, &Logo, &Brand);
	Logo.HMargin(5.0f, &Logo);
	Logo.w = 32.0f;
	Logo.Draw(Accent, IGraphics::CORNER_ALL, 8.0f);
	Text(Logo, "C", 25.0f, White, TEXTALIGN_MC);
	Brand.VSplitLeft(10.0f, nullptr, &Brand);
	Brand.VSplitRight(38.0f, &Brand, &Close);
	Brand.VSplitRight(MainView.w < 480.0f ? 65.0f : 142.0f, &Brand, &Session);
	CUIRect Name = Brand, Sub = Brand;
	Name.h = 29.0f;
	Sub.y += 30.0f;
	Sub.h = 14.0f;
	Text(Name, "CRIMSON", MainView.w < 480.0f ? 19.0f : 23.0f, White);
	Text(Sub, "DDNET  /  CONTROL CENTER", 8.5f, Muted);
	CUIRect SessionPill = Session;
	SessionPill.Margin(7.0f, &SessionPill);
	SessionPill.Draw(Raised, IGraphics::CORNER_ALL, 6.0f);
	Text(SessionPill, Client()->State() == IClient::STATE_ONLINE ? "LIVE" : "OFFLINE", 10.0f, Client()->State() == IClient::STATE_ONLINE ? Accent : Muted, TEXTALIGN_MC);
	Close.HMargin(5.0f, &Close);
	static CButtonContainer s_Close;
	if(DoButton_Menu(&s_Close, "×", 0, &Close, BUTTONFLAG_LEFT, nullptr, IGraphics::CORNER_ALL, 7.0f, 0.0f, Raised))
	{
		SetActive(false);
		return;
	}
	MainView.HSplitTop(18.0f, nullptr, &MainView);
	Rule(MainView);
	MainView.HSplitTop(21.0f, nullptr, &MainView);
	const bool Sidebar = MainView.w >= 710.0f;
	CUIRect Navigation;
	if(Sidebar)
	{
		MainView.VSplitLeft(174.0f, &Navigation, &MainView);
		MainView.VSplitLeft(26.0f, nullptr, &MainView);
		CUIRect Caption;
		Navigation.HSplitTop(25.0f, &Caption, &Navigation);
		Text(Caption, "WORKSPACE", 9.0f, Muted);
	}
	else
	{
		MainView.HSplitTop(36.0f, &Navigation, &MainView);
		MainView.HSplitTop(16.0f, nullptr, &MainView);
	}
	static CButtonContainer s_aNavigation[7];
	for(int Page = 0; Page < 7; ++Page)
	{
		CUIRect Button;
		if(Sidebar)
		{
			Navigation.HSplitTop(47.0f, &Button, &Navigation);
			Navigation.HSplitTop(4.0f, nullptr, &Navigation);
		}
		else
			Navigation.VSplitLeft(Navigation.w / (7 - Page), &Button, &Navigation);
		const bool Selected = m_AssistTab == Page;
		if(Ui()->DoButtonLogic(&s_aNavigation[Page], Selected, &Button, BUTTONFLAG_LEFT))
			m_AssistTab = Page;
		const bool Hover = Ui()->HotItem() == &s_aNavigation[Page];
		if(Selected || Hover)
		{
			Button.Draw(Selected ? Accent.WithAlpha(0.11f) : Surface, IGraphics::CORNER_ALL, 7.0f);
			if(Selected)
			{
				CUIRect Stripe = Button;
				Stripe.w = 2.0f;
				Stripe.HMargin(12.0f, &Stripe);
				Stripe.Draw(Accent, IGraphics::CORNER_ALL, 1.0f);
			}
		}
		CUIRect Icon = Button;
		if(Sidebar)
		{
			Icon.x += 12.0f;
			Icon.y += 12.0f;
			Icon.w = Icon.h = 24.0f;
			Icon.Draw(Selected ? Accent.WithAlpha(0.16f) : Raised, IGraphics::CORNER_ALL, 5.0f);
			Text(Icon, apShort[Page], 9.0f, Selected ? Accent : Muted, TEXTALIGN_MC);
			CUIRect Label = Button;
			Label.x += 48.0f;
			Label.w -= 52.0f;
			Label.y += 7.0f;
			Label.h = 20.0f;
			Text(Label, apPages[Page], 13.0f, Selected ? White : Muted);
			Label.y += 18.0f;
			Label.h = 14.0f;
			Text(Label, apDetails[Page], 8.5f, Muted);
		}
		else
			Text(Button, apShort[Page], 12.0f, Selected ? Accent : Muted, TEXTALIGN_MC);
	}
	if(Sidebar && Navigation.h > 35.0f)
	{
		CUIRect Footer;
		Navigation.HSplitBottom(30.0f, nullptr, &Footer);
		Rule(Footer);
		Footer.y += 8.0f;
		Text(Footer, "CRIMSON  /  EDITION 02", 8.0f, Muted);
	}
	CUIRect PageTitle, Subtitle;
	MainView.HSplitTop(35.0f, &PageTitle, &MainView);
	Text(PageTitle, apPages[m_AssistTab], 28.0f, White);
	MainView.HSplitTop(24.0f, &Subtitle, &MainView);
	Text(Subtitle, apDescriptions[m_AssistTab], 11.0f, Muted);
	MainView.HSplitTop(15.0f, nullptr, &MainView);
	static CScrollRegion s_aScroll[7];
	auto &Scroll = s_aScroll[m_AssistTab];
	CScrollRegionParams Params;
	Params.m_ScrollUnit = 96.0f;
	Params.m_ScrollbarThickness = 16.0f;
	Params.m_ScrollbarMargin = 5.0f;
	Params.m_RailBgColor = Raised;
	Params.m_SliderColor = Accent.WithAlpha(0.55f);
	Params.m_SliderColorHover = Accent.WithAlpha(0.85f);
	Params.m_SliderColorGrabbed = Accent;
	Scroll.Begin(&MainView, &Params);
	CUIRect Left = MainView, Right;
	const bool Columns = MainView.w >= 540.0f;
	if(Columns)
		MainView.VSplitMid(&Left, &Right, 16.0f);
	auto NextColumn = [&]() { if(!Columns) Right = Left; };
	auto Card = [&](CUIRect &Column, const char *pTitle, float Height) {
		CUIRect Rect;
		Column.HSplitTop(Height, &Rect, &Column);
		Column.HSplitTop(16.0f, nullptr, &Column);
		Scroll.AddRect(Rect);
		Rect.Draw(Border, IGraphics::CORNER_ALL, 10.0f);
		Rect.Margin(1.0f, &Rect);
		Rect.Draw(Surface, IGraphics::CORNER_ALL, 9.0f);
		Rect.Margin(17.0f, &Rect);
		CUIRect Title, Dot;
		Rect.HSplitTop(31.0f, &Title, &Rect);
		Title.VSplitLeft(9.0f, &Dot, &Title);
		Dot.h = 3.0f;
		Dot.w = 3.0f;
		Dot.y += 12.0f;
		Dot.Draw(Accent, IGraphics::CORNER_ALL, 1.5f);
		Text(Title, pTitle, 10.0f, Muted);
		return Rect;
	};
	struct SSwitchAnimation { const int *m_pId = nullptr; float m_Value = 0.0f; };
	static std::array<SSwitchAnimation, 64> s_aSwitches;
	auto Toggle = [&](CUIRect &View, int *pValue, const char *pLabel, const char *pDetail) {
		CUIRect Row, Label, Switch;
		View.HSplitTop(56.0f, &Row, &View);
		if(Ui()->DoButtonLogic(pValue, *pValue, &Row, BUTTONFLAG_LEFT))
			*pValue = !*pValue;
		float Value = static_cast<float>(*pValue != 0);
		for(auto &Entry : s_aSwitches)
			if(Entry.m_pId == pValue || Entry.m_pId == nullptr)
			{
				if(!Entry.m_pId)
				{
					Entry.m_pId = pValue;
					Entry.m_Value = Value;
				}
				Entry.m_Value += (Value - Entry.m_Value) * std::clamp(Client()->RenderFrameTime() * 18.0f, 0.0f, 1.0f);
				Value = Entry.m_Value;
				break;
			}
		Row.VSplitRight(38.0f, &Label, &Switch);
		Switch.HMargin(17.0f, &Switch);
		Switch.Draw(ColorRGBA(Raised.r + (Accent.r - Raised.r) * Value, Raised.g + (Accent.g - Raised.g) * Value, Raised.b + (Accent.b - Raised.b) * Value, 1.0f), IGraphics::CORNER_ALL, 11.0f);
		CUIRect Knob = Switch;
		Knob.w = Knob.h = 14.0f;
		Knob.x += 4.0f + 16.0f * Value;
		Knob.y += 4.0f;
		Knob.Draw(White, IGraphics::CORNER_ALL, 7.0f);
		Label.w -= 8.0f;
		CUIRect Detail = Label;
		Label.y += 8.0f;
		Label.h = 22.0f;
		Detail.y += 29.0f;
		Detail.h = 17.0f;
		Text(Label, pLabel, 13.0f, White);
		Text(Detail, pDetail, 9.0f, Muted);
	};
	auto Slider = [&](CUIRect &View, int *pValue, const char *pLabel, int Min, int Max, const char *pUnit = "") {
		CUIRect Row, Label, Number, Track;
		View.HSplitTop(65.0f, &Row, &View);
		Row.HSplitTop(27.0f, &Label, &Track);
		Label.VSplitRight(70.0f, &Label, &Number);
		Number.Draw(Raised, IGraphics::CORNER_ALL, 5.0f);
		Text(Label, pLabel, 12.0f, White);
		char aValue[40];
		str_format(aValue, sizeof(aValue), "%d%s", *pValue, pUnit);
		Text(Number, aValue, 13.0f, Accent, TEXTALIGN_MC);
		const float Value = Ui()->DoScrollbarH(pValue, &Track, static_cast<float>(*pValue - Min) / (Max - Min), &Accent, false);
		*pValue = std::clamp(static_cast<int>(std::round(Min + Value * (Max - Min))), Min, Max);
		CUIRect Rail = Track;
		Rail.x += 4.0f;
		Rail.w -= 8.0f;
		Rail.y += Rail.h * 0.5f - 1.5f;
		Rail.h = 3.0f;
		Rail.Draw(Border, IGraphics::CORNER_ALL, 1.5f);
		CUIRect Fill = Rail;
		Fill.w *= Value;
		if(Fill.w > 0.0f)
			Fill.Draw(Accent.WithAlpha(0.8f), IGraphics::CORNER_ALL, 1.5f);
		CUIRect Knob = {Rail.x + Rail.w * Value - 6.0f, Rail.y - 4.5f, 12.0f, 12.0f};
		Knob.Draw(Accent, IGraphics::CORNER_ALL, 6.0f);
		Knob.Margin(3.5f, &Knob);
		Knob.Draw(White, IGraphics::CORNER_ALL, 2.5f);
	};
	auto Hint = [&](CUIRect &View, const char *pText) {
		CUIRect Row;
		View.HSplitTop(24.0f, &Row, &View);
		Text(Row, pText, 9.5f, Muted);
	};
	auto Choices = [&](CUIRect &View, int *pValue, const char *const *ppNames, int Count, CButtonContainer *pIds) {
		bool Changed = false;
		CUIRect Row;
		View.HSplitTop(38.0f, &Row, &View);
		View.HSplitTop(10.0f, nullptr, &View);
		for(int Index = 0; Index < Count; ++Index)
		{
			CUIRect Button;
			Row.VSplitLeft(Row.w / (Count - Index), &Button, &Row);
			Button.VMargin(2.0f, &Button);
			const bool Selected = *pValue == Index;
			if(Ui()->DoButtonLogic(&pIds[Index], Selected, &Button, BUTTONFLAG_LEFT))
			{
				*pValue = Index;
				Changed = true;
			}
			Button.Draw(Selected ? Accent.WithAlpha(0.16f) : Raised, IGraphics::CORNER_ALL, 5.0f);
			Text(Button, ppNames[Index], 10.0f, Selected ? Accent : Muted, TEXTALIGN_MC);
		}
		return Changed;
	};
	auto Color = [&](CUIRect &View, CButtonContainer *pId, const char *pLabel, unsigned *pValue, unsigned Default) {
		CUIRect Row, Label, Reset, Swatch;
		View.HSplitTop(43.0f, &Row, &View);
		Row.HMargin(8.0f, &Row);
		Row.VSplitRight(55.0f, &Label, &Reset);
		Label.VSplitRight(8.0f, &Label, nullptr);
		Label.VSplitRight(30.0f, &Label, &Swatch);
		Label.VSplitRight(10.0f, &Label, nullptr);
		Text(Label, pLabel, 12.0f, White);
		const ColorHSLA Hsla(*pValue, true);
		Swatch.Draw(Border, IGraphics::CORNER_ALL, 5.0f);
		CUIRect Chip = Swatch;
		Chip.Margin(1.0f, &Chip);
		Chip.Draw(color_cast<ColorRGBA>(Hsla), IGraphics::CORNER_ALL, 4.0f);
		if(Ui()->DoButtonLogic(pValue, 0, &Swatch, BUTTONFLAG_LEFT))
		{
			m_ColorPickerPopupContext.m_pHslaColor = pValue;
			m_ColorPickerPopupContext.m_HslaColor = Hsla;
			m_ColorPickerPopupContext.m_HsvaColor = color_cast<ColorHSVA>(Hsla);
			m_ColorPickerPopupContext.m_RgbaColor = color_cast<ColorRGBA>(m_ColorPickerPopupContext.m_HsvaColor);
			m_ColorPickerPopupContext.m_Alpha = true;
			Ui()->ShowPopupColorPicker(Ui()->MouseX(), Ui()->MouseY(), &m_ColorPickerPopupContext);
		}
		if(Ui()->DoButtonLogic(pId, 0, &Reset, BUTTONFLAG_LEFT))
			*pValue = Default;
		Reset.Draw(Raised, IGraphics::CORNER_ALL, 5.0f);
		Text(Reset, Localize("Reset"), 10.0f, Muted, TEXTALIGN_MC);
	};
	if(m_AssistTab == 0)
	{
		auto A = Card(Left, Localize("TARGETING"), 300.0f);
		Toggle(A, &g_Config.m_ClAimEnabled, Localize("Aim assistance"), Localize("Correct outgoing aim while you play."));
		Toggle(A, &g_Config.m_ClAimFire, Localize("While firing"), Localize("Use your normal fire button."));
		Toggle(A, &g_Config.m_ClAimHook, Localize("On hook launch"), Localize("Attached hooks remain under your control."));
		Toggle(A, &g_Config.m_ClAimPrediction, Localize("Target prediction"), Localize("Account for target movement."));
		NextColumn();
		auto B = Card(Right, Localize("PRECISION"), 245.0f);
		Slider(B, &g_Config.m_ClAimFov, Localize("Field of view"), 1, 180, "°");
		Slider(B, &g_Config.m_ClAimRange, Localize("Maximum distance"), 50, 2000);
		Hint(B, Localize("Laser has its own independent page."));
	}
	else if(m_AssistTab == 1)
	{
		auto A = Card(Left, Localize("SILENT LASER"), 245.0f);
		Toggle(A, &g_Config.m_ClLaserAim, Localize("Silent targeting"), Localize("Your local crosshair stays manual."));
		Toggle(A, &g_Config.m_ClLaserPrediction, Localize("One-tick lead"), Localize("Lead moving targets by one game tick."));
		Toggle(A, &g_Config.m_ClLaserShowFov, Localize("Laser FOV"), Localize("Show the active targeting cone."));
		NextColumn();
		auto B = Card(Right, Localize("LASER LIMITS"), 245.0f);
		Slider(B, &g_Config.m_ClLaserFov, Localize("Field of view"), 1, 360, "°");
		Slider(B, &g_Config.m_ClLaserRange, Localize("Maximum distance"), 50, 2000);
		Hint(B, Localize("Server reach and walls still apply."));
	}
	else if(m_AssistTab == 2)
	{
		auto A = Card(Left, Localize("AUTO HAMMER"), 245.0f);
		Toggle(A, &g_Config.m_ClAutoHammer, Localize("Automatic hammer"), Localize("Swing at reachable targets in your zone."));
		Toggle(A, &g_Config.m_ClHammerAutoSwitch, Localize("Equip automatically"), Localize("Manual fire with another weapon wins."));
		Toggle(A, &g_Config.m_ClHammerShowRadius, Localize("Activation sector"), Localize("See your precise activation zone."));
		NextColumn();
		auto B = Card(Right, Localize("CLOSE-RANGE ZONE"), 245.0f);
		Slider(B, &g_Config.m_ClHammerFov, Localize("Sector angle"), 1, 360, "°");
		Slider(B, &g_Config.m_ClHammerRadius, Localize("Activation radius"), 5, 63);
		Hint(B, Localize("360° covers every direction."));
	}
	else if(m_AssistTab == 3)
	{
		auto A = Card(Left, Localize("MOVEMENT GUARD"), 405.0f);
		Toggle(A, &g_Config.m_ClAvoidFreeze, Localize("Avoid freeze"), Localize("Act before the predicted freeze contact."));
		Toggle(A, &g_Config.m_ClAvoidFreezeMode, Localize("Counter-steering"), Localize("Brake actively instead of just coasting."));
		Toggle(A, &g_Config.m_ClAvoidFreezeJump, Localize("Automatic jump"), Localize("Compare jumping and releasing jump."));
		Toggle(A, &g_Config.m_ClAvoidFreezeHook, Localize("While hooking"), Localize("Keep evaluating while your hook is active."));
		Toggle(A, &g_Config.m_ClAvoidFreezeReleaseHook, Localize("Emergency hook release"), Localize("Release only when a safer path is found."));
		Toggle(A, &g_Config.m_ClAvoidFreezePath, Localize("Path comparison"), Localize("See the unsafe and corrected trajectories."));
		NextColumn();
		auto B = Card(Right, Localize("RESPONSE PROFILE"), 155.0f);
		static CButtonContainer s_aPresets[3];
		const char *apProfiles[] = {Localize("Soft"), Localize("Balanced"), Localize("Rescue")};
		int Profile = -1;
		for(int Index = 0; Index < 3; ++Index)
			if(g_Config.m_ClAvoidFreezeLookahead == (Index == 0 ? 180 : Index == 1 ? 320 : 600) &&
				g_Config.m_ClAvoidFreezeMargin == (Index == 0 ? 3 : Index == 1 ? 8 : 14) &&
				g_Config.m_ClAvoidFreezeMode == (Index != 0) && g_Config.m_ClAvoidFreezeJump == (Index != 0) &&
				g_Config.m_ClAvoidFreezeHook && g_Config.m_ClAvoidFreezeReleaseHook == (Index == 2) &&
				g_Config.m_ClAvoidFreezeMinGain == (Index == 0 ? 2 : 1))
				Profile = Index;
		if(Choices(B, &Profile, apProfiles, 3, s_aPresets))
		{
			g_Config.m_ClAvoidFreezeLookahead = Profile == 0 ? 180 : Profile == 1 ? 320 : 600;
			g_Config.m_ClAvoidFreezeMargin = Profile == 0 ? 3 : Profile == 1 ? 8 : 14;
			g_Config.m_ClAvoidFreezeMode = Profile != 0;
			g_Config.m_ClAvoidFreezeJump = Profile != 0;
			g_Config.m_ClAvoidFreezeHook = 1;
			g_Config.m_ClAvoidFreezeReleaseHook = Profile == 2;
			g_Config.m_ClAvoidFreezeMinGain = Profile == 0 ? 2 : 1;
		}
		Hint(B, Localize("Start with Balanced, then fine-tune below."));
		auto C = Card(Right, Localize("FINE TUNING"), 300.0f);
		Slider(C, &g_Config.m_ClAvoidFreezeLookahead, Localize("Prediction horizon"), 80, 800, " ms");
		Slider(C, &g_Config.m_ClAvoidFreezeMargin, Localize("Safety margin"), 0, 24);
		Slider(C, &g_Config.m_ClAvoidFreezeMinGain, Localize("Minimum improvement"), 1, 6, " ticks");
		Hint(C, Localize("Ordinary inputs. Unavoidable falls can still freeze."));
	}
	else if(m_AssistTab == 4)
	{
		auto A = Card(Left, Localize("SIGNATURE CHAIN"), 320.0f);
		static CButtonContainer s_aStyles[4];
		const char *apStyles[] = {Localize("Original"), Localize("Crimson"), Localize("Prism"), Localize("Pulse")};
		Choices(A, &g_Config.m_ClHookFxStyle, apStyles, 4, s_aStyles);
		CUIRect Preview;
		A.HSplitTop(74.0f, &Preview, &A);
		Preview.HMargin(5.0f, &Preview);
		Preview.Draw(Background, IGraphics::CORNER_ALL, 7.0f);
		const vec2 From(Preview.x + 22.0f, Preview.y + Preview.h * 0.62f);
		const vec2 To(Preview.x + Preview.w - 24.0f, Preview.y + Preview.h * 0.38f);
		if(g_Config.m_ClHookFxStyle)
		{
			const auto Tint = HookEffects::ChainColor(color_cast<ColorRGBA>(ColorHSLA(g_Config.m_ClHookFxColor, true)), Client()->LocalTime(), g_Config.m_ClHookFxStyle, g_Config.m_ClHookFxSpeed);
			HookEffects::Render(Graphics(), From, To, Tint.WithMultipliedAlpha(g_Config.m_ClHookFxAlpha / 100.0f), Client()->LocalTime(), g_Config.m_ClHookFxStyle, g_Config.m_ClHookFxWidth, g_Config.m_ClHookFxSpeed);
		}
		else
		{
			Graphics()->TextureClear();
			Graphics()->LinesBegin();
			Graphics()->SetColor(Muted);
			const IGraphics::CLineItem Line(From, To);
			Graphics()->LinesDraw(&Line, 1);
			Graphics()->LinesEnd();
		}
		CUIRect Anchor = {From.x - 4.0f, From.y - 4.0f, 8.0f, 8.0f};
		Anchor.Draw(White, IGraphics::CORNER_ALL, 4.0f);
		Toggle(A, &g_Config.m_ClHookFxOthers, Localize("Other players"), Localize("Apply the effect to their visible hooks too."));
		static CButtonContainer s_HookColor;
		Color(A, &s_HookColor, Localize("Chain color"), &g_Config.m_ClHookFxColor, DefaultConfig::ClHookFxColor);
		Hint(A, Localize("Changes the real chain, not a prediction line."));
		NextColumn();
		auto B = Card(Right, Localize("ENERGY & MOTION"), 300.0f);
		Slider(B, &g_Config.m_ClHookFxWidth, Localize("Ribbon width"), 1, 10);
		Slider(B, &g_Config.m_ClHookFxSpeed, Localize("Animation speed"), 0, 200);
		Slider(B, &g_Config.m_ClHookFxAlpha, Localize("Effect opacity"), 0, 100, "%");
		Hint(B, Localize("All effects respect the Visuals master switch."));
	}
	else if(m_AssistTab == 5)
	{
		auto A = Card(Left, Localize("VISUAL LANGUAGE"), 405.0f);
		Toggle(A, &g_Config.m_ClAssistVisuals, Localize("Visuals"), Localize("Master switch for all custom effects."));
		Toggle(A, &g_Config.m_ClAssistOrbit, Localize("Target brackets"), Localize("Animated precision brackets on targets."));
		Toggle(A, &g_Config.m_ClAssistVelocity, Localize("Velocity vector"), Localize("A compact local movement indicator."));
		Toggle(A, &g_Config.m_ClAssistCrosshair, Localize("Precision reticle"), Localize("A fine crosshair around your manual cursor."));
		Toggle(A, &g_Config.m_ClAssistBoxes, Localize("Player frames"), Localize("Subtle corner frames instead of full boxes."));
		Toggle(A, &g_Config.m_ClAssistLines, Localize("Connection lines"), Localize("Lines to interactable visible players."));
		NextColumn();
		auto B = Card(Right, Localize("TARGET FEEDBACK"), 205.0f);
		Toggle(B, &g_Config.m_ClAimShowFov, Localize("Aim field of view"), Localize("Keep your aim zone visible."));
		Toggle(B, &g_Config.m_ClAssistShowTargets, Localize("Selected target"), Localize("Highlight the current aim or hammer target."));
		Hint(B, Localize("Hook effects have a dedicated page."));
	}
	else
	{
		auto A = Card(Left, Localize("INTERFACE"), 235.0f);
		static CButtonContainer s_aColors[8];
		Color(A, &s_aColors[0], Localize("Accent color"), &g_Config.m_ClAssistAccentColor, DefaultConfig::ClAssistAccentColor);
		Color(A, &s_aColors[1], Localize("Background color"), &g_Config.m_ClAssistBackgroundColor, DefaultConfig::ClAssistBackgroundColor);
		CUIRect Reset;
		A.HSplitTop(35.0f, &Reset, &A);
		static CButtonContainer s_Reset;
		Reset.Draw(Raised, IGraphics::CORNER_ALL, 5.0f);
		Text(Reset, Localize("Restore Crimson palette"), 12.0f, Accent, TEXTALIGN_MC);
		if(Ui()->DoButtonLogic(&s_Reset, 0, &Reset, BUTTONFLAG_LEFT))
		{
			g_Config.m_ClAssistAccentColor = DefaultConfig::ClAssistAccentColor;
			g_Config.m_ClAssistBackgroundColor = DefaultConfig::ClAssistBackgroundColor;
			g_Config.m_ClHookFxColor = DefaultConfig::ClHookFxColor;
		}
		NextColumn();
		auto B = Card(Right, Localize("OVERLAY PALETTE"), 330.0f);
		Color(B, &s_aColors[2], Localize("Aim FOV"), &g_Config.m_ClAimColor, DefaultConfig::ClAimColor);
		Color(B, &s_aColors[3], Localize("Laser FOV"), &g_Config.m_ClLaserColor, DefaultConfig::ClLaserColor);
		Color(B, &s_aColors[4], Localize("Hammer zone"), &g_Config.m_ClHammerColor, DefaultConfig::ClHammerColor);
		Color(B, &s_aColors[5], Localize("Target markers"), &g_Config.m_ClAssistTargetColor, DefaultConfig::ClAssistTargetColor);
		Color(B, &s_aColors[6], Localize("Safe trajectory"), &g_Config.m_ClAvoidFreezeColor, DefaultConfig::ClAvoidFreezeColor);
		Color(B, &s_aColors[7], Localize("Hook chain"), &g_Config.m_ClHookFxColor, DefaultConfig::ClHookFxColor);
	}
	Scroll.End();
	TextRender()->TextColor(ColorRGBA(1.0f, 1.0f, 1.0f, 1.0f));
}
