#include "Group.h"
#include <thread>
#include "Log.h"
#include "Db.h"

DeviceInGroup::DeviceInGroup(Device *device, int epId)
{
	this->device = device;
	this->epId = epId;
}

Group::Group(string id, uint16_t addr, string name) : Object(id, addr, name)
{
}

Group::~Group()
{
	mtx.lock();
	deviceList.clear();
	mtx.unlock();
}

int Group::GetPositionDevice(Device *device, int epid)
{
	string deviceId = device->GetId();
	mtx.lock();
	for (uint32_t i = 0; i < deviceList.size(); i++)
	{
		if ((deviceId == deviceList[i]->device->GetId()) && (deviceList[i]->epId == epid))
		{
			mtx.unlock();
			return i;
		}
	}
	mtx.unlock();
	return CODE_ERROR;
}

/**
 * @brief Add device function
 *
 * @param device ID Device
 * @param epId Element ID
 * @return true success
 * @return false fail
 */
int Group::AddDevice(Device *device, int epId, bool sendBle, bool addDb)
{
	if (!device)
		return CODE_ERROR;

	// // TODO: Check exsit
	// if (std::find(deviceList.begin(), deviceList.end(), device) != deviceList.end())
	// 	return CODE_ERROR;
	DeviceInGroup *deviceInGroup = new DeviceInGroup(device, epId);
	if (!deviceInGroup)
		return CODE_ERROR;

	if (GetPositionDevice(device, epId) == CODE_ERROR)
	{
		mtx.lock();
		deviceList.push_back(deviceInGroup);
		mtx.unlock();
		return CODE_OK;
	}
	else
	{
		LOGW("Device %s is exist in group", device->GetId().c_str());
		return CODE_OK;
	}
	return CODE_ERROR;
}

int Group::DelDevice(Device *device, int epId, bool sendBle, bool delDb)
{
	if (!device)
		return CODE_ERROR;

	if (delDb)
		database->DeviceInGroupDel(this, device, epId);
	if (GetPositionDevice(device, epId) != CODE_ERROR)
	{
		int deviceIndex = GetPositionDevice(device, epId);
		if (deviceIndex > -1)
		{
			mtx.lock();
			deviceList.erase(deviceList.begin() + deviceIndex);
			mtx.unlock();
		}
		return CODE_OK;
	}
	else
	{
		LOGW("Device %s is not exist in group", device->GetId().c_str());
		return CODE_OK;
	}
	return CODE_ERROR;
}

int Group::Do(Json::Value &dataValue, bool ack)
{
	return CODE_OK;
}
