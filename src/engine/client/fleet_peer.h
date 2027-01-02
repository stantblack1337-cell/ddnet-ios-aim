#ifndef ENGINE_CLIENT_FLEET_PEER_H
#define ENGINE_CLIENT_FLEET_PEER_H
#include <engine/shared/snapshot.h>

#include <array>
#include <cstdint>
struct CFleetPeer
{
	CSnapshotStorage m_Storage;
	std::array<char, CSnapshot::MAX_SIZE> m_Incoming{};
	std::array<int, 10> m_Input{};
	uint64_t m_Parts = 0;
	int m_RecvTick = -1, m_Ack = -1, m_Size = 0, m_NumParts = 0, m_LocalId = -1, m_LastInput = -1;
	bool m_Info = false, m_Started = false, m_Entered = false, m_Failed = false;
	int64_t m_LastSnapshotTime = 0;
	CFleetPeer() { m_Input[2] = -1; }
};
#endif
