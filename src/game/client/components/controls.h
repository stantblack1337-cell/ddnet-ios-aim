/* (c) Magnus Auvinen. See licence.txt in the root of the distribution for more information. */
/* If you are missing that file, acquire a complete release at teeworlds.com.                */
#ifndef GAME_CLIENT_COMPONENTS_CONTROLS_H
#define GAME_CLIENT_COMPONENTS_CONTROLS_H

#include "avoid_helpers.h"
#include "companion.h"
#include "duel_arena.h"
#include "duel_containment.h"
#include "duel_helpers.h"
#include "flight_view.h"
#include "freeze_transit.h"
#include "hammer_helpers.h"
#include "laser_rescue.h"
#include "pair_flight.h"

#include <base/vmath.h>

#include <engine/client.h>
#include <engine/console.h>

#include <generated/protocol.h>

#include <game/client/component.h>

class CControls : public CComponent
{
public:
	float GetMinMouseDistance() const;
	float GetMaxMouseDistance() const;

	enum class EMouseInputType
	{
		ABSOLUTE,
		RELATIVE,
		AUTOMATED,
	};

	vec2 m_aMousePos[NUM_DUMMIES];
	vec2 m_aMousePosOnAction[NUM_DUMMIES];
	vec2 m_aTargetPos[NUM_DUMMIES];

	EMouseInputType m_aMouseInputType[NUM_DUMMIES];

	int m_aAmmoCount[NUM_WEAPONS];

	int64_t m_LastSendTime;
	CNetObj_PlayerInput m_aInputData[NUM_DUMMIES];
	CNetObj_PlayerInput m_aLastData[NUM_DUMMIES];
	int m_aInputDirectionLeft[NUM_DUMMIES];
	int m_aInputDirectionRight[NUM_DUMMIES];
	int m_aShowHookColl[NUM_DUMMIES];

	CControls();
	int Sizeof() const override { return sizeof(*this); }

	void OnReset() override;
	void OnRender() override;
	void OnMessage(int MsgType, void *pRawMsg) override;
	bool OnCursorMove(float x, float y, IInput::ECursorType CursorType) override;
	void OnConsoleInit() override;
	virtual void OnPlayerDeath();

	int SnapInput(int *pData);
	bool CompanionInput(CNetObj_PlayerInput &Input);
	void SetCompanionTarget();
	bool PairFlightInput(CNetObj_PlayerInput &Input, bool Inactive);
	bool CompanionFreeCamera() const;
	void CompanionPan(vec2 Delta);
	void CompanionCamera(vec2 &Center, float Dt);
	int CompanionStatus() const { return m_CompanionStatus; }
	void ClampMousePos();
	void ResetInput(int Dummy);
	void RenderAssistVisuals();
	bool IndependentDuelInput(CNetObj_PlayerInput &Input, CGameWorld &World, int Slot);
	void EnsureDuelArena() { UpdateDuelArena(); }
	const Duel::CArena &DuelArena() const { return m_DuelArena; }
	int CurrentDuelTarget(int Slot) const { return Slot >= 0 && Slot < NUM_DUMMIES ? m_aDuelTarget[Slot] : -1; }
	int DuelMapProgress() const { return m_DuelArena.Progress(); }
	int LaserRescueStatus(int Dummy) const { return Dummy >= 0 && Dummy < NUM_DUMMIES ? m_aLaserRescueStatus[Dummy] : 0; }
	bool DuelMapReady() const { return m_DuelArena.Ready(); }
	bool DuelMapTooLarge() const { return m_DuelArena.Stage() == Duel::CArena::EStage::TOO_LARGE; }

private:
	Companion::CPlan m_CompanionPlan;
	PairFlight::CPlan m_PairPlan;
	FreezeTransit::CPlan m_TransitPlan;
	int m_TransitTick = -1, m_TransitScanTick = -1;
	unsigned m_TransitSettings = 0;
	vec2 m_TransitScanOrigin{};
	bool ApplyFreezeTransit(CNetObj_PlayerInput &Input, bool Inactive);
	void ResetFreezeTransit();
	PairFlight::CView m_FlightView;
	int m_PairTick = -1;
	vec2 m_PairHold{};
	bool m_PairHasHold = false;
	bool m_PairHolding = false;
	unsigned m_PairSettings = 0;
	bool m_aPairOwned[NUM_DUMMIES]{};
	vec2 m_CompanionTarget{};
	bool m_CompanionHasTarget = false;
	Duel::CArena::CRoute m_CompanionRoute;
	int m_CompanionRouteTick = -1;
	int m_CompanionTick = -1, m_CompanionHelper = -1, m_CompanionLeader = -1, m_CompanionStatus = 0;
	unsigned m_CompanionSettings = 0;
	bool m_CompanionOwned = false;
	bool ApplyAutoDuel(int Slot = -1, CGameWorld *pWorld = nullptr);
	bool DummyDuelInput(CNetObj_PlayerInput &Input);
	bool m_DummyDuelOwned = false;

	struct CDuelTransit
	{
		FreezeTransit::CSoloPlan m_Plan;
		int m_Tick = -1, m_Scan = -1, m_Player = -1, m_Target = -2;
		vec2 m_Goal{};
	};
	CDuelTransit m_aSoloTransit[NUM_DUMMIES];
	bool m_aDuelTransitActive[NUM_DUMMIES]{};
	struct CPatrol
	{
		bool m_HasGoal = false;
		vec2 m_Goal{}, m_Previous{};
		int m_Start = -1, m_Scan = -1, m_Tick = -1, m_Stuck = 0, m_RecentCount = 0, m_RecentNext = 0;
		unsigned m_Sequence = 0;
		std::array<int, 8> m_Recent{};
	};
	CPatrol m_aPatrol[NUM_DUMMIES];
	bool ApplySoloTransit(CNetObj_PlayerInput &Input, int Slot, int Target, vec2 Goal, CGameWorld *pWorld = nullptr);
	bool ApplyPatrol(CNetObj_PlayerInput &Input, int Slot, bool Enabled, CGameWorld *pWorld = nullptr);
	void UpdateDuelArena();
	vec2 DuelWaypoint(vec2 Origin, vec2 Goal, int Dummy, int Tick, int HookReach);
	Duel::CArena m_DuelArena;
	int m_ArenaScanTick = -1;
	struct CDuelRoute
	{
		Duel::CArena::CRoute m_Path;
		int m_Goal = -1, m_LastPlan = -1, m_Stuck = 0, m_Tick = -1;
		vec2 m_Previous{};
	};
	CDuelRoute m_aDuelRoute[NUM_DUMMIES];
	Duel::CSequence m_aDuelSequence[NUM_DUMMIES];
	bool m_aDuelTerrainPlan[NUM_DUMMIES]{};
	Duel::CContainment m_aDuelContainment[NUM_DUMMIES];
	bool m_aDuelProtect[NUM_DUMMIES]{};
	vec2 m_aDuelGoal[NUM_DUMMIES]{};
	int m_aDuelTarget[NUM_DUMMIES] = {-1, -1};
	int m_aDuelCachedTarget[NUM_DUMMIES] = {-1, -1};
	int m_aDuelTick[NUM_DUMMIES] = {-1, -1};
	bool m_aDuelOwnsInput[NUM_DUMMIES]{};
	bool m_aDuelStrike[NUM_DUMMIES]{};
	int m_aDuelFireTick[NUM_DUMMIES] = {-1, -1};
	int m_aDuelResume[NUM_DUMMIES]{};
	int m_aDuelManualWeapon[NUM_DUMMIES] = {-1, -1};
	vec2 m_aDuelOrigin[NUM_DUMMIES]{};
	vec2 m_aDuelEnemyPos[NUM_DUMMIES]{};
	vec2 m_aDuelVelocity[NUM_DUMMIES]{};
	vec2 m_aDuelEnemyVelocity[NUM_DUMMIES]{};
	unsigned m_aDuelSettings[NUM_DUMMIES]{};
	int m_aDuelSafe[NUM_DUMMIES]{};
	CNetObj_PlayerInput m_aDuelPlan[NUM_DUMMIES]{};
	void ApplyAim();
	bool ApplyAutoHammer();
	bool ApplyLaserAim();
	bool ApplyLaserRescue(int ManualFire);
	LaserRescue::CPlan m_aLaserRescuePlan[NUM_DUMMIES];
	int m_aLaserRescueScan[NUM_DUMMIES] = {-1, -1};
	int m_aLaserRescueUntil[NUM_DUMMIES] = {-1, -1};
	int m_aLaserRescueReturn[NUM_DUMMIES] = {-1, -1};
	int m_aLaserRescueShot[NUM_DUMMIES] = {-1, -1};
	int m_aLaserRescueStatus[NUM_DUMMIES]{};
	bool m_aLaserOwnsFire[NUM_DUMMIES]{};
	CNetObj_PlayerInput m_aLaserRescueInput[NUM_DUMMIES]{};
	vec2 m_aLaserRescueOrigin[NUM_DUMMIES]{}, m_aLaserRescueVelocity[NUM_DUMMIES]{};
	void ApplyAvoidFreeze();
	int m_aLaserTarget[NUM_DUMMIES] = {-1, -1};
	int m_aAvoidEvalTick[NUM_DUMMIES] = {-1, -1};
	CNetObj_PlayerInput m_aAvoidInput[NUM_DUMMIES]{};
	int m_aAvoidDirection[NUM_DUMMIES]{};
	int m_aAvoidJump[NUM_DUMMIES]{};
	int m_aAvoidHook[NUM_DUMMIES]{};
	vec2 m_aAvoidVelocity[NUM_DUMMIES]{};
	vec2 m_aAvoidTarget[NUM_DUMMIES]{};
	vec2 m_aRescueAnchor[NUM_DUMMIES]{};
	bool m_aRescueActive[NUM_DUMMIES]{};
	int m_aRescueStartTick[NUM_DUMMIES]{};
	unsigned m_aAvoidSettings[NUM_DUMMIES]{};
	vec2 m_aaAvoidBaseline[NUM_DUMMIES][Assist::MaxFreezeTicks + 1]{};
	int m_aAvoidBaselineCount[NUM_DUMMIES]{};
	int m_aAvoidSafeTicks[NUM_DUMMIES]{};
	int m_aAvoidHorizonTicks[NUM_DUMMIES]{};
	bool m_aAvoidChanged[NUM_DUMMIES]{};
	vec2 m_aAvoidOrigin[NUM_DUMMIES]{};
	vec2 m_aaAvoidPath[NUM_DUMMIES][Assist::MaxFreezeTicks + 1]{};
	int m_aAvoidPathCount[NUM_DUMMIES]{};
	Assist::CFireComposer m_aHammerFire[NUM_DUMMIES];
	Assist::CRareHammerCadence m_aRareHammer[NUM_DUMMIES];
	int64_t m_aNextHammerTime[NUM_DUMMIES]{};
	int m_aAimTarget[NUM_DUMMIES] = {-1, -1};
	int m_aHammerTarget[NUM_DUMMIES] = {-1, -1};
	static void ConKeyInputState(IConsole::IResult *pResult, void *pUserData);
	static void ConKeyInputCounter(IConsole::IResult *pResult, void *pUserData);
	static void ConKeyInputSet(IConsole::IResult *pResult, void *pUserData);
	static void ConKeyInputNextPrevWeapon(IConsole::IResult *pResult, void *pUserData);
};
#endif
