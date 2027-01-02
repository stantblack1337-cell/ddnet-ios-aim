#include "client.h"

#include <base/log.h>
#include <base/mem.h>
#include <base/str.h>
#include <base/time.h>

#include <engine/map.h>
#include <engine/message.h>
#include <engine/shared/compression.h>
#include <engine/shared/protocol.h>
#include <engine/shared/uuid_manager.h>

#include <generated/protocol.h>

#include <algorithm>
#include <limits>

namespace
{
	constexpr int FleetConnectDelaySeconds = 8;
}

void CClient::StopFleetPeer(int Index, const char *pReason)
{
	if(Index < 0 || Index >= 4)
		return;
	m_aNetClient[CONN_BOT_FIRST + Index].Disconnect(pReason);
	m_apFleet[Index].reset();
	GameClient()->OnFleetDisconnect(Index);
}
void CClient::StopFleet()
{
	m_FleetWanted = 0;
	for(int Index = 0; Index < 4; ++Index)
		StopFleetPeer(Index, "fleet disconnected");
}
int CClient::FleetConnected() const
{
	int Count = DummyConnected() ? 1 : 0;
	for(const auto &p : m_apFleet)
		Count += p && p->m_LocalId >= 0;
	return Count;
}
int CClient::FleetClientId(int Index) const
{
	return Index >= 0 && Index < 4 && m_apFleet[Index] ? m_apFleet[Index]->m_LocalId : -1;
}
void CClient::ConnectDummyFleet(int Count)
{
	str_copy(m_aFleetError, "");
	if(State() != IClient::STATE_ONLINE || !GameClient()->Map()->IsLoaded())
	{
		str_copy(m_aFleetError, "Connect to a server first.");
		return;
	}
	if(!DummyAllowed())
	{
		str_copy(m_aFleetError, "This server does not allow dummies.");
		return;
	}
	Count = std::clamp(Count, 1, 5);
	g_Config.m_ClDummyFleetCount = Count;
	if(IsSixup() && Count > 1)
	{
		str_copy(m_aFleetError, "Extra dummies currently require protocol 0.6.");
		return;
	}
	m_FleetWanted = Count - 1;
	for(int Index = 0; Index < m_FleetWanted; ++Index)
		if(m_apFleet[Index] && m_apFleet[Index]->m_Failed)
			StopFleetPeer(Index, "explicit reconnect");
	for(int Index = m_FleetWanted; Index < 4; ++Index)
		StopFleetPeer(Index, "fleet resized");
	m_LastFleetConnect = time_get();
	DummyConnect();
}
void CClient::PumpFleet()
{
	if(m_FleetWanted <= 0 || State() != IClient::STATE_ONLINE || IsSixup() || !GameClient()->Map()->IsLoaded())
		return;
	const int64_t Now = time_get();
	for(int Index = 0; Index < m_FleetWanted; ++Index)
	{
		const int Conn = CONN_BOT_FIRST + Index;
		if(!m_apFleet[Index])
		{
			if(!DummyConnected() || Now - m_LastFleetConnect < FleetConnectDelaySeconds * time_freq())
				continue;
			m_apFleet[Index] = std::make_unique<CFleetPeer>();
			m_aNetClient[Conn].Connect(m_aNetClient[CONN_MAIN].ServerAddress(), 1);
			m_LastFleetConnect = Now;
		}
		auto &Peer = *m_apFleet[Index];
		if(Peer.m_Failed)
			continue;
		if(m_aNetClient[Conn].State() == NETSTATE_OFFLINE)
		{
			str_format(m_aFleetError, sizeof(m_aFleetError), "Dummy %d: %s", Index + 2, m_aNetClient[Conn].ErrorString());
			Peer.m_LocalId = -1;
			Peer.m_Failed = true;
			GameClient()->OnFleetDisconnect(Index);
			continue; // An explicit new connect request is required after server refusal.
		}
		if(m_aNetClient[Conn].State() == NETSTATE_ONLINE && !Peer.m_Info)
		{
			SendInfo(Conn);
			Peer.m_Info = true;
		}
		if(Peer.m_LocalId >= 0 && Peer.m_Ack >= 0 && Now - Peer.m_LastSnapshotTime < time_freq() / 2)
		{
			const int Tick = std::max(Peer.m_Ack + 1, PredGameTick(g_Config.m_ClDummy));
			if(Tick > Peer.m_LastInput && Tick <= Peer.m_Ack + 25)
				for(int Step = std::max(Peer.m_LastInput + 1, Tick - 3); Step <= Tick; ++Step)
					SendFleetInput(Index, Step, true);
		}
		else if(Peer.m_LastInput >= 0 && Now - Peer.m_LastSnapshotTime >= time_freq() / 2 && Peer.m_Input[6] != 0)
		{
			const int Fire = Peer.m_Input[4];
			Peer.m_Input.fill(0);
			Peer.m_Input[2] = -1;
			Peer.m_Input[4] = (Fire + (Fire & 1)) & INPUT_STATE_MASK;
			SendFleetInput(Index, std::max(Peer.m_LastInput + 1, PredGameTick(g_Config.m_ClDummy)), false);
		}
	}
}
void CClient::ProcessFleetPacket(CNetChunk *pPacket, int Index)
{
	if(Index < 0 || Index >= 4 || !m_apFleet[Index] || IsSixup())
		return;
	auto &Peer = *m_apFleet[Index];
	const int Conn = CONN_BOT_FIRST + Index;
	CUnpacker Unpacker;
	Unpacker.Reset(pPacket->m_pData, pPacket->m_DataSize);
	int Msg;
	bool System;
	CUuid Uuid;
	CMsgPacker Answer(NETMSG_EX, true);
	const int Result = UnpackMessageId(&Msg, &System, &Uuid, &Unpacker, &Answer);
	if(Result == UNPACKMESSAGE_ERROR)
		return;
	if(Result == UNPACKMESSAGE_ANSWER)
		SendMsg(Conn, &Answer, MSGFLAG_VITAL);
	if(System && Msg == NETMSG_MAP_CHANGE)
	{
		const char *pMap = Unpacker.GetString(CUnpacker::SANITIZE_CC);
		const unsigned Crc = Unpacker.GetInt();
		const int Size = Unpacker.GetInt();
		if(Unpacker.Error() || Size <= 0 || str_comp(pMap, GameClient()->Map()->BaseName()) || Crc != GameClient()->Map()->Crc())
		{
			str_copy(m_aFleetError, "Extra dummy map differs from the active map.");
			m_aNetClient[Conn].Disconnect("map mismatch");
			Peer.m_Failed = true;
			Peer.m_LocalId = -1;
			GameClient()->OnFleetDisconnect(Index);
			return;
		}
		Peer.m_Storage.PurgeAll();
		Peer.m_Ack = -1;
		Peer.m_LocalId = -1;
		Peer.m_RecvTick = -1;
		Peer.m_Parts = 0;
		SendReady(Conn);
	}
	else if(System && Msg == NETMSG_CON_READY && !Peer.m_Started)
	{
		char aName[64];
		str_format(aName, sizeof(aName), "[D%d] %s", Index + 2, DummyName());
		CNetMsg_Cl_StartInfo Info;
		Info.m_pName = aName;
		Info.m_pClan = g_Config.m_ClDummyClan;
		Info.m_Country = g_Config.m_ClDummyCountry;
		Info.m_pSkin = g_Config.m_ClDummySkin;
		Info.m_UseCustomColor = g_Config.m_ClDummyUseCustomColor;
		Info.m_ColorBody = g_Config.m_ClDummyColorBody;
		Info.m_ColorFeet = g_Config.m_ClDummyColorFeet;
		CMsgPacker Packer(&Info);
		Info.Pack(&Packer);
		SendMsg(Conn, &Packer, MSGFLAG_VITAL | MSGFLAG_FLUSH);
		Peer.m_Started = true;
	}
	else if(!System && Msg == NETMSGTYPE_SV_READYTOENTER && !Peer.m_Entered)
	{
		SendEnterGame(Conn);
		Peer.m_Entered = true;
	}
	else if(!System && Msg == NETMSGTYPE_SV_TUNEPARAMS)
	{
		int aTuning[128];
		int Count = 0;
		while(Count < 128)
		{
			const int Value = Unpacker.GetInt();
			if(Unpacker.Error())
				break;
			aTuning[Count++] = Value;
		}
		if(Count > 0)
			GameClient()->OnFleetTuning(Index, aTuning, Count);
	}
	else if(System && Msg == NETMSG_PING)
	{
		CMsgPacker Reply(NETMSG_PING_REPLY, true);
		SendMsg(Conn, &Reply, MSGFLAG_FLUSH);
	}
	else if(System && (Msg == NETMSG_SNAP || Msg == NETMSG_SNAPSINGLE || Msg == NETMSG_SNAPEMPTY))
	{
		const int Tick = Unpacker.GetInt();
		const int DeltaDistance = Unpacker.GetInt();
		if(Unpacker.Error() || Tick < 0 || Tick > std::numeric_limits<int>::max() - 25 || DeltaDistance < 0 || static_cast<int64_t>(DeltaDistance) > static_cast<int64_t>(Tick) + 1)
			return;
		const int Delta = Tick - DeltaDistance;
		int Parts = 1, Part = 0;
		if(Msg == NETMSG_SNAP)
		{
			Parts = Unpacker.GetInt();
			Part = Unpacker.GetInt();
		}
		unsigned Crc = 0;
		int Size = 0;
		if(Msg != NETMSG_SNAPEMPTY)
		{
			Crc = Unpacker.GetInt();
			Size = Unpacker.GetInt();
		}
		const void *pData = Unpacker.GetRaw(Size);
		if(Unpacker.Error() || Tick <= Peer.m_Ack || Tick < Peer.m_RecvTick || Parts < 1 || Parts > CSnapshot::MAX_PARTS || Part < 0 || Part >= Parts || Size < 0 || Size > MAX_SNAPSHOT_PACKSIZE || Part * MAX_SNAPSHOT_PACKSIZE + Size > CSnapshot::MAX_SIZE)
			return;
		if(Tick != Peer.m_RecvTick)
		{
			Peer.m_RecvTick = Tick;
			Peer.m_Parts = 0;
			Peer.m_Size = 0;
			Peer.m_NumParts = Parts;
		}
		if(Peer.m_NumParts != Parts)
			return;
		mem_copy(Peer.m_Incoming.data() + Part * MAX_SNAPSHOT_PACKSIZE, pData, Size);
		Peer.m_Parts |= uint64_t(1) << Part;
		if(Part == Parts - 1)
			Peer.m_Size = Part * MAX_SNAPSHOT_PACKSIZE + Size;
		const uint64_t Complete = Parts == 64 ? std::numeric_limits<uint64_t>::max() : (uint64_t(1) << Parts) - 1;
		if(Peer.m_Parts != Complete)
			return;
		Peer.m_Parts = 0;
		const CSnapshot *pBase = CSnapshot::EmptySnapshot();
		if(Delta >= 0 && Peer.m_Storage.Get(Delta, nullptr, &pBase, nullptr) < 0)
		{
			Peer.m_Ack = -1;
			SendFleetInput(Index, std::max(Tick + 1, PredGameTick(g_Config.m_ClDummy)), false);
			return;
		}
		CSnapshotDeltaBuffer Packed;
		CSnapshotBuffer Snapshot, Validated;
		const void *pDelta = SnapshotDelta()->EmptyDelta();
		int DeltaSize = sizeof(int) * 3;
		if(Peer.m_Size)
		{
			DeltaSize = CVariableInt::Decompress(Peer.m_Incoming.data(), Peer.m_Size, Packed.m_aData, sizeof(Packed.m_aData));
			if(DeltaSize < 0)
				return;
			pDelta = Packed.m_aData;
		}
		const int SnapSize = SnapshotDelta()->UnpackDelta(pBase, &Snapshot, pDelta, DeltaSize);
		if(SnapSize < 0 || !Snapshot.AsSnapshot()->IsValid(SnapSize) || (Msg != NETMSG_SNAPEMPTY && Snapshot.AsSnapshot()->Crc() != Crc))
			return;
		const int ValidSize = UnpackAndValidateSnapshot(Snapshot.AsSnapshot(), &Validated);
		if(ValidSize < 0)
			return;
		Peer.m_Storage.PurgeUntil(std::max(0, Tick - 150));
		Peer.m_Storage.Add(Tick, time_get(), SnapSize, Snapshot.AsSnapshot(), ValidSize, Validated.AsSnapshot());
		Peer.m_Ack = Tick;
		const auto *pSnap = Validated.AsSnapshot();
		for(int I = 0; I < pSnap->NumItems(); ++I)
			if(pSnap->GetItemType(I) == NETOBJTYPE_PLAYERINFO && pSnap->GetItemSize(I) == sizeof(CNetObj_PlayerInfo))
			{
				const auto *pInfo = reinterpret_cast<const CNetObj_PlayerInfo *>(pSnap->GetItem(I)->Data());
				if(pInfo->m_Local)
					Peer.m_LocalId = pInfo->m_ClientId;
			}

		Peer.m_LastSnapshotTime = time_get();
		const int InputTick = std::clamp(PredGameTick(g_Config.m_ClDummy), Tick + 1, Tick + 25);
		const int InputSize = GameClient()->OnFleetSnapshot(Index, Tick, InputTick, pSnap, Peer.m_Input.data());
		if(InputSize != static_cast<int>(Peer.m_Input.size() * sizeof(int)))
		{
			const int Fire = Peer.m_Input[4];
			Peer.m_Input.fill(0);
			Peer.m_Input[2] = -1;
			Peer.m_Input[4] = (Fire + (Fire & 1)) & INPUT_STATE_MASK;
		}
		if(InputTick > Peer.m_LastInput)
			SendFleetInput(Index, InputTick, false);
	}
}

void CClient::SendFleetInput(int Index, int Tick, bool Recompute)
{
	if(Index < 0 || Index >= 4 || !m_apFleet[Index])
		return;
	auto &Peer = *m_apFleet[Index];
	if(Recompute && GameClient()->OnFleetTick(Index, Tick, Peer.m_Input.data()) != static_cast<int>(Peer.m_Input.size() * sizeof(int)))
	{
		const int Fire = Peer.m_Input[4];
		Peer.m_Input.fill(0);
		Peer.m_Input[2] = -1;
		Peer.m_Input[4] = (Fire + (Fire & 1)) & INPUT_STATE_MASK;
	}
	CMsgPacker Input(NETMSG_INPUT, true);
	Input.AddInt(Peer.m_Ack);
	Input.AddInt(Tick);
	Input.AddInt(Peer.m_Input.size() * sizeof(int));
	for(int Value : Peer.m_Input)
		Input.AddInt(Value);
	SendMsg(CONN_BOT_FIRST + Index, &Input, MSGFLAG_FLUSH);
	Peer.m_LastInput = Tick;
}
void CClient::Con_DummyFleet(IConsole::IResult *pResult, void *pUserData)
{
	g_Config.m_ClDummyDuel = 1;
	g_Config.m_ClCompanion = 0;
	g_Config.m_ClAutoPvp = 0;
	static_cast<CClient *>(pUserData)->ConnectDummyFleet(pResult->GetInteger(0));
}
void CClient::Con_FleetStatus(IConsole::IResult *, void *pUserData)
{
	auto *p = static_cast<CClient *>(pUserData);
	char aLine[256];
	str_format(aLine, sizeof(aLine), "connected=%d requested=%d error=%s", p->FleetConnected(), p->m_FleetWanted + 1, p->m_aFleetError);
	p->m_pConsole->Print(IConsole::OUTPUT_LEVEL_STANDARD, "fleet", aLine);
	for(int Index = 0; Index < 4; ++Index)
		if(p->m_apFleet[Index])
		{
			const auto &Peer = *p->m_apFleet[Index];
			str_format(aLine, sizeof(aLine), "dummy=%d id=%d snapshot=%d input=%d", Index + 2, Peer.m_LocalId, Peer.m_Ack, Peer.m_LastInput);
			p->m_pConsole->Print(IConsole::OUTPUT_LEVEL_STANDARD, "fleet", aLine);
		}
}
