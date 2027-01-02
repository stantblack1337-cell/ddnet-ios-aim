#ifndef GAME_CLIENT_COMPONENTS_ASSIST_BINDINGS_H
#define GAME_CLIENT_COMPONENTS_ASSIST_BINDINGS_H

#include <engine/shared/config.h>
#include <array>
#include <string_view>

namespace AssistBindings
{
	enum EId
	{
		MENU,
		FIRE,
		HOOK,
		LASER,
		HAMMER,
		FREEZE,
		CHAIN,
		PVP,
		COUNT
	};
struct SBinding { const char *m_pLabel; const char *m_pCommand; };
inline constexpr std::array<SBinding, COUNT> Buttons = {{{"MENU", "+assist_menu"}, {"FIRE", "+assist_fire"}, {"HOOK", "+assist_hook"}, {"LSR", "+assist_laser"}, {"HMR", "+assist_hammer"}, {"AF", "+assist_freeze"}, {"CHN", "+assist_chain"}, {"PVP", "+assist_pvp"}}};
struct SRect { int m_X, m_Y, m_W, m_H; };
constexpr SRect DefaultRect(int Id) { return {500000 + Id * 62000, 15000, 58000, 60000}; }
inline int Find(std::string_view Command)
{
	for(int Id = 0; Id < COUNT; ++Id)
		if(Command == Buttons[Id].m_pCommand)
			return Id;
	return -1;
}
inline int TouchId(std::string_view Command)
{
	return Command == "+companion_target" ? COUNT : Find(Command);
}
inline bool Visible(int Id, const CConfig &Config)
{
	return (Id == MENU && Config.m_ClAssistMenuVisible) || (Id > 0 && Id <= COUNT && (Config.m_ClAssistBindMask & (1 << Id)) != 0);
}
inline bool Display(int Id, const CConfig &Config)
{
	return Id < 0 ? Config.m_ClTouchControls != 0 : !Config.m_ClAssistPanelHidden && Visible(Id, Config) && (Id == MENU || Config.m_ClAssistQuickBinds);
}
inline int Priority(int Id)
{
	return Id == MENU ? 2 : Id >= 0 ? 1 :
					  0;
}
// -1 is empty space; -2 is an ambiguous overlap at the highest priority.
template<typename FId, typename FHit>
int HitWinner(int Count, FId IdAt, FHit HitAt)
{
	int Winner = -1, Highest = -1;
	bool Ambiguous = false;
	for(int I = 0; I < Count; ++I)
	{
		if(!HitAt(I))
			continue;
		const int P = Priority(IdAt(I));
		if(P > Highest)
		{
			Highest = P;
			Winner = I;
			Ambiguous = false;
		}
		else if(P == Highest)
			Ambiguous = true;
	}
	return Ambiguous ? -2 : Winner;
}
inline int *Value(int Id, CConfig &Config)
{
	switch(Id)
	{
	case FIRE: return &Config.m_ClAimFire;
	case HOOK: return &Config.m_ClAimHook;
	case LASER: return &Config.m_ClLaserAim;
	case HAMMER: return &Config.m_ClAutoHammer;
	case FREEZE: return &Config.m_ClAvoidFreeze;
	case PVP: return &Config.m_ClAutoPvp;
	case CHAIN: return &Config.m_ClHookFxStyle;
	default: return nullptr;
	}
}
inline bool Active(int Id, CConfig &Config)
{
	const int *pValue = Value(Id, Config);
	return pValue && *pValue != 0;
}
inline bool Toggle(int Id, CConfig &Config)
{
	int *pValue = Value(Id, Config);
	if(!pValue)
		return false;
	if(Id == CHAIN)
	{
		if(*pValue > 0)
		{
			Config.m_ClAssistLastHookStyle = *pValue;
			*pValue = 0;
		}
		else
			*pValue = Config.m_ClAssistLastHookStyle;
	}
	else
		*pValue = !*pValue;
	return true;
}
inline void Migrate(CConfig &Config)
{
	if(Config.m_ClAimLayoutVersion)
		return;
	if(!Config.m_ClAimEnabled)
	{
		Config.m_ClAimFire = 0;
		Config.m_ClAimHook = 0;
		if(Config.m_ClLaserAim)
		{
			Config.m_ClAimFov = Config.m_ClLaserFov;
			Config.m_ClAimRange = Config.m_ClLaserRange;
			Config.m_ClAimPrediction = Config.m_ClLaserPrediction;
			Config.m_ClAimShowFov = Config.m_ClLaserShowFov;
			Config.m_ClAimColor = Config.m_ClLaserColor;
		}
	}
	if(!Config.m_ClAssistVisuals)
	{
		if(Config.m_ClHookFxStyle > 0) Config.m_ClAssistLastHookStyle = Config.m_ClHookFxStyle;
		Config.m_ClAimShowFov = Config.m_ClHammerShowRadius = Config.m_ClAssistShowTargets = 0;
		Config.m_ClAssistBoxes = Config.m_ClAssistLines = Config.m_ClAssistVelocity = Config.m_ClAssistCrosshair = 0;
		Config.m_ClAvoidFreezePath = Config.m_ClHookFxStyle = 0;
	}
	Config.m_ClAimLayoutVersion = 1;
}
}
#endif
