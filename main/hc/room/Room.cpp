#include "Room.h"
#include "Log.h"
#include "Db.h"

Room::Room(string id, uint16_t addr, string name) : Group(id, addr, name)
{
	dataConfig = "";
}

Room::~Room()
{
	mtxGroup.lock();
	groupList.clear();
	mtxGroup.unlock();

	mtxRule.lock();
	ruleList.clear();
	mtxRule.unlock();
}

int Room::GetPositionGroup(Group *group)
{
	string id = group->GetId();
	mtxGroup.lock();
	for (uint32_t i = 0; i < groupList.size(); i++)
	{
		if (id == groupList[i]->GetId())
		{
			mtxGroup.unlock();
			return i;
		}
	}
	mtxGroup.unlock();
	return CODE_ERROR;
}

int Room::GetPositionRule(Rule *rule)
{
	string id = rule->GetId();
	mtxRule.lock();
	for (int i = 0; i < ruleList.size(); i++)
	{
		if (id == ruleList[i]->GetId())
		{
			mtxRule.unlock();
			return i;
		}
	}
	mtxRule.unlock();
	return CODE_ERROR;
}

string Room::GetDataConfig()
{
	return this->dataConfig;
}

void Room::SetDataConfig(string dataConfig)
{
	this->dataConfig = dataConfig;
}

int Room::AddDevice(Device *device, bool sendBle, bool addDb)
{
	if (!device)
		return CODE_ERROR;
	if (addDb)
		database->DeviceInRoomAdd(this, device);

	return Group::AddDevice(device, device->GetAddr(), sendBle, false); // them den vao phong
}

int Room::DelDevice(Device *device, bool sendBle, bool delDb)
{
	if (!device)
		return CODE_ERROR;
	if (delDb)
		database->DeviceInRoomDel(this, device);

	return Group::DelDevice(device, device->GetAddr(), sendBle, false); // xoa den khoi phong
}

int Room::AddGroup(Group *group, bool isAddGateway, bool isAddDatabase)
{
	if (GetPositionGroup(group) < 0)
	{
		if (isAddGateway)
		{
			mtxGroup.lock();
			groupList.push_back(group);
			mtxGroup.unlock();
		}
		if (isAddDatabase)
		{
			database->GroupUpdateRoom(group, this->GetId());
		}
		return CODE_OK;
	}
	return CODE_ERROR;
}

int Room::DelGroup(Group *group, bool delDb)
{
	int position = GetPositionGroup(group);
	if (position > -1)
	{
		mtxGroup.lock();
		groupList.erase(groupList.begin() + position);
		mtxGroup.unlock();
		if (delDb)
			database->GroupUpdateRoom(group, "");
		return CODE_OK;
	}
	return CODE_ERROR;
}

int Room::AddRule(Rule *rule, bool isAddGateway, bool isAddDatabase)
{
	return CODE_ERROR;
}

int Room::DelRule(Rule *rule, bool delDb)
{
	int position = GetPositionRule(rule);
	if (position > -1)
	{
		mtxRule.lock();
		ruleList.erase(ruleList.begin() + position);
		mtxRule.unlock();
		if (delDb)
		{
		}
		return CODE_OK;
	}
	return CODE_ERROR;
}
