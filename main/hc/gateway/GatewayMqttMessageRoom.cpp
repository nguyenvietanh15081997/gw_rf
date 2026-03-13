#include "Gateway.h"
#include "Log.h"
#include "Db.h"

void Gateway::InitMqttMessageRoom()
{
	OnDeviceRpcCallbackRegister("getRoomList", bind(&Gateway::OnGetRoomList, this, placeholders::_1, placeholders::_2));
	OnDeviceRpcCallbackRegister("getDevListInRoom", bind(&Gateway::OnGetDevListInRoom, this, placeholders::_1, placeholders::_2));
	OnDeviceRpcCallbackRegister("createRoom", bind(&Gateway::OnCreateRoom, this, placeholders::_1, placeholders::_2));
	OnDeviceRpcCallbackRegister("addDevToRoom", bind(&Gateway::OnAddDeviceToRoom, this, placeholders::_1, placeholders::_2));
	OnDeviceRpcCallbackRegister("delDevToRoom", bind(&Gateway::OnDeleteDeviceFromRoom, this, placeholders::_1, placeholders::_2));
	OnDeviceRpcCallbackRegister("delRoom", bind(&Gateway::OnDeleteRoom, this, placeholders::_1, placeholders::_2));
	OnDeviceRpcCallbackRegister("getGroupIntoRoom", bind(&Gateway::OnGetGroupIntoRoom, this, placeholders::_1, placeholders::_2));
	OnDeviceRpcCallbackRegister("updateRoomName", bind(&Gateway::OnUpdateRoomName, this, placeholders::_1, placeholders::_2));

	OnLocalCallbackRegister("getRoomList", bind(&Gateway::OnGetRoomList, this, placeholders::_1, placeholders::_2));
	OnLocalCallbackRegister("getDevListInRoom", bind(&Gateway::OnGetDevListInRoom, this, placeholders::_1, placeholders::_2));
	OnLocalCallbackRegister("createRoom", bind(&Gateway::OnCreateRoom, this, placeholders::_1, placeholders::_2));
	OnLocalCallbackRegister("addDevToRoom", bind(&Gateway::OnAddDeviceToRoom, this, placeholders::_1, placeholders::_2));
	OnLocalCallbackRegister("delDevToRoom", bind(&Gateway::OnDeleteDeviceFromRoom, this, placeholders::_1, placeholders::_2));
	OnLocalCallbackRegister("delRoom", bind(&Gateway::OnDeleteRoom, this, placeholders::_1, placeholders::_2));
	OnLocalCallbackRegister("getGroupIntoRoom", bind(&Gateway::OnGetGroupIntoRoom, this, placeholders::_1, placeholders::_2));
	OnLocalCallbackRegister("updateRoomName", bind(&Gateway::OnUpdateRoomName, this, placeholders::_1, placeholders::_2));
}

int Gateway::OnGetRoomList(Json::Value &reqValue, Json::Value &respValue)
{
	LOGD("OnGetRoomList");
	Json::Value roomData = Json::arrayValue;
	roomListMtx.lock();
	for (const auto &[id, room] : roomList)
	{
		Json::Value roomValue;
		roomValue["id"] = room->GetId();
		roomValue["name"] = room->GetName();
		roomData.append(roomValue);
	}
	roomListMtx.unlock();
	respValue["data"]["rooms"] = roomData;
	respValue["data"]["code"] = CODE_OK;
	respValue["cmd"] = "getRoomListRsp";
	return CODE_OK;
}

int Gateway::OnGetDevListInRoom(Json::Value &reqValue, Json::Value &respValue)
{
	LOGD("OnGetDeviceStatus");
	if (reqValue.isMember("rooms") && reqValue["rooms"].isArray() && reqValue["rooms"].size() > 0)
	{
		Json::Value roomsData = Json::arrayValue;
		Json::Value rooms = reqValue["rooms"];
		for (auto &roomValue : rooms)
		{
			Json::Value temp_roomsData;
			if (roomValue.isString())
			{
				string roomId = roomValue.asString();
				Room *temp_room = getRoomFromId(roomId);
				if (temp_room)
				{
					Json::Value temp_devicesList = Json::arrayValue;
					vector<string> listDevId;
					bool isExist;
					for (unsigned int i = 0; i < temp_room->deviceList.size(); i++)
					{
						Json::Value deviceJson;
						DeviceInGroup *deviceInRoom = temp_room->deviceList[i];
						string deviceId = deviceInRoom->device->GetId();

						isExist = false;
						for (auto &id : listDevId)
						{
							if (deviceId == id)
							{
								isExist = true;
								break;
							}
						}

						if (!isExist)
						{
							listDevId.push_back(deviceId);
							Device *tempDev = getDeviceFromId(deviceId);
							deviceJson["id"] = deviceId;
							deviceJson["name"] = tempDev->GetName();
							deviceJson["type"] = (Json::Value::UInt)tempDev->GetType();
							for (int i = 0; i < deviceInRoom->device->GetNumElement(); i++)
							{
								deviceJson["nameElement" + to_string(i + 1)] = deviceInRoom->device->GetNameElement(i);
							}
							temp_devicesList.append(deviceJson);
						}
					}
					if (temp_devicesList.size() > 0)
					{
						temp_roomsData["id"] = roomId;
						temp_roomsData["devices"] = temp_devicesList;
						roomsData.append(temp_roomsData);
					}
				}
				else
					respValue["data"]["code"] = CODE_NOT_FOUND_ROOM;
			}
			else
				respValue["data"]["code"] = CODE_FORMAT_ERROR;
		}
		respValue["data"]["rooms"] = roomsData;
	}
	else
		respValue["data"]["code"] = CODE_FORMAT_ERROR;
	respValue["data"]["code"] = CODE_OK;
	respValue["cmd"] = "getDevListInRoomRsp";
	return CODE_OK;
}

int Gateway::CheckAddDevToRoom(Device *device, Room *room)
{
	int rs = CODE_OK;
	return rs;
}

int Gateway::AddDevToGroupInRoom(Device *device, Group *group, uint32_t type)
{
	int rs = CODE_OK;
	int indexTypeDevice = device->GetType() / 1000;
	int devFast2Room = isDevFast2Room(device);
	if (type == 1) // type nhóm công tắc
	{
		if (indexTypeDevice == 22 || indexTypeDevice == 24) // công tắc cảm ứng và công tắc cơ
		{
			if (devFast2Room == 0)
			{
				for (int i = 0; i < device->GetNumElement(); i++)
				{
					if (group->AddDevice(device, device->GetAddr() + i, false, true) != CODE_OK)
					{
						rs = CODE_ERROR;
					}
				}
			}
			else if (devFast2Room == 1)
			{
				for (int i = 0; i < device->GetNumElement(); i++)
				{
					if (group->AddDevice(device, device->GetAddr() + i, true, true) != CODE_OK)
					{
						rs = CODE_ERROR;
					}
				}
			}
		}
		else
		{
			rs = CODE_NOT_FOUND_DEVICE;
		}
	}
	else if (device->GetType() == type)
	{
		if (devFast2Room == 0)
		{
			if (group->AddDevice(device, device->GetAddr(), false, true) != CODE_OK)
			{
				rs = CODE_ERROR;
			}
		}
		else if (devFast2Room == 1)
		{
			if (group->AddDevice(device, device->GetAddr(), true, true) != CODE_OK)
			{
				rs = CODE_ERROR;
			}
		}
	}
	else
	{
		LOGW("Type not support");
		rs = CODE_NOT_FOUND_DEVICE;
	}

	return rs;
}

/**
 * Thêm thiết bị vào phòng
 * - Check type - version thiết bị để gửi thêm nhanh vào phòng
 * - Check type - version thiết bị để thêm vào nhóm thiết bị: nhóm đèn, nhóm công tắc, nhóm công tắc đèn
 * - Check type - version thiết bị để cấu hình scene
 */
int Gateway::DelDeviceFromAllRoom(string deviceId)
{
	for (const auto &[id, room] : roomList)
	{
		for (unsigned int i = 0; i < room->deviceList.size(); i++)
		{
			if (deviceId == room->deviceList[i]->device->GetId())
			{
				room->DelDevice(room->deviceList[i]->device, true, true);
			}
		}
	}
	return CODE_OK;
}

int Gateway::OnCreateRoom(Json::Value &reqValue, Json::Value &respValue)
{
	LOGD("CreateRoom");
	return CODE_OK;
}

int Gateway::OnAddDeviceToRoom(Json::Value &reqValue, Json::Value &respValue)
{
	return CODE_OK;
}

int Gateway::OnDeleteDeviceFromRoom(Json::Value &reqValue, Json::Value &respValue)
{
	return CODE_OK;
}

int Gateway::OnDeleteRoom(Json::Value &reqValue, Json::Value &respValue)
{
	return CODE_OK;
}

int Gateway::OnGetGroupIntoRoom(Json::Value &reqValue, Json::Value &respValue)
{
	if (reqValue.isMember("rooms") && reqValue["rooms"].isArray())
	{
		Json::Value rooms = reqValue["rooms"];
		for (auto &room : rooms)
		{
			if (room.isString())
			{
				string roomId = room.asString();
				Room *temp_room = getRoomFromId(roomId);
				if (temp_room)
				{
					if (temp_room->groupList.size() > 0)
					{
						Json::Value roomRsp;
						roomRsp["id"] = roomId;
						for (unsigned int i = 0; i < temp_room->groupList.size(); i++)
						{
							Json::Value groupRsp;
							groupRsp["id"] = temp_room->groupList[i]->GetId();
							groupRsp["name"] = temp_room->groupList[i]->GetName();
							roomRsp["groups"].append(groupRsp);
						}
						respValue["data"]["rooms"].append(roomRsp);
					}
				}
			}
		}
		respValue["data"]["code"] = CODE_OK;
	}
	else
		respValue["data"]["code"] = CODE_FORMAT_ERROR;
	respValue["cmd"] = "getGroupIntoRoomRsp";
	return CODE_OK;
}

int Gateway::OnUpdateRoomName(Json::Value &reqValue, Json::Value &respValue)
{
	if (reqValue.isMember("name") && reqValue["name"].isString() && reqValue.isMember("id") && reqValue["id"].isString())
	{
		string id = reqValue["id"].asString();
		string name = reqValue["name"].asString();
		Room *room = getRoomFromId(id);
		if (room)
		{
			room->SetName(name);
			database->RoomUpdate(room);
		}
		Group *group = getGroupFromId(id);
		if (group)
		{
			group->SetName(name);
		}
	}

	Json::Value dataPushToHcApp;
	dataPushToHcApp["cmd"] = "updateRoomName";
	dataPushToHcApp["data"] = reqValue;
	PublishToLocalMessage(dataPushToHcApp);
	respValue["data"]["code"] = CODE_OK;
	respValue["cmd"] = "updateRoomNameRsp";
	return CODE_OK;
}
