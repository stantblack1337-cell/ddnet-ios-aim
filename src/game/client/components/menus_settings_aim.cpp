#include "assist_bindings.h"
#include "cosmetic_effects.h"
#include "hook_effects.h"
#include "menus.h"
#include "silt_surfaces.h"

#include <engine/config.h>
#include <engine/image.h>
#include <engine/shared/config.h>

#include <game/client/gameclient.h>
#include <game/client/ui.h>
#include <game/client/ui_scrollregion.h>
#include <game/localization.h>

#include <algorithm>
#include <cmath>
#include <cstring>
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
	Console()->Register("assist_float_edit", "", CFGFLAG_CLIENT | CFGFLAG_STORE, [](IConsole::IResult *, void *pUserData) {
		auto *p=static_cast<CMenus *>(pUserData);
		p->m_AssistQuickMenu=true;
		p->SetActive(true);
		p->m_AssistFloatingEditor=true;
		p->GameClient()->m_TouchControls.CancelFloatingEditor(); }, this, "Move floating function buttons without activating them");
	Console()->Register("assist_buttons_show", "", CFGFLAG_CLIENT | CFGFLAG_STORE, [](IConsole::IResult *, void *pUserData) {
		auto *p=static_cast<CMenus *>(pUserData);
		g_Config.m_ClAssistPanelHidden=0;
		g_Config.m_ClAssistMenuVisible=1;
		g_Config.m_ClAssistQuickBinds=1;
		p->ConfigManager()->Save(); }, this, "Restore access to the floating menu and enabled buttons");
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
	const ColorRGBA Accent = g_Config.m_ClAssistAccentColor == DefaultConfig::ClAssistAccentColor ? ColorRGBA(1.0f,195.0f/255,124.0f/255,1) : color_cast<ColorRGBA>(ColorHSLA(g_Config.m_ClAssistAccentColor, true));
	const ColorRGBA Surface(0.03f, 0.03f, 0.04f, 0.0f), Raised(0.97f, 0.96f, 0.94f, 0.06f);
	const ColorRGBA Border(1.0f, 1.0f, 1.0f, 29.0f/255.0f), Muted(190.0f/255.0f,187.0f/255.0f,178.0f/255.0f,1.0f), White(247.0f/255.0f,245.0f/255.0f,240.0f/255.0f,1.0f);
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
		const float Width=TextRender()->TextWidth(Size,pText);
		if(Width>Rect.w-2 && Width>0) Size=std::max(1.0f,Size*std::max(1.0f,Rect.w-2)/Width);
		SLabelProperties Properties;
		Properties.m_MaxWidth = -1;
		Ui()->DoLabel(&Rect, pText, Size, Align, Properties);
		TextRender()->TextColor(White);
	};
	auto Icon = [&](const CUIRect &Rect, const char *pIcon, float Size, ColorRGBA Color) {
		TextRender()->SetFontPreset(EFontPreset::ICON_FONT);
		Text(Rect, pIcon, Size, Color, TEXTALIGN_MC);
		TextRender()->SetFontPreset(EFontPreset::DEFAULT_FONT);
	};
	auto Line = [&](CUIRect Rect) { Rect.h = 1.0f; Rect.Draw(Border, IGraphics::CORNER_NONE, 0.0f); };
	const CUIRect Shell = MainView;
	const float X = Shell.x, Y = Shell.y;
	if(!m_SiltSurfacesReady)
	{
		auto Pixels = SiltSurface::Generate();
		for(size_t Index = 1; Index < Pixels.size(); ++Index)
		{
			CImageInfo Image;
			Image.m_Width = SiltSurface::W; Image.m_Height = SiltSurface::H; Image.m_Format = CImageInfo::FORMAT_RGBA;
			Image.Allocate();
			std::memcpy(Image.m_pData, Pixels[Index].data(), Pixels[Index].size() * sizeof(uint32_t));
			m_aSiltSurfaces[Index] = Graphics()->LoadTextureRaw(Image, 0, "silt-menu-surface");
		}
		m_SiltSurfacesReady = true;
	}
	auto Outline = [&](CUIRect Rect, float Radius, ColorRGBA Color) {
		IGraphics::CLineItem Lines[64];
		int Count = 0;
		for(int Corner = 0; Corner < 4; ++Corner)
		{
			const vec2 Center(Rect.x + (Corner == 0 || Corner == 3 ? Rect.w - Radius : Radius), Rect.y + (Corner < 2 ? Rect.h - Radius : Radius));
			for(int Step = 0; Step < 16; ++Step)
			{
				const float A = (Corner * 0.5f + Step / 32.0f) * pi;
				const float B = (Corner * 0.5f + (Step + 1) / 32.0f) * pi;
				Lines[Count++] = IGraphics::CLineItem(Center + vec2(std::cos(A), std::sin(A)) * Radius, Center + vec2(std::cos(B), std::sin(B)) * Radius);
			}
		}
		Graphics()->TextureClear(); Graphics()->LinesBegin(); Graphics()->SetColor(Color); Graphics()->LinesDraw(Lines, Count); Graphics()->LinesEnd();
		CUIRect Top{Rect.x + Radius, Rect.y, Rect.w - 2*Radius, 1}; Top.Draw(Color,0,0);
		Top.y = Rect.y + Rect.h - 1; Top.Draw(Color,0,0);
		CUIRect Edge{Rect.x,Rect.y+Radius,1,Rect.h-2*Radius}; Edge.Draw(Color,0,0); Edge.x += Rect.w-1; Edge.Draw(Color,0,0);
	};
	if(g_Config.m_ClAssistParticles)
	{
		const float Time=Client()->LocalTime(), Scale=Shell.w/880.0f;
		Graphics()->TextureClear(); Graphics()->QuadsBegin();
		for(int Index=0;Index<49;++Index)
		{
			const float V=std::fmod(0.3135f*Index+Time*0.023f,1.0f), Fade=std::sin(V*pi);
			const vec2 Point(X-32*Scale+(((Index*471)%1256)+12*std::sin(Time*0.55f+Index))*Scale,Y-76*Scale+624*(1-V)*Scale);
			Graphics()->SetColor(Accent.WithAlpha(Fade*24.0f/255)); Graphics()->DrawCircle(Point.x,Point.y,4*Scale,12);
			Graphics()->SetColor(White.WithAlpha(Fade*208.0f/255)); Graphics()->DrawCircle(Point.x,Point.y,1.3f*Scale,8);
		}
		Graphics()->QuadsEnd();
	}
	for(int Index = 16; Index > 0; --Index)
		CUIRect{X-Index,Y+7-Index,Shell.w+2*Index,Shell.h+2*Index}.Draw(ColorRGBA(0,0,0,(25.0f-Index)*0.12f/255.0f),IGraphics::CORNER_ALL,18.0f+Index);
	const int Material = std::clamp(g_Config.m_ClAssistMaterial,0,2);
	static int From=Material, To=Material;
	static float Transition=1;
	if(Material!=To)
	{
		if(Material==From) {std::swap(From,To); Transition=1-Transition;}
		else {From=To;To=Material;Transition=0;}
	}
	Transition=std::min(1.0f,Transition+std::clamp(Client()->RenderFrameTime(),0.0f,0.1f)*5.8f);
	const float Amount=Transition*Transition*(3-2*Transition);
	auto SurfacePass=[&](int Index,float Opacity) {
		if(!m_aSiltSurfaces[Index+1].IsValid()) return;
		Graphics()->TextureSet(m_aSiltSurfaces[Index+1]); Graphics()->QuadsBegin(); Graphics()->SetColor(ColorRGBA(1,1,1,Opacity));
		Graphics()->QuadsSetSubset(32.0f/1256,76.0f/624,912.0f/1256,548.0f/624);
		IGraphics::CQuadItem Quad(X,Y,Shell.w,Shell.h); Graphics()->QuadsDrawTL(&Quad,1); Graphics()->QuadsEnd(); Graphics()->QuadsSetSubset(0,0,1,1); Graphics()->TextureClear();
	};
	if(!m_aSiltSurfaces[To+1].IsValid()) Shell.Draw(ColorRGBA(0.075f,0.075f,0.085f,1),IGraphics::CORNER_ALL,18);
	if(Transition<1) SurfacePass(From,1);
	SurfacePass(To,Amount);
	CUIRect Sidebar{X,Y,181,Shell.h}; Sidebar.Draw(ColorRGBA(0,0,0,43.0f/255.0f),IGraphics::CORNER_L,18);
	CUIRect Divider{X+181,Y+1,1,Shell.h-2}; Divider.Draw(Border,0,0);
	Outline(Shell,18,White.WithAlpha((Material==1?91.0f:44.0f)/255));
	if(Material==1)
	{
		const float Center=std::clamp(Ui()->MouseX(),X+112, X+Shell.w-112);
		for(int Index=-90;Index<90;Index+=2)
		{
			const float K=1.0f-Index*Index/8100.0f;
			CUIRect Highlight{Center+Index,Y,2,1}; Highlight.Draw(White.WithAlpha(126.0f*K*K/255),0,0);
			for(int Depth=1;Depth<=4;++Depth) {Highlight.y=Y+Depth;Highlight.Draw(White.WithAlpha((6-Depth)*3*K*K/255),0,0);}
		}
	}
	Graphics()->TextureClear(); Graphics()->QuadsBegin(); Graphics()->SetColor(Accent);
	for(int Index=0;Index<4;++Index)
	{
		const vec2 A(X+27+5*Index,Y+41+Index%2*4), B(X+33+5*Index,Y+25+Index%2*4);
		const vec2 Direction=normalize(B-A), N(-Direction.y*1.35f,Direction.x*1.35f);
		const auto P=A-N,Q=A+N,R=B-N,S=B+N;
		IGraphics::CFreeformItem Stroke(P.x,P.y,Q.x,Q.y,R.x,R.y,S.x,S.y); Graphics()->QuadsDrawFreeform(&Stroke,1);
	}
	Graphics()->QuadsEnd();
	Text({X+62,Y+17,112,34},"S I L T",20,White);
	const char *apPages[] = {Localize("Aim", "Compact navigation"), Localize("Movement", "Compact navigation"), Localize("Visuals", "Compact navigation"), Localize("Interface", "Compact navigation")};
	const char *apIcons[] = {"\xef\x81\x9b", "\xef\x82\xb2", "\xef\x81\xae", "\xef\x87\x9e"};
	static CButtonContainer s_aTabs[4], s_aMaterials[3], s_Close, s_Compact, s_Reset;
	m_AssistTab=std::clamp(m_AssistTab,0,3);
	for(int Page=0;Page<4;++Page)
	{
		CUIRect Row{X+13,Y+75+Page*40.0f,155,34};
		if(Ui()->DoButtonLogic(&s_aTabs[Page],m_AssistTab==Page,&Row,BUTTONFLAG_LEFT)) m_AssistTab=Page;
		const bool Selected=m_AssistTab==Page;
		Row.Draw(Accent.WithAlpha((Selected?35.0f:0.0f)/255+(Ui()->HotItem()==&s_aTabs[Page]?14.0f/255:0)),IGraphics::CORNER_ALL,7);
		Icon({X+24,Row.y,20,34},apIcons[Page],13,Selected?Accent:Muted);
		Text({X+52,Row.y,111,34},apPages[Page],12,Selected?Accent:White);
	}
	Line({X+22,Y+246,137,1}); Text({X+22,Y+264,137,22},Localize("MATERIAL", "SILT"),9,Muted);
	const char *Materials[]={Localize("Matte", "SILT"),Localize("Glass", "SILT"),Localize("Satin", "SILT")};
	for(int Index=0;Index<3;++Index)
	{
		CUIRect Row{X+13,Y+291+Index*35.0f,155,32};
		if(Ui()->DoButtonLogic(&s_aMaterials[Index],Material==Index,&Row,BUTTONFLAG_LEFT)) g_Config.m_ClAssistMaterial=Index;
		const ColorRGBA Ink=Material==Index?Accent:Muted;
		if(Ui()->HotItem()==&s_aMaterials[Index]) Row.Draw(Accent.WithAlpha(17.0f/255),IGraphics::CORNER_ALL,6);
		const vec2 Center(X+34,Row.y+16);
		Graphics()->TextureClear(); Graphics()->QuadsBegin(); Graphics()->SetColor(Ink);
		if(Index==0) Graphics()->DrawCircle(Center.x,Center.y,6,24);
		else if(Index==1)
		{
			for(int Segment=0;Segment<24;++Segment)
			{
				const float A=Segment*2*pi/24,B=(Segment+1)*2*pi/24;
				const vec2 P=Center+vec2(std::cos(A),std::sin(A))*6.7f,Q=Center+vec2(std::cos(A),std::sin(A))*5.3f;
				const vec2 R=Center+vec2(std::cos(B),std::sin(B))*6.7f,S=Center+vec2(std::cos(B),std::sin(B))*5.3f;
				IGraphics::CFreeformItem Part(P.x,P.y,Q.x,Q.y,R.x,R.y,S.x,S.y); Graphics()->QuadsDrawFreeform(&Part,1);
			}
			Graphics()->DrawCircle(Center.x-2,Center.y-2,1.6f,12);
		}
		else for(int Stroke=-1;Stroke<=1;++Stroke)
		{
			const vec2 A(Center.x-6,Center.y+4*Stroke+2),B(Center.x+6,Center.y+4*Stroke-2),D=normalize(B-A),N(-D.y*0.75f,D.x*0.75f);
			const auto P=A-N,Q=A+N,R=B-N,S=B+N;
			IGraphics::CFreeformItem Part(P.x,P.y,Q.x,Q.y,R.x,R.y,S.x,S.y); Graphics()->QuadsDrawFreeform(&Part,1);
		}
		Graphics()->QuadsEnd();
		Text({X+52,Row.y,82,32},Materials[Index],12,Material==Index?Accent:White);
		char Number[4]; str_format(Number,sizeof(Number),"%d",Index+1); Text({X+137,Row.y,15,32},Number,10,Ink,TEXTALIGN_MR);
	}
	Line({X+22,Y+410,137,1}); Text({X+23,Y+425,145,32},"DDNet / iOS",10,Muted);
	Text({X+211,Y+18,245,34},apPages[m_AssistTab],12,White);
	if(m_AssistTab==0)
	{
		CUIRect Reset{X+480,Y+18,108,34};
		if(Ui()->DoButtonLogic(&s_Reset,0,&Reset,BUTTONFLAG_LEFT)) {g_Config.m_ClAimFov=DefaultConfig::ClAimFov;g_Config.m_ClAimRange=DefaultConfig::ClAimRange;g_Config.m_ClAimPrediction=DefaultConfig::ClAimPrediction;}
		Text(Reset,Localize("Reset"),12,Ui()->HotItem()==&s_Reset?Accent:Muted,TEXTALIGN_MC);
	}
	CUIRect Status{X+597,Y+18,103,34}; Status.Draw(Accent.WithAlpha(26.0f/255),IGraphics::CORNER_ALL,7);
	Text(Status,Client()->State()==IClient::STATE_ONLINE?Localize("Online", "SILT"):Localize("Offline", "SILT"),11,Accent,TEXTALIGN_MC);
	CUIRect Compact{X+716,Y+18,106,34}, Close{X+829,Y+18,35,34};
	if(Ui()->DoButtonLogic(&s_Compact,0,&Compact,BUTTONFLAG_LEFT)) {g_Config.m_ClAssistQuickBinds=1;if(Client()->State()==IClient::STATE_ONLINE) SetActive(false);else m_AssistTab=3;return;}
	Compact.Draw(White.WithAlpha(Ui()->HotItem()==&s_Compact?28.0f/255:13.0f/255),IGraphics::CORNER_ALL,7); Text(Compact,Localize("Mini HUD", "SILT"),12,White,TEXTALIGN_MC);
	if(Ui()->DoButtonLogic(&s_Close,0,&Close,BUTTONFLAG_LEFT)) {SetActive(false);return;}
	Icon(Close,"\xef\x84\x87",14,Ui()->HotItem()==&s_Close?Accent:Muted);
	MainView={X+211,Y+78,Shell.w-242,Shell.h-96};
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
		MainView.VSplitMid(&Left, &Right, 48.0f);
	auto NextColumn = [&]() { if(!Columns) Right = Left; };
	auto Card = [&](CUIRect &Column, const char *pTitle, float Height) {
		CUIRect Rect;
		Column.HSplitTop(Height, &Rect, &Column);
		Column.HSplitTop(10.0f, nullptr, &Column);
		Scroll.AddRect(Rect);
		CUIRect Title;
		Rect.HSplitTop(23.0f,&Title,&Rect);
		Text(Title,pTitle,10.5f,Accent);
		CUIRect Rule=Title; Rule.y=Title.y+Title.h; Line(Rule);
		Rect.HSplitTop(9.0f,nullptr,&Rect);
		return Rect;
	};
	auto Toggle = [&](CUIRect &View, int *pValue, const char *pLabel, const char *pTag = "") {
		CUIRect Row, Label, Switch, Tag;
		View.HSplitTop(28.0f, &Row, &View);
		if(Ui()->DoButtonLogic(pValue, *pValue, &Row, BUTTONFLAG_LEFT)) *pValue = !*pValue;
		Row.VSplitRight(30.0f, &Label, &Switch);
		Switch.HMargin(6.0f, &Switch);
		Label.VSplitRight(8.0f, &Label, nullptr);
		if(pTag[0])
		{
			Label.VSplitRight(34.0f, &Label, &Tag);
			Text(Tag, Localize(pTag, "SILT bind"), 7.5f, Muted, TEXTALIGN_MR);
		}
		Text(Label, pLabel, 11.0f, White);
		static std::map<const int *, float> s_Animations;
		auto [Iter, Inserted] = s_Animations.try_emplace(pValue, static_cast<float>(*pValue != 0));
		(void)Inserted;
		float &Value = Iter->second;
		Value += (static_cast<float>(*pValue != 0) - Value) * (1.0f - std::exp(-std::clamp(Client()->RenderFrameTime(), 0.0f, 0.1f) * 18.0f));
		Switch.Draw(ColorRGBA(mix(82.0f/255, Accent.r, Value), mix(80.0f/255, Accent.g, Value), mix(80.0f/255, Accent.b, Value), 1.0f), IGraphics::CORNER_ALL, 7.0f);
		CUIRect Knob{Switch.x + 2.0f + Value * 14.0f, Switch.y + 2.3f, 11.4f, 11.4f};
		Knob.Draw(ColorRGBA(mix(White.r,0.098f,Value),mix(White.g,0.09f,Value),mix(White.b,0.07f,Value),1), IGraphics::CORNER_ALL, 5.0f);
	};
	auto Slider = [&](CUIRect &View, int *pValue, const char *pLabel, int Min, int Max, const char *pUnit = "") {
		CUIRect Row, Label, Number, Track;
		View.HSplitTop(37.0f,&Row,&View);
		Row.VSplitRight(40.0f,&Label,&Number); Number.HMargin(8.5f,&Number);
		Label.VSplitRight(7.0f,&Label,nullptr);
		Label.VSplitRight(std::min(116.0f,Label.w*0.46f),&Label,&Track); Track.HMargin(7.0f,&Track);
		Number.Draw(White.WithAlpha(15.0f/255),IGraphics::CORNER_ALL,4);
		Text(Label,pLabel,11,White);
		char ValueText[40]; str_format(ValueText,sizeof(ValueText),"%d%s",*pValue,pUnit[0]==' '?"":pUnit); Text(Number,ValueText,10,White,TEXTALIGN_MC);
		const float Value=Ui()->DoScrollbarH(pValue,&Track,float(*pValue-Min)/(Max-Min),&Accent,false);
		*pValue=std::clamp(int(std::round(Min+Value*(Max-Min))),Min,Max);
		CUIRect Rail{Track.x+7,Track.y+Track.h*0.5f-1.5f,Track.w-14,3}; Rail.Draw(White.WithAlpha(50.0f/255),IGraphics::CORNER_ALL,1.5f);
		CUIRect Fill=Rail; Fill.w*=Value; if(Fill.w>0) Fill.Draw(Accent,IGraphics::CORNER_ALL,1.5f);
		CUIRect Knob{Rail.x+Rail.w*Value-4.4f,Rail.y-2.9f,8.8f,8.8f}; Knob.Draw(White,IGraphics::CORNER_ALL,4.4f);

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
	auto Function = [&](CUIRect &View, int *pValue, const char *pLabel, const char *pDescription) {
		CUIRect Row;
		View.HSplitTop(44.0f, &Row, &View);
		Row.HMargin(3.0f, &Row);
		const bool Hover = Ui()->MouseInside(&Row);
		if(Ui()->DoButtonLogic(pValue, *pValue, &Row, BUTTONFLAG_LEFT)) *pValue = !*pValue;
		Row.Draw(*pValue ? Accent.WithAlpha(Hover ? 0.15f : 0.09f) : White.WithAlpha(Hover ? 0.07f : 0.025f), IGraphics::CORNER_ALL, 5);
		CUIRect Label{Row.x+10, Row.y+3, Row.w-68, 17};
		Text(Label, pLabel, 11, *pValue ? White : Muted);
		Label.y += 17; Label.h = 14;
		Text(Label, pDescription, 8, Muted);
		CUIRect Switch{Row.x+Row.w-46, Row.y+10, 36, 18};
		Switch.Draw(*pValue ? Accent : White.WithAlpha(0.13f), IGraphics::CORNER_ALL, 9);
		CUIRect Knob{Switch.x+(*pValue ? 20.0f : 2.0f), Switch.y+2, 14, 14};
		Knob.Draw(*pValue ? Background.WithAlpha(1) : White, IGraphics::CORNER_ALL, 7);
	};
	if(m_AssistTab == 0)
	{
		auto A = Card(Left, Localize("FUNCTIONS", "Compact menu"), 232.0f);
		Function(A, &g_Config.m_ClAimFire, Localize("Fire aim", "Compact menu"), Localize("Correction while firing"));
		Function(A, &g_Config.m_ClAimHook, Localize("Hook aim", "Compact menu"), Localize("Correction when launching hook"));
		Function(A, &g_Config.m_ClLaserAim, Localize("Auto laser"), Localize("Laser aim and predicted self-unfreeze"));
		Function(A, &g_Config.m_ClAutoHammer, Localize("Auto hammer", "Compact menu"), Localize("Strike inside the selected zone"));
		Hint(A, Localize("Each function is independent.", "Compact menu"));
		NextColumn();
		auto B = Card(Right, Localize("SHARED AIM PARAMETERS", "Compact menu"), 232.0f);
		Slider(B, &g_Config.m_ClAimFov, Localize("Field of view"), 1, 360, "°");
		Slider(B, &g_Config.m_ClAimRange, Localize("Maximum distance"), 50, 2000);
		Toggle(B, &g_Config.m_ClAimPrediction, Localize("Target prediction"));
		Toggle(B, &g_Config.m_ClAimShowFov, Localize("Shared aim FOV", "Compact menu"));
		Hint(B, Localize("One FOV for fire, hook and laser.", "Compact menu"));
		Toggle(B, &g_Config.m_ClLaserRescue, Localize("Laser self-unfreeze"));
		const int RescueState = GameClient()->m_Controls.LaserRescueStatus(g_Config.m_ClDummy);
		Hint(B, Localize(RescueState == 2 ? "Self-unfreeze needs a rifle." : RescueState == 3 ? "Frozen: a new shot is blocked." :
									     RescueState == 4         ? "Preparing the rescue rifle." :
									     RescueState == 5         ? "Waiting for the return ray." :
									     RescueState == 6         ? "No useful return path found." :
									     RescueState == 7         ? "Server rules disable self-hits." :
									     RescueState == 8         ? "Waiting for weapon reload." :
													"Return shots are fired before freeze."));
		CUIRect Bottom = Columns ? MainView : Right;
		if(Columns) Bottom.y += 242.0f;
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
			Slider(Radius, &g_Config.m_ClHammerRadius, Localize("Radius", "SILT"), 5, 63);
		}
		else
		{
			Toggle(C, &g_Config.m_ClHammerAutoSwitch, Localize("Equip automatically"));
			Toggle(C, &g_Config.m_ClHammerShowRadius, Localize("Show activation zone"));
			Slider(C, &g_Config.m_ClHammerFov, Localize("Sector angle"), 1, 360, "°");
			Slider(C, &g_Config.m_ClHammerRadius, Localize("Radius", "SILT"), 5, 63);
		}
		auto Timing = Card(Bottom, Localize("AUTOMATIC HAMMER TIMING"), 200.0f);
		Toggle(Timing, &g_Config.m_ClHammerRandomTiming, Localize("Random strike pauses"));
		Slider(Timing, &g_Config.m_ClHammerIntervalMin, Localize("Minimum pause"), 100, 10000, " ms");
		Slider(Timing, &g_Config.m_ClHammerIntervalMax, Localize("Maximum pause"), 100, 10000, " ms");
		g_Config.m_ClHammerIntervalMax = std::max(g_Config.m_ClHammerIntervalMin, g_Config.m_ClHammerIntervalMax);
		Hint(Timing, Localize("Only automatic hammer; manual strikes stay immediate."));
	}
	else if(m_AssistTab == 1)
	{
		static CButtonContainer s_aMovementPages[4];
		const char *apMovementPages[] = {Localize("AVOID FREEZE"), Localize("Auto PvP"), Localize("Companion"), Localize("Dummy PvP")};
		CUIRect Sections = MainView;
		Choices(Sections, &g_Config.m_ClAssistMovementPage, apMovementPages, 4, s_aMovementPages);
		Left.y += 42;
		Right.y += 42;
		if(g_Config.m_ClAssistMovementPage == 0)
		{
			auto A = Card(Left, Localize("AVOID FREEZE"), 312.0f);
			Toggle(A, &g_Config.m_ClAvoidFreeze, Localize("Avoid freeze"), "AF");
			static CButtonContainer s_aProfiles[2];
			const char *apProfiles[] = {"KoG", "PvP 1×1"};
			Choices(A, &g_Config.m_ClAvoidFreezeProfile, apProfiles, 2, s_aProfiles);
			const bool Kog = g_Config.m_ClAvoidFreezeProfile == 0;
			Hint(A, Kog ? Localize("Soft braking. Manual hook and jump.") : Localize("Duel protection with adaptive braking."));
			Toggle(A, &g_Config.m_ClAvoidFreezePath, Localize("Path comparison"));
			Toggle(A, &g_Config.m_ClAvoidFreezeHook, Localize("While hooking"));
			if(!Kog)
			{
				Toggle(A, &g_Config.m_ClAvoidFreezeMode, Localize("Counter-steering"));
				Toggle(A, &g_Config.m_ClAvoidFreezePvp, Localize("PvP braking", "Compact menu"));
				Toggle(A, &g_Config.m_ClAvoidFreezeJump, Localize("Automatic jump"));
				Toggle(A, &g_Config.m_ClAvoidFreezeReleaseHook, Localize("Emergency hook release"));
				Toggle(A, &g_Config.m_ClAvoidFreezeRescueHook, Localize("Rescue hook", "Compact menu"));
			}
			NextColumn();
			auto B = Card(Right, Localize("FINE TUNING"), 312.0f);
			Slider(B, Kog ? &g_Config.m_ClAvoidKogLookahead : &g_Config.m_ClAvoidFreezeLookahead, Localize("Prediction (ms)", "SILT"), 80, Kog ? 320 : 800, " ms");
			Slider(B, Kog ? &g_Config.m_ClAvoidKogMargin : &g_Config.m_ClAvoidFreezeMargin, Localize("Safety margin"), 0, Kog ? 10 : 24);
			Slider(B, Kog ? &g_Config.m_ClAvoidKogGain : &g_Config.m_ClAvoidFreezeMinGain, Localize("Gain (ticks)", "SILT"), 1, 6, " t");
			if(!Kog)
				Slider(B, &g_Config.m_ClAvoidFreezeRescueTime, Localize("Hook hold (ms)", "SILT"), 400, 2500, " ms");
			Hint(B, Localize("Each profile keeps its own settings."));
		}
		else if(g_Config.m_ClAssistMovementPage == 1)
		{
			auto A = Card(Left, Localize("AUTO DUEL"), 312.0f);
			Function(A, &g_Config.m_ClAutoPvp, Localize("Auto PvP"), Localize("Move, hook and attack automatically"));
			Hint(A, Localize("Transfer strikes require predicted recapture."));
			Slider(A, &g_Config.m_ClAutoPvpRange, Localize("Opponent distance"), 200, 1400);
			Slider(A, &g_Config.m_ClAutoPvpPrediction, Localize("Prediction (ms)", "SILT"), 80, 400, " ms");
			if(g_Config.m_ClAutoPvpMap)
			{
				if(GameClient()->m_Controls.DuelMapTooLarge())
					Hint(A, Localize("Map exceeds analysis limit."));
				else if(GameClient()->m_Controls.DuelMapReady())
					Hint(A, Localize("Map analysis ready."));
				else if(Client()->State() == IClient::STATE_ONLINE)
				{
					char Status[96];
					str_format(Status, sizeof(Status), Localize("Scanning map: %d%%"), GameClient()->m_Controls.DuelMapProgress());
					Hint(A, Status);
				}
				else
					Hint(A, Localize("Connect to analyze the map."));
			}
			Toggle(A, &g_Config.m_ClAutoPvpRoam, Localize("Patrol while searching"));
			Toggle(A, &g_Config.m_ClAutoPvpTransit, Localize("Verified PvP freeze crossing"));
			NextColumn();
			auto B = Card(Right, Localize("CONTROL & OVERRIDE"), 312.0f);
			Toggle(B, &g_Config.m_ClAutoPvpFullControl, Localize("Full bot control"));
			Toggle(B, &g_Config.m_ClAutoPvpHook, Localize("Bot hook"));
			Toggle(B, &g_Config.m_ClAutoPvpJump, Localize("Bot jump"));
			Toggle(B, &g_Config.m_ClAutoPvpContain, Localize("Keep opponent frozen"));
			Toggle(B, &g_Config.m_ClAutoPvpMap, Localize("Automatic map analysis"));
			Toggle(B, &g_Config.m_ClAutoPvpTransfer, Localize("Hammer transfer to freeze"));
			Toggle(B, &g_Config.m_ClAutoPvpMotion, Localize("Active combat movement"));
			Toggle(B, &g_Config.m_ClAutoPvpTechnique, Localize("Hook and hammer captures"));
			if(!g_Config.m_ClAutoPvpFullControl)
				Slider(B, &g_Config.m_ClAutoPvpManualPause, Localize("Manual pause (ms)"), 200, 2000, " ms");
			Hint(B, g_Config.m_ClAutoPvpFullControl ? Localize("PVP returns control to you.") : Localize("Manual actions pause the bot."));
			Hint(B, Localize("PVP button toggles the bot."));
		}
		else if(g_Config.m_ClAssistMovementPage == 2)
		{
			auto A = Card(Left, Localize("Companion"), 312.0f);
			const bool WasCompanion = g_Config.m_ClCompanion != 0;
			Function(A, &g_Config.m_ClCompanion, Localize("Companion bot"), Localize("Tee and dummy travel to your marked point"));
			if(!WasCompanion && g_Config.m_ClCompanion) g_Config.m_ClDummyDuel = 0;
			Slider(A, &g_Config.m_ClCompanionDistance, Localize("Formation distance"), 32, 160);
			Slider(A, &g_Config.m_ClCompanionPrediction, Localize("Prediction (ms)", "SILT"), 80, 400, " ms");
			Slider(A, &g_Config.m_ClCompanionFlightReserve, Localize("Lift reserve above freeze"), 16, 160);
			Hint(A, Localize("Connect your dummy before enabling."));
			Hint(A, Localize("Drag the view, then press GO."));
			Hint(A, Localize("The center crosshair marks the destination."));
			const int Status = GameClient()->m_Controls.CompanionStatus();
			Hint(A, !Client()->DummyConnected() ? Localize("Companion: dummy not connected.") :
				Status == 9                 ? Localize("Companion: verified freeze crossing.") :
				Status == 10                ? Localize("Companion: waiting for thaw.") :
				Status == 6                 ? Localize("Both tees frozen: exit or thaw required.") :
				Status == 7                 ? Localize("Companion: unfreezing partner.") :
				Status == 8                 ? Localize("Companion: holding altitude.") :
				Status == 5                 ? Localize("Companion: mark a target with GO.") :
				Status == 4                 ? Localize("Companion: target reached.") :
				Status == 3                 ? Localize("Companion: scanning a route.") :
				Status == 1                 ? Localize("Companion: moving.") :
				Status == 2                 ? Localize("Companion: waiting for a safe plan.") :
							      Localize("Companion: ready."));
			NextColumn();
			auto B = Card(Right, Localize("COOPERATIVE ACTIONS"), 312.0f);
			Toggle(B, &g_Config.m_ClCompanionTargetMode, Localize("Travel to marked point"));
			Toggle(B, &g_Config.m_ClCompanionFlight, Localize("Fly together with free camera"));
			Toggle(B, &g_Config.m_ClCompanionHook, Localize("Companion hook"));
			Toggle(B, &g_Config.m_ClCompanionJump, Localize("Companion jump"));
			Toggle(B, &g_Config.m_ClCompanionHammer, Localize("Hammer unfreeze"));
			if(g_Config.m_ClCompanionFlight)
			{
				Toggle(B, &g_Config.m_ClCompanionFastRoutes, Localize("Fast route transitions"));
				Toggle(B, &g_Config.m_ClCompanionFreezeTransit, Localize("Verified freeze crossing"));
			}
			else
				Toggle(B, &g_Config.m_ClCompanionBoost, Localize("Airborne hammer boost"));
			Hint(B, g_Config.m_ClCompanionFreezeTransit && g_Config.m_ClCompanionFlight ? Localize("Crossings require a verified unfrozen exit.") : Localize("Both tees are checked for freeze risk."));
			Hint(B, Localize("Joint flight controls both tees."));
			Hint(B, Localize("Disable to restore camera and controls."));
		}
		else
		{
			auto A = Card(Left, Localize("Dummy PvP"), 312.0f);
			const bool WasDummyDuel = g_Config.m_ClDummyDuel != 0;
			Function(A, &g_Config.m_ClDummyDuel, Localize("Autonomous dummy"), Localize("Pursue the nearest opponent independently"));
			if(!WasDummyDuel && g_Config.m_ClDummyDuel)
			{
				g_Config.m_ClCompanion = 0;
				g_Config.m_ClAutoPvp = 0;
			}
			static CButtonContainer s_ConnectDummy;
			const char *apConnect[] = {Localize("Connect dummy")};
			int Connect = -1;
			if(Choices(A, &Connect, apConnect, 1, &s_ConnectDummy) && Client()->State() == IClient::STATE_ONLINE)
			{
				g_Config.m_ClDummyDuel = 1;
				g_Config.m_ClCompanion = 0;
				g_Config.m_ClAutoPvp = 0;
				Client()->ConnectDummyFleet(g_Config.m_ClDummyFleetCount);
			}
			Slider(A, &g_Config.m_ClDummyFleetCount, Localize("Dummy count"), 1, 5);
			char aFleetStatus[96];
			str_format(aFleetStatus, sizeof(aFleetStatus), Localize("Connected dummies: %d / %d"), Client()->FleetConnected(), g_Config.m_ClDummyFleetCount);
			Hint(A, aFleetStatus);
			Hint(A, Client()->DummyConnected() ? Localize("Dummy connected.") : Client()->DummyConnecting() ? Localize("Dummy connecting...") :
															  Localize("Connect to a server first."));
			Slider(A, &g_Config.m_ClDummyDuelRange, Localize("Opponent search"), 200, 12000);
			Hint(A, Localize("Your active tee remains under manual control."));
			NextColumn();
			auto B = Card(Right, Localize("DUMMY MOVEMENT"), 312.0f);
			Toggle(B, &g_Config.m_ClDummyDuelTransit, Localize("Verified solo freeze crossing"));
			Toggle(B, &g_Config.m_ClDummyDuelRoam, Localize("Patrol while searching"));
			Hint(B, Localize("No verified exit: seek a safe route."));
			Hint(B, Localize("Uses the shared PvP hook and hammer settings."));
			Hint(B, Localize("The server must allow six clients from one IP."));
			Hint(B, Localize("Extra connections start eight seconds apart."));
			Hint(B, Localize("Two to five dummies require protocol 0.6."));
			if(Client()->FleetError()[0])
				Hint(B, Localize(Client()->FleetError()));
		}
	}
	else if(m_AssistTab == 2)
	{
		static CButtonContainer s_aVisualPages[3];
		const char *apVisualPages[] = {Localize("Cosmic hook"), Localize("INDICATORS", "Compact menu"), Localize("Character effects")};
		CUIRect Sections = MainView;
		Choices(Sections, &g_Config.m_ClAssistVisualPage, apVisualPages, 3, s_aVisualPages);
		Left.y += 42.0f;
		Right.y += 42.0f;
		if(g_Config.m_ClAssistVisualPage == 0)
		{
			auto A = Card(Left, Localize("HOOK STYLE", "Compact menu"), 390.0f);
			static CButtonContainer s_aStyles[13];
			const char *apStyles[] = {Localize("Original"), Localize("Nebula", "Compact menu"), Localize("Orbit", "Compact menu"), Localize("Comet"), Localize("Aurora"), Localize("Pulsar"), Localize("Galaxy"), Localize("Stardust"), Localize("Black hole"), Localize("Ion storm"), Localize("Astral web"), Localize("Solar wind"), Localize("Wormhole")};
			for(int Row = -1; Row < 4; ++Row)
			{
				const int Base = Row < 0 ? 0 : Row * 3 + 1;
				const int Count = Row < 0 ? 1 : 3;
				int Selection = g_Config.m_ClHookFxStyle >= Base && g_Config.m_ClHookFxStyle < Base + Count ? g_Config.m_ClHookFxStyle - Base : -1;
				if(Choices(A, &Selection, apStyles + Base, Count, s_aStyles + Base))
				{
					g_Config.m_ClHookFxStyle = Base + Selection;
					if(g_Config.m_ClHookFxStyle > 0) g_Config.m_ClAssistLastHookStyle = g_Config.m_ClHookFxStyle;
				}
			}
			CUIRect Preview;
			A.HSplitTop(120.0f, &Preview, &A);
			Preview.Draw(Background, IGraphics::CORNER_ALL, 3.0f);
			const auto Tint = HookEffects::ChainColor(color_cast<ColorRGBA>(ColorHSLA(g_Config.m_ClHookFxColor, true)), Client()->LocalTime(), g_Config.m_ClHookFxStyle, g_Config.m_ClHookFxSpeed).WithMultipliedAlpha(g_Config.m_ClHookFxAlpha / 100.0f);
			const vec2 End(Preview.x + Preview.w * 0.72f, Preview.y + 60);
			HookEffects::Render(Graphics(), vec2(Preview.x + 14, Preview.y + 82), End, Tint, Client()->LocalTime(), g_Config.m_ClHookFxStyle, g_Config.m_ClHookFxWidth, g_Config.m_ClHookFxSpeed);
			if(g_Config.m_ClHookFxImpact)
				HookEffects::RenderImpact(Graphics(), End, Tint, (0.15f + 0.55f * std::fmod(Client()->LocalTime(), 1.0f)) * g_Config.m_ClHookFxImpactTime / 1000.0f, g_Config.m_ClHookFxStyle, g_Config.m_ClHookFxImpactSize, g_Config.m_ClHookFxImpactTime / 1000.0f, g_Config.m_ClHookFxImpactMode);
			Toggle(A, &g_Config.m_ClHookFxOthers, Localize("Other players"));
			static CButtonContainer s_HookColor;
			Color(A, &s_HookColor, Localize("Chain color"), &g_Config.m_ClHookFxColor, DefaultConfig::ClHookFxColor);
			NextColumn();
			auto B = Card(Right, Localize("ENERGY & MOTION"), 390.0f);
			Slider(B, &g_Config.m_ClHookFxWidth, Localize("Ribbon width"), 1, 10);
			Slider(B, &g_Config.m_ClHookFxSpeed, Localize("Animation speed"), 0, 200);
			Slider(B, &g_Config.m_ClHookFxAlpha, Localize("Effect opacity"), 0, 100, "%");
			Toggle(B, &g_Config.m_ClHookFxImpact, Localize("Wall impact"));
			static CButtonContainer s_aImpactModes[10];
			const char *apImpactModes[] = {Localize("Theme effect"), Localize("Shockwave"), Localize("Shards"), Localize("Rune"), Localize("Vortex"), Localize("Lightning"), Localize("Plasma sphere"), Localize("Crystal burst"), Localize("Orbital gate"), Localize("Energy bloom")};
			for(int Row = 0; Row < 4; ++Row)
			{
				const int Count = std::min(3, 10 - Row * 3);
				int Selection = g_Config.m_ClHookFxImpactMode / 3 == Row ? g_Config.m_ClHookFxImpactMode % 3 : -1;
				if(Choices(B, &Selection, apImpactModes + Row * 3, Count, s_aImpactModes + Row * 3))
					g_Config.m_ClHookFxImpactMode = Row * 3 + Selection;
			}
			Slider(B, &g_Config.m_ClHookFxImpactSize, Localize("Impact radius"), 8, 64);
			Slider(B, &g_Config.m_ClHookFxImpactTime, Localize("Impact duration"), 200, 1400, " ms");
		}
		else if(g_Config.m_ClAssistVisualPage == 2)
		{
			auto A = Card(Left, Localize("RESPAWN & TRAIL"), 570.0f);
			Toggle(A, &g_Config.m_ClCosmeticSpawn, Localize("Respawn animation"));
			static CButtonContainer s_aSpawnStyles[3];
			const char *apSpawn[] = {Localize("Nova"), Localize("Portal"), Localize("Spiral")};
			Choices(A, &g_Config.m_ClCosmeticSpawnStyle, apSpawn, 3, s_aSpawnStyles);
			Slider(A, &g_Config.m_ClCosmeticSpawnSize, Localize("Spawn size"), 50, 200, "%");
			Slider(A, &g_Config.m_ClCosmeticSpawnTime, Localize("Spawn duration"), 200, 1600, " ms");
			Toggle(A, &g_Config.m_ClCosmeticTrail, Localize("Movement trail"));
			static CButtonContainer s_aTrailStyles[8];
			const char *apTrails[] = {Localize("Comet"), Localize("Double helix"), Localize("Stardust"), Localize("Sparks"), Localize("Wave"), Localize("Crystals"), Localize("Rainbow"), Localize("Orbit", "Compact menu")};
			for(int Row = 0; Row < 3; ++Row)
			{
				const int Base = Row * 3, Count = std::min(3, 8 - Base);
				int Choice = g_Config.m_ClCosmeticTrailStyle >= Base && g_Config.m_ClCosmeticTrailStyle < Base + Count ? g_Config.m_ClCosmeticTrailStyle - Base : -1;
				if(Choices(A, &Choice, apTrails + Base, Count, s_aTrailStyles + Base))
					g_Config.m_ClCosmeticTrailStyle = Base + Choice;
			}
			Slider(A, &g_Config.m_ClCosmeticTrailSize, Localize("Trail width"), 2, 24);
			Slider(A, &g_Config.m_ClCosmeticTrailTime, Localize("Trail lifetime"), 150, 2000, " ms");
			Slider(A, &g_Config.m_ClCosmeticTrailAlpha, Localize("Trail opacity"), 10, 100, "%");
			static CButtonContainer s_CosmeticColor;
			Color(A, &s_CosmeticColor, Localize("Effect tint"), &g_Config.m_ClCosmeticColor, DefaultConfig::ClCosmeticColor);
			NextColumn();
			auto B = Card(Right, Localize("CURSOR & SKIN"), 460.0f);
			Toggle(B, &g_Config.m_ClCosmeticCursor, Localize("Smooth cursor"));
			Slider(B, &g_Config.m_ClCosmeticCursorTime, Localize("Cursor response"), 10, 150, " ms");
			Hint(B, Localize("Visual smoothing; aim inputs stay immediate."));
			Toggle(B, &g_Config.m_ClAssistHideFov, Localize("Hide all FOV circles"));
			Hint(B, Localize("Target selection stays enabled."));
			Toggle(B, &g_Config.m_ClCosmeticRainbow, Localize("Iridescent skin"));
			Slider(B, &g_Config.m_ClCosmeticRainbowSpeed, Localize("Hue speed"), 5, 150);
			Slider(B, &g_Config.m_ClCosmeticRainbowSat, Localize("Skin saturation"), 10, 100, "%");
			Hint(B, Localize("Skin tint is visible only in your client."));
			CUIRect Preview;
			B.HSplitTop(80, &Preview, &B);
			Preview.Draw(Background, IGraphics::CORNER_ALL, 4);
			Cosmetics::CTrail Trail;
			const float Now = Client()->LocalTime();
			for(int I = 0; I < 40; ++I)
				Trail.Update(vec2(Preview.x + 10 + I * (Preview.w - 20) / 40, Preview.y + 40 + std::sin(I * 0.14f + Now) * 12), Now - (40 - I) * 0.018f, 1.0f);
			CosmeticEffects::RenderTrail(Graphics(), Trail, Now, 1.0f, g_Config.m_ClCosmeticTrailStyle, g_Config.m_ClCosmeticTrailSize * 0.6f, color_cast<ColorRGBA>(ColorHSLA(g_Config.m_ClCosmeticColor, true)).WithMultipliedAlpha(g_Config.m_ClCosmeticTrailAlpha / 100.0f));
		}
		else
		{
			CUIRect Bottom = Columns ? MainView : Right;
			if(Columns) Bottom.y += 34.0f;
			auto C = Card(Bottom, Localize("INDICATORS", "Compact menu"), Columns ? 190.0f : 295.0f);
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
	}
	else if(g_Config.m_ClAssistInterfacePage == 1)
	{
		auto A = Card(Left, Localize("BUTTON EDITOR"), 510.0f);
		static int s_Selected = 1, s_Loaded = -1, s_X = 0, s_Y = 0, s_Scale = 100, s_Show = 1, s_Result = 0;
		static CButtonContainer s_aButtons[9], s_Apply, s_Back;
		const char *apButtons[] = {Localize("MENU", "SILT bind"), Localize("FIRE", "SILT bind"), Localize("HOOK", "SILT bind"), Localize("LSR", "SILT bind"), Localize("HMR", "SILT bind"), Localize("AF", "SILT bind"), Localize("CHN", "SILT bind"), Localize("PVP", "SILT bind"), Localize("GO", "SILT bind")};
		for(int Row = 0; Row < 3; ++Row)
		{
			int Choice = s_Selected / 3 == Row ? s_Selected % 3 : -1;
			if(Choices(A, &Choice, apButtons + Row * 3, 3, s_aButtons + Row * 3))
				s_Selected = Row * 3 + Choice;
		}
		if(s_Loaded != s_Selected)
		{
			if(const auto Rect = GameClient()->m_TouchControls.AssistBindRect(s_Selected))
			{
				s_X = Rect->m_X / 1000;
				s_Y = Rect->m_Y / 1000;
				s_Scale = Rect->m_W * 100 / 58000;
			}
			s_Loaded = s_Selected;
			s_Result = 0;
		}
		s_Show = AssistBindings::Visible(s_Selected, g_Config);
		const int WasShown = s_Show;
		Toggle(A, &s_Show, Localize("Show this button"));
		if(s_Selected == 0)
			g_Config.m_ClAssistMenuVisible = s_Show;
		else if(s_Show)
			g_Config.m_ClAssistBindMask |= 1 << s_Selected;
		else
			g_Config.m_ClAssistBindMask &= ~(1 << s_Selected);
		if(!WasShown && s_Show)
		{
			g_Config.m_ClAssistPanelHidden = 0;
			g_Config.m_ClAssistQuickBinds = 1;
		}
		Slider(A, &s_X, Localize("Horizontal position"), 0, 1000);
		Slider(A, &s_Y, Localize("Vertical position"), 0, 1000);
		Slider(A, &s_Scale, Localize("Button size"), 50, 200, "%");
		const char *apApply[] = {Localize("Apply button layout")};
		int Apply = -1;
		if(Choices(A, &Apply, apApply, 1, &s_Apply))
			s_Result = GameClient()->m_TouchControls.SaveAssistBindRect(s_Selected, {s_X * 1000, s_Y * 1000, 58000 * s_Scale / 100, 60000 * s_Scale / 100}) ? 1 : -1;
		if(s_Result)
			Hint(A, Localize(s_Result > 0 ? "Button layout saved." : "Could not save button layout."));
		const char *apBack[] = {Localize("Back to interface")};
		int Back = -1;
		if(Choices(A, &Back, apBack, 1, &s_Back))
		{
			g_Config.m_ClAssistInterfacePage = 0;
			s_Loaded = -1;
		}
		NextColumn();
		auto B = Card(Right, Localize("LAYOUT PREVIEW"), 570.0f);
		Hint(B, Localize("Visibility does not disable the function."));
		Hint(B, Localize("Positions use 0-1000 screen coordinates."));
		CUIRect Canvas;
		B.HSplitTop(180, &Canvas, &B);
		Canvas.Draw(Background, IGraphics::CORNER_ALL, 4);
		for(int Id = 0; Id < 9; ++Id)
			if(const auto Rect = GameClient()->m_TouchControls.AssistBindRect(Id))
			{
				const int W = Id == s_Selected ? 58000 * s_Scale / 100 : Rect->m_W, H = Id == s_Selected ? 60000 * s_Scale / 100 : Rect->m_H;
				const int X = Id == s_Selected ? std::min(s_X * 1000, 1000000 - W) : Rect->m_X, Y = Id == s_Selected ? std::min(s_Y * 1000, 1000000 - H) : Rect->m_Y;
				CUIRect R{Canvas.x + X * Canvas.w / 1000000, Canvas.y + Y * Canvas.h / 1000000, W * Canvas.w / 1000000, H * Canvas.h / 1000000};
				R.Draw(Accent.WithAlpha(AssistBindings::Visible(Id, g_Config) ? 0.8f : 0.15f), IGraphics::CORNER_ALL, 2);
				Text(R, apButtons[Id], 5, White, TEXTALIGN_MC);
			}
		static CButtonContainer s_Drag, s_AddAll, s_RemoveAll;
		const char *apDrag[] = {Localize("Move floating buttons")};
		int Drag = -1;
		if(Choices(B, &Drag, apDrag, 1, &s_Drag))
		{
			s_Loaded = -1;
			m_AssistFloatingEditor = true;
			GameClient()->m_TouchControls.CancelFloatingEditor();
		}
		const char *apAdd[] = {Localize("Add all buttons")};
		int Add = -1;
		if(Choices(B, &Add, apAdd, 1, &s_AddAll))
		{
			g_Config.m_ClAssistBindMask = 511;
			g_Config.m_ClAssistMenuVisible = 1;
			g_Config.m_ClAssistQuickBinds = 1;
			g_Config.m_ClAssistPanelHidden = 0;
		}
		const char *apRemove[] = {Localize("Remove all function buttons")};
		int Remove = -1;
		if(Choices(B, &Remove, apRemove, 1, &s_RemoveAll))
			g_Config.m_ClAssistBindMask = 0;
		Toggle(B, &g_Config.m_ClAssistPanelHidden, Localize("Hide the entire button panel"));
		Hint(B, Localize("Restore it from Settings: Open Cheat menu."));
		Hint(B, Localize("Or hold four fingers for two seconds in game."));
	}
	else
	{
		auto A = Card(Left, Localize("ON-SCREEN BINDS", "Compact menu"), 176.0f);
		Toggle(A, &g_Config.m_ClAssistQuickBinds, Localize("Show compact buttons", "Compact menu"));
		Slider(A, &g_Config.m_ClAssistQuickAlpha, Localize("Opacity", "SILT"), 25, 100, "%");
		CUIRect Preview;
		A.HSplitTop(29.0f, &Preview, &A);
		const float Height=std::min(Preview.h,Preview.w/static_cast<float>(AssistBindings::COUNT)*0.6f);
		Preview.y+=(Preview.h-Height)*0.5f; Preview.h=Height;
		GameClient()->m_TouchControls.RenderAssistBindPreview(Preview);
		Hint(A, Localize("Separate button for each function.", "Compact menu"));
		auto B = Card(Left, Localize("APPEARANCE", "Compact menu"), 174.0f);
		static CButtonContainer s_aColors[7];
		Color(B, &s_aColors[0], Localize("Accent color"), &g_Config.m_ClAssistAccentColor, DefaultConfig::ClAssistAccentColor);
		Color(B, &s_aColors[1], Localize("Preview background", "SILT"), &g_Config.m_ClAssistBackgroundColor, DefaultConfig::ClAssistBackgroundColor);
		static CButtonContainer s_aMarkerStyles[2];
		const char *apMarkers[] = {Localize("Ring", "Compact menu"), Localize("Brackets", "Compact menu")};
		Choices(B, &g_Config.m_ClAssistOrbit, apMarkers, 2, s_aMarkerStyles);
		Toggle(B, &g_Config.m_ClAssistParticles, Localize("Background particles", "Compact menu"));
		NextColumn();
		auto C = Card(Right, Localize("OVERLAY PALETTE"), 260.0f);
		Color(C, &s_aColors[2], Localize("Shared aim FOV", "Compact menu"), &g_Config.m_ClAimColor, DefaultConfig::ClAimColor);
		Color(C, &s_aColors[3], Localize("Hammer zone"), &g_Config.m_ClHammerColor, DefaultConfig::ClHammerColor);
		Color(C, &s_aColors[4], Localize("Target markers"), &g_Config.m_ClAssistTargetColor, DefaultConfig::ClAssistTargetColor);
		Color(C, &s_aColors[5], Localize("Safe trajectory"), &g_Config.m_ClAvoidFreezeColor, DefaultConfig::ClAvoidFreezeColor);
		Color(C, &s_aColors[6], Localize("Hook chain"), &g_Config.m_ClHookFxColor, DefaultConfig::ClHookFxColor);
		static CButtonContainer s_EditButtons;
		const char *apEdit[] = {Localize("Customize individual buttons")};
		int Edit = -1;
		if(Choices(C, &Edit, apEdit, 1, &s_EditButtons))
			g_Config.m_ClAssistInterfacePage = 1;
	}
	Scroll.End();
}
