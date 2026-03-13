#include "Gateway.h"
#include "Log.h"
#include "Db.h"
#include <algorithm>

#define ELEMENT_MAX 4

Device *Gateway::getDeviceFromMac(string mac)
{
	deviceListMtx.lock();
	for (const auto &[id, device] : deviceList)
	{
		if (device->GetMac() == mac)
		{
			deviceListMtx.unlock();
			return device;
		}
	}
	deviceListMtx.unlock();
	return NULL;
}

Device *Gateway::getDeviceFromId(string id)
{
	deviceListMtx.lock();
	for (const auto &[idDev, device] : deviceList)
	{
		if (id == idDev)
		{
			deviceListMtx.unlock();
			return device;
		}
	}
	// if (deviceList.find(id) != deviceList.end())
	// {
	// 	deviceListMtx.unlock();
	// 	return deviceList[id];
	// }
	deviceListMtx.unlock();
	return NULL;
}

// Del dev in all group, scenBle, room
void Gateway::delDevice(Device *device)
{
	deviceListMtx.lock();
	deviceList.erase(device->GetId());
	deviceListMtx.unlock();
	database->DeviceDel(device);

	groupListMtx.lock();
	for (auto &[id, grp] : groupList)
	{
		for (auto &dev : grp->deviceList)
		{
			if (device == dev->device)
			{
				grp->deviceList.erase(remove(grp->deviceList.begin(), grp->deviceList.end(), dev), grp->deviceList.end());
			}
		}
	}
	groupListMtx.unlock();
	database->DeviceInGroupDelDev(device);

	roomListMtx.lock();
	for (auto &[id, room] : roomList)
	{
		for (auto &dev : room->deviceList)
		{
			if (device == dev->device)
			{
				room->deviceList.erase(remove(room->deviceList.begin(), room->deviceList.end(), dev), room->deviceList.end());
			}
		}
	}
	roomListMtx.unlock();
	database->DeviceInRoomDelDev(device);

	delete device;
}

Group *Gateway::getGroupFromId(string id)
{
	groupListMtx.lock();
	if (groupList.find(id) != groupList.end())
	{
		groupListMtx.unlock();
		return groupList[id];
	}
	groupListMtx.unlock();
	return NULL;
}

Group *Gateway::getGroupFromAddr(uint16_t addr)
{
	groupListMtx.lock();
	for (const auto &[id, group] : groupList)
	{
		if (group->GetAddr() == addr)
		{
			groupListMtx.unlock();
			return group;
		}
	}
	groupListMtx.unlock();
	return NULL;
}

void Gateway::delGroup(Group *group)
{
	groupListMtx.lock();
	groupList.erase(group->GetId());
	groupListMtx.unlock();
	database->GroupDel(group);

	roomListMtx.lock();
	for (auto &[id, room] : roomList)
	{
		for (auto &grp : room->groupList)
		{
			if (grp == group)
			{
				room->groupList.erase(remove(room->groupList.begin(), room->groupList.end(), grp), room->groupList.end());
			}
		}
	}
	roomListMtx.unlock();

	delete group;
}

uint16_t Gateway::getNextGroupAddr()
{
	uint16_t groupAddr = 0; // start add of normal group
	groupListMtx.lock();
	for (const auto &[id, group] : groupList)
	{
		if (group->GetAddr() >= groupAddr && group->GetAddr() < 4096)
		{
			groupAddr = group->GetAddr() + 1;
		}
	}
	groupListMtx.unlock();
	return groupAddr;
}

Rule *Gateway::getRuleFromId(string id)
{
	ruleListMtx.lock();
	if (ruleList.find(id) != ruleList.end())
	{
		ruleListMtx.unlock();
		return ruleList[id];
	}
	ruleListMtx.unlock();
	return NULL;
}

void Gateway::delRule(Rule *rule)
{
	ruleListMtx.lock();
	ruleList.erase(rule->GetId());
	ruleListMtx.unlock();
	database->RuleDel(rule);

	roomListMtx.lock();
	for (auto &[id, room] : roomList)
	{
		vector<Rule *> listRules = room->ruleList;
		for (auto &rl : listRules)
		{
			if (rl == rule)
			{
				room->ruleList.erase(remove(room->ruleList.begin(), room->ruleList.end(), rl), room->ruleList.end());
			}
		}
	}
	roomListMtx.unlock();
	delete rule;
}

Room *Gateway::getRoomFromId(string id)
{
	roomListMtx.lock();
	if (roomList.find(id) != roomList.end())
	{
		roomListMtx.unlock();
		return roomList[id];
	}
	roomListMtx.unlock();
	return NULL;
}

void Gateway::delRoom(Room *room)
{
	roomListMtx.lock();
	roomList.erase(room->GetId());
	roomListMtx.unlock();
	database->RoomDel(room);

	groupListMtx.lock();
	groupList.erase(room->GetId());
	groupListMtx.unlock();

	delete room;
}

// Id Room bắt đầu từ 0xd000 -> index Room = 0xd000-0xc000 = 4096
// 1 Hc có tối đa 45 phòng, mỗi phòng 256 group -> index Room max = 4096 + (256*45) = 15616
uint16_t Gateway::getNextRoomAddr()
{
	uint16_t roomAddrStart = ROOM_ADDR_START; // start add of room
	uint16_t numGroupInRoom = ROOM_NUM_GROUPS_MAX;
	uint8_t numRoomMax = NUM_ROOMS_MAX;
	bool addrExist = false;
	uint16_t indexMax = roomAddrStart + (numGroupInRoom * (numRoomMax - 1));
	// get max addr
	uint16_t rs = roomAddrStart;
	groupListMtx.lock();
	for (const auto &[id, group] : groupList)
	{
		if (group->GetAddr() >= rs && group->GetAddr() < indexMax)
		{
			rs = (roomAddrStart + numGroupInRoom) + ((group->GetAddr() - roomAddrStart) / numGroupInRoom) * numGroupInRoom;
		}
	}
	groupListMtx.unlock();

	// get index null
	if (rs >= indexMax)
	{

		for (int i = 0; i < numRoomMax; i++)
		{
			addrExist = false;
			groupListMtx.lock();
			for (const auto &[id, group] : groupList)
			{
				if (group->GetAddr() == (roomAddrStart + (numGroupInRoom * i)))
				{
					addrExist = true;
					break;
				}
			}
			groupListMtx.unlock();
			if (!addrExist)
			{
				return (roomAddrStart + (numGroupInRoom * i));
			}
		}
		LOGW("group full");
	}
	return rs;
}

uint32_t Gateway::GetNextAndroidProvisionAddr()
{
	uint32_t rs = 20000;
	if (deviceList.empty())
		return rs;

	auto it = deviceList.begin();
	Device *devMaxAddr = it->second;
	if (devMaxAddr)
	{
		for (; it != deviceList.end(); ++it)
		{
			if (it->second->GetAddr() > devMaxAddr->GetAddr())
			{
				devMaxAddr = it->second;
			}
		}

		if ((devMaxAddr->GetAddr() + devMaxAddr->GetNumElement()) > rs)
		{
			rs = devMaxAddr->GetAddr() + devMaxAddr->GetNumElement();
		}
	}

	return rs;
}

uint32_t Gateway::GetMaxAddrBle()
{
	uint32_t nextAddr = 2;
	deviceListMtx.lock();
	for (const auto &[id, device] : deviceList)
	{
		if ((device->GetAddr() > nextAddr) && (device->GetAddr() < 20000))
		{
			nextAddr = device->GetAddr();
		}
	}
	deviceListMtx.unlock();
	return nextAddr;
}

map<string, Device *> Gateway::GetListDevices()
{
	map<string, Device *> listDevs;
	deviceListMtx.lock();
	listDevs = deviceList;
	deviceListMtx.unlock();
	return listDevs;
}

#define FAST2ROOM_VER_LIGHT 0x0300
#define FAST2ROOM_VER_SWITCH_RGB_V1 0x010C
#define FAST2ROOM_VER_SWITCH_RGB_V2 0x0101
#define FAST2ROOM_VER_SWITCH_ELECTRICAL_V2 0x0101
#define FAST2ROOM_VER_SWITCH_CURTAIN_V2 0x0100
#define FAST2ROOM_VER_SWITCH_CELING 0x0100

int Gateway::isDevFast2Room(Device *device)
{
	int rs = -1;
	if ((device->GetType() / 10000) == 1 || device->GetType() == BLE_SWITCH_ONOFF || device->GetType() == BLE_SWITCH_ONOFF_V2)
	{
		if (device->GetVersion() >= FAST2ROOM_VER_LIGHT) // fast add device to room
			rs = 0;
		else // normal add device to room
			rs = 1;
	}
	else if (device->GetType() == BLE_SWITCH_ELECTRICAL_1 ||
			 device->GetType() == BLE_SWITCH_ELECTRICAL_2 ||
			 device->GetType() == BLE_SWITCH_ELECTRICAL_3 ||
			 device->GetType() == BLE_SWITCH_ELECTRICAL_4 ||
			 device->GetType() == BLE_SWITCH_ELECTRICAL_WATER_HEATER ||
			 device->GetType() == BLE_SWITCH_RGB_1 ||
			 device->GetType() == BLE_SWITCH_RGB_2 ||
			 device->GetType() == BLE_SWITCH_RGB_3 ||
			 device->GetType() == BLE_SWITCH_RGB_4 ||
			 device->GetType() == BLE_SWITCH_RGB_1_SQUARE ||
			 device->GetType() == BLE_SWITCH_RGB_2_SQUARE ||
			 device->GetType() == BLE_SWITCH_RGB_3_SQUARE ||
			 device->GetType() == BLE_SWITCH_RGB_4_SQUARE ||
			 device->GetType() == BLE_SWITCH_KNOB)
	{
		rs = 1;
	}
	else if (device->GetType() == BLE_SWITCH_ELECTRICAL_1_V2 ||
			 device->GetType() == BLE_SWITCH_ELECTRICAL_2_V2 ||
			 device->GetType() == BLE_SWITCH_ELECTRICAL_3_V2)
	{
		if (device->GetVersion() >= FAST2ROOM_VER_SWITCH_ELECTRICAL_V2)
			rs = 0;
		else
			rs = 1;
	}
	else if (device->GetType() == BLE_SWITCH_RGB_1_V2 ||
			 device->GetType() == BLE_SWITCH_RGB_2_V2 ||
			 device->GetType() == BLE_SWITCH_RGB_3_V2 ||
			 device->GetType() == BLE_SWITCH_RGB_4_V2 ||
			 device->GetType() == BLE_SWITCH_RGB_1_SQUARE_V2 ||
			 device->GetType() == BLE_SWITCH_RGB_2_SQUARE_V2 ||
			 device->GetType() == BLE_SWITCH_RGB_3_SQUARE_V2 ||
			 device->GetType() == BLE_SWITCH_RGB_4_SQUARE_V2 ||
			 device->GetType() == BLE_WIFI_SWITCH_ELECTRICAL_1 ||
			 device->GetType() == BLE_WIFI_SWITCH_ELECTRICAL_2 ||
			 device->GetType() == BLE_WIFI_SWITCH_ELECTRICAL_3 ||
			 device->GetType() == BLE_WIFI_SWITCH_1 ||
			 device->GetType() == BLE_WIFI_SWITCH_2 ||
			 device->GetType() == BLE_WIFI_SWITCH_3 ||
			 device->GetType() == BLE_WIFI_SWITCH_4 ||
			 device->GetType() == BLE_WIFI_SWITCH_1_SQUARE ||
			 device->GetType() == BLE_WIFI_SWITCH_2_SQUARE ||
			 device->GetType() == BLE_WIFI_SWITCH_3_SQUARE ||
			 device->GetType() == BLE_WIFI_SWITCH_4_SQUARE)
	{
		if (device->GetVersion() >= FAST2ROOM_VER_SWITCH_RGB_V2)
			rs = 0;
		else
			rs = 1;
	}
	else if (device->GetType() == BLE_SWITCH_2_CEILING ||
			 device->GetType() == BLE_SWITCH_3_CEILING ||
			 device->GetType() == BLE_SWITCH_5_CEILING)
	{
		if (device->GetVersion() >= FAST2ROOM_VER_SWITCH_CELING)
			rs = 0;
		else
			rs = 1;
	}
	else if (device->GetType() == BLE_AC_SCENE_SCREEN_TOUCH || device->GetType() == BLE_REMOTE_M3_V2 || device->GetType() == BLE_REMOTE_M4) // set group for remote
	{
		rs = 2;
	}
	return rs;
}
