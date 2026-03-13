#include "Gateway.h"
#include "Log.h"
#include "Db.h"

void Gateway::InitMqttMessageGroup()
{
	OnDeviceRpcCallbackRegister("controlGroup", bind(&Gateway::OnControlGroup, this, placeholders::_1, placeholders::_2));
	OnDeviceRpcCallbackRegister("createGroup", bind(&Gateway::OnCreateGroup, this, placeholders::_1, placeholders::_2));
	OnDeviceRpcCallbackRegister("addDevToGroup", bind(&Gateway::OnAddDeviceToGroup, this, placeholders::_1, placeholders::_2));
	OnDeviceRpcCallbackRegister("delDevFromGroup", bind(&Gateway::OnDeleteDeviceFromGroup, this, placeholders::_1, placeholders::_2));
	OnDeviceRpcCallbackRegister("delGroup", bind(&Gateway::OnDeleteGroup, this, placeholders::_1, placeholders::_2));
	OnDeviceRpcCallbackRegister("getGroupList", bind(&Gateway::OnGetGroupList, this, placeholders::_1, placeholders::_2));
	OnDeviceRpcCallbackRegister("getDevListInGroup", bind(&Gateway::OnGetDevListInGroup, this, placeholders::_1, placeholders::_2));
	OnDeviceRpcCallbackRegister("updateGroupName", bind(&Gateway::OnUpdateGroupName, this, placeholders::_1, placeholders::_2));

	OnLocalCallbackRegister("controlGroup", bind(&Gateway::OnControlGroup, this, placeholders::_1, placeholders::_2));
	OnLocalCallbackRegister("createGroup", bind(&Gateway::OnCreateGroup, this, placeholders::_1, placeholders::_2));
	OnLocalCallbackRegister("addDevToGroup", bind(&Gateway::OnAddDeviceToGroup, this, placeholders::_1, placeholders::_2));
	OnLocalCallbackRegister("delDevFromGroup", bind(&Gateway::OnDeleteDeviceFromGroup, this, placeholders::_1, placeholders::_2));
	OnLocalCallbackRegister("delGroup", bind(&Gateway::OnDeleteGroup, this, placeholders::_1, placeholders::_2));
	OnLocalCallbackRegister("getGroupList", bind(&Gateway::OnGetGroupList, this, placeholders::_1, placeholders::_2));
	OnLocalCallbackRegister("getDevListInGroup", bind(&Gateway::OnGetDevListInGroup, this, placeholders::_1, placeholders::_2));
	OnLocalCallbackRegister("updateGroupName", bind(&Gateway::OnUpdateGroupName, this, placeholders::_1, placeholders::_2));
}

int Gateway::OnControlGroup(Json::Value &reqValue, Json::Value &respValue)
{
	LOGD("OnControlGroup");
	if (reqValue.isMember("id") && reqValue["id"].isString() &&
		reqValue.isMember("data") && reqValue["data"].isObject())
	{
		string groupId = reqValue["id"].asString();
		Json::Value devData = reqValue["data"];
		Group *group = getGroupFromId(groupId);
		if (group)
		{
			int rs = CODE_OK;
			if (group->deviceList.size() <= 20)
				rs = group->Do(devData, true);
			else
			{
				rs = group->Do(devData, false);
				Json::Value devicesData = Json::arrayValue;
				for (auto &devInGroup : group->deviceList)
				{
					if (devInGroup->device->isOnline())
					{
						Json::Value deviceData;
						deviceData["id"] = devInGroup->device->GetId();
						if ((devInGroup->device->GetType() / 1000) == 22 || (devInGroup->device->GetType() / 1000) == 24)
						{
							Json::Value dataSw = devData;
							if (dataSw.isMember(KEY_ATTRIBUTE_ONOFF) && dataSw[KEY_ATTRIBUTE_ONOFF].isInt())
							{
								int value = dataSw[KEY_ATTRIBUTE_ONOFF].asInt();
								dataSw.removeMember(KEY_ATTRIBUTE_ONOFF);
								for (int i = 0; i < devInGroup->device->GetNumElement(); i++)
								{
									// key = onoffKey + (index ? to_string(index + 1) : "");
									dataSw[KEY_ATTRIBUTE_BUTTON + ((i) ? to_string(i + 1) : "")] = value;
								}
								deviceData["data"] = dataSw;
							}
							else
							{
								deviceData["data"] = devData;
							}
						}
						else
						{
							deviceData["data"] = devData;
						}

						devicesData.append(deviceData);
					}
				}
				Json::Value dataPush;
				dataPush["device"] = devicesData;
				gateway->pushDeviceUpdateLocal(dataPush);
				gateway->pushDeviceUpdateCloud(dataPush);
			}
			respValue["data"]["code"] = rs;
		}
		else
		{
			LOGW("Group id %s not found", groupId.c_str());
			respValue["data"]["code"] = CODE_NOT_FOUND_GROUP;
		}
	}
	else
	{
		respValue["data"]["code"] = CODE_FORMAT_ERROR;
		LOGW("OnControlGroup %s format error", reqValue.toString().c_str());
	}
	respValue["cmd"] = "controlGroupRsp";
	return CODE_OK;
}

int Gateway::OnGetGroupList(Json::Value &reqValue, Json::Value &respValue)
{
	LOGD("OnGetGroupList");
	Json::Value groupData = Json::arrayValue;
	groupListMtx.lock();
	for (const auto &[id, group] : groupList)
	{
		Json::Value groupValue;
		groupValue["id"] = group->GetId();
		groupValue["name"] = group->GetName();
		groupData.append(groupValue);
	}
	groupListMtx.unlock();
	respValue["data"]["groups"] = groupData;
	respValue["data"]["code"] = CODE_OK;
	respValue["cmd"] = "getGroupListRsp";
	return CODE_OK;
}

int Gateway::OnGetDevListInGroup(Json::Value &reqValue, Json::Value &respValue)
{
	LOGD("OnGetDevListInGroup");
	if (reqValue.isMember("groups") && reqValue["groups"].isArray() && reqValue["groups"].size() > 0)
	{
		Json::Value groupList = Json::arrayValue;
		Json::Value groups = reqValue["groups"];
		for (auto &groupValue : groups)
		{
			Json::Value groupsData;
			if (groupValue.isString())
			{
				string id = groupValue.asString();
				groupsData["id"] = id;
				Group *temp = getGroupFromId(id);
				if (temp)
				{
					Json::Value temp_devicesList = Json::arrayValue;
					vector<string> listDevId;
					bool isExist;
					for (unsigned int i = 0; i < temp->deviceList.size(); i++)
					{
						DeviceInGroup *deviceInGroup = temp->deviceList[i];
						string deviceId = deviceInGroup->device->GetId();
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
							temp_devicesList.append(deviceId);
						}
					}
					groupsData["devices"] = temp_devicesList;
				}
				else
					respValue["data"]["code"] = CODE_NOT_FOUND_GROUP;
			}
			else
				respValue["data"]["code"] = CODE_FORMAT_ERROR;
			if (groupsData.isMember("devices") && groupsData["devices"].size() > 0)
				groupList.append(groupsData);
		}
		respValue["data"]["groups"] = groupList;
	}
	respValue["data"]["code"] = CODE_OK;
	respValue["cmd"] = "getDevListInGroupRsp";
	return CODE_OK;
}

int Gateway::OnAddDeviceGroupBle(Json::Value &deviceList, Json::Value &respSuccessList, Json::Value &respFailList, Group *group)
{
	LOGD("OnAddDeviceGroupBle");
	for (unsigned int i = 0; i < deviceList.size(); i++)
	{
		if (deviceList[i].isString())
		{
			string deviceId = deviceList[i].asString();
			Device *device = getDeviceFromId(deviceId);
			if (device)
			{
				int deviceAddr = device->GetAddr();
				if (group->AddDevice(device, deviceAddr, true, true) == CODE_OK)
				{
					respSuccessList.append(deviceId);
				}
				else
				{
					LOGD("add group deviceId %s error", deviceId.c_str());
					respFailList.append(deviceId);
				}
			}
			else
			{
				LOGD("deviceId %s dose not exist", deviceId.c_str());
				respFailList.append(deviceId);
			}
		}
	}
	return CODE_OK;
}

int Gateway::OnCreateGroup(Json::Value &reqValue, Json::Value &respValue)
{
	if (reqValue.isMember("id") && reqValue["id"].isString() &&
		reqValue.isMember("name") && reqValue["name"].isString() &&
		reqValue.isMember("devices") && reqValue["devices"].isArray())
	{
		Json::Value successList = Json::arrayValue;
		Json::Value failedList = Json::arrayValue;
		string groupId = reqValue["id"].asString();
		string groupName = reqValue["name"].asString();
		Json::Value devicesValue = reqValue["devices"];
		// TODO: add start address of normal group
		string roomId;
		Group *group = new Group(groupId, getNextGroupAddr(), groupName);
		if (group)
		{
			if (AddNewGroup(group, true))
			{
				database->Sqlite_BenginTransaction();
				if (reqValue.isMember("roomId") && reqValue["roomId"].isString())
				{
					roomId = reqValue["roomId"].asString();
					Room *room = getRoomFromId(roomId);
					if (room)
					{
						room->AddGroup(group, true, true);
					}
				}
				for (auto &deviceValue : devicesValue)
				{
					if (deviceValue.isString())
					{
						string deviceId = deviceValue.asString();
						Device *device = getDeviceFromId(deviceId);
						if (device)
						{
							int indexType = device->GetType() / 1000;
							if (indexType == 22 || indexType == 24)
							{
								bool checkSuccess = true;
								for (int i = 0; i < device->GetNumElement(); i++)
								{
									if (group->AddDevice(device, device->GetAddr() + i, true, true) != CODE_OK)
									{
										checkSuccess = false;
									}
								}

								if (checkSuccess)
								{
									successList.append(deviceId);
								}
								else
								{
									LOGD("add group deviceId %s error", deviceId.c_str());
									failedList.append(deviceId);
								}
							}
							else
							{
								if (group->AddDevice(device, device->GetAddr(), true, true) == CODE_OK)
								{
									successList.append(deviceId);
								}
								else
								{
									LOGD("add group deviceId %s error", deviceId.c_str());
									failedList.append(deviceId);
								}
							}
						}
						else
						{
							LOGD("deviceId %s dose not exist", deviceId.c_str());
							failedList.append(deviceId);
						}
						SLEEP_MS(100);
					}
				}

				database->Sqlite_EndTransaction();
				respValue["data"]["code"] = CODE_OK;
				respValue["data"]["addr"] = group->GetAddr();
				respValue["data"]["id"] = groupId;
				respValue["data"]["success"] = successList;
				respValue["data"]["failed"] = failedList;
				printGroup();
			}
			else
			{
				respValue["data"]["code"] = CODE_DATABASE_ERROR;
			}
		}
		else
		{
			respValue["data"]["code"] = CODE_MEMORY_ERROR;
		}
	}
	else
	{
		respValue["data"]["code"] = CODE_FORMAT_ERROR;
	}
	respValue["cmd"] = "createGroupRsp";
	return CODE_OK;
}

int Gateway::OnAddDeviceToGroup(Json::Value &reqValue, Json::Value &respValue)
{
	if (reqValue.isMember("id") && reqValue["id"].isString() &&
		reqValue.isMember("devices") && reqValue["devices"].isArray())
	{
		Json::Value successList = Json::arrayValue;
		Json::Value failedList = Json::arrayValue;
		string groupId = reqValue["id"].asString();
		Json::Value devicesValue = reqValue["devices"];
		Group *group = getGroupFromId(groupId);
		if (!group)
		{
			string groupName = "";
			if (reqValue.isMember("name") && reqValue["name"].isString())
			{
				groupName = reqValue["name"].asString();
			}
			group = new Group(groupId, getNextGroupAddr(), groupName);
			if (group)
			{
				AddNewGroup(group, true);
				if (reqValue.isMember("roomId") && reqValue["roomId"].isString())
				{
					string roomId = reqValue["roomId"].asString();
					Room *room = getRoomFromId(roomId);
					if (room)
					{
						room->AddGroup(group, true, true);
					}
				}
			}
		}

		if (group)
		{
			database->Sqlite_BenginTransaction();
			for (auto &deviceValue : devicesValue)
			{
				if (deviceValue.isString())
				{
					string deviceId = deviceValue.asString();
					Device *device = getDeviceFromId(deviceId);
					if (device)
					{
						int indexType = device->GetType() / 1000;
						if (indexType == 22 || indexType == 24)
						{
							bool checkSuccess = true;
							for (int i = 0; i < device->GetNumElement(); i++)
							{
								if (group->AddDevice(device, device->GetAddr() + i, true, true) != CODE_OK)
								{
									checkSuccess = false;
								}
							}

							if (checkSuccess)
							{
								successList.append(deviceId);
							}
							else
							{
								LOGD("add group deviceId %s error", deviceId.c_str());
								failedList.append(deviceId);
							}
						}
						else
						{
							if (group->AddDevice(device, device->GetAddr(), true, true) == CODE_OK)
							{
								successList.append(deviceId);
							}
							else
							{
								LOGD("add to group deviceId %s error", deviceId.c_str());
								failedList.append(deviceId);
							}
						}
					}
					else
					{
						LOGD("deviceId %s dose not exist", deviceId.c_str());
						failedList.append(deviceId);
					}
					SLEEP_MS(100);
				}
			}
			database->Sqlite_EndTransaction();

			respValue["data"]["code"] = CODE_OK;
			respValue["data"]["success"] = successList;
			respValue["data"]["failed"] = failedList;
			printGroup();
		}
		else
		{
			respValue["data"]["code"] = CODE_NOT_FOUND_GROUP;
		}
	}
	else
	{
		respValue["data"]["code"] = CODE_FORMAT_ERROR;
	}
	respValue["cmd"] = "addDevToGroupRsp";
	return CODE_OK;
}

int Gateway::OnDelDeviceGroupBle(Json::Value &deviceList, Json::Value &respSuccessList, Json::Value &respFailList, Group *group)
{
	database->Sqlite_BenginTransaction();
	for (unsigned int i = 0; i < deviceList.size(); i++)
	{
		if (deviceList[i].isString())
		{
			string deviceId = deviceList[i].asString();
			Device *device = getDeviceFromId(deviceId);
			if (device)
			{
				int indexType = device->GetType() / 1000;
				if (indexType == 22 || indexType == 24)
				{
					bool checkSuccess = true;
					for (int i = 0; i < device->GetNumElement(); i++)
					{
						if (group->DelDevice(device, device->GetAddr() + i, true, true) != CODE_OK)
						{
							checkSuccess = false;
						}
					}

					if (checkSuccess)
					{
						respSuccessList.append(deviceId);
					}
					else
					{
						LOGD("delete from group deviceId %s error", deviceId.c_str());
						respFailList.append(deviceId);
					}
				}
				else
				{
					if (group->DelDevice(device, device->GetAddr(), true, true) == CODE_OK)
					{
						respSuccessList.append(deviceId);
					}
					else
					{
						LOGD("delete from group deviceId %s error", deviceId.c_str());
						respFailList.append(deviceId);
					}
				}
			}
			else
			{
				LOGD("deviceId %s dose not exist", deviceId.c_str());
				respFailList.append(deviceId);
			}
			SLEEP_MS(100);
		}
	}
	database->Sqlite_EndTransaction();
	return CODE_OK;
}

int Gateway::OnDeleteDeviceFromGroup(Json::Value &reqValue, Json::Value &respValue)
{
	if (reqValue.isMember("id") && reqValue["id"].isString() &&
		reqValue.isMember("devices") && reqValue["devices"].isArray())
	{
		Json::Value successList = Json::arrayValue;
		Json::Value failedList = Json::arrayValue;
		string groupId = reqValue["id"].asString();
		Json::Value devicesValue = reqValue["devices"];
		Group *group = getGroupFromId(groupId);
		if (group)
		{
			database->Sqlite_BenginTransaction();
			for (auto &deviceValue : devicesValue)
			{
				if (deviceValue.isString())
				{
					string deviceId = deviceValue.asString();
					Device *device = getDeviceFromId(deviceId);
					if (device)
					{
						int indexType = device->GetType() / 1000;
						if (indexType == 22 || indexType == 24)
						{
							bool checkSuccess = true;
							for (int i = 0; i < device->GetNumElement(); i++)
							{
								if (group->DelDevice(device, device->GetAddr() + i, true, true) != CODE_OK)
								{
									checkSuccess = false;
								}
							}

							if (checkSuccess)
							{
								successList.append(deviceId);
							}
							else
							{
								LOGD("delete from group deviceId %s error", deviceId.c_str());
								failedList.append(deviceId);
							}
						}
						else
						{
							if (group->DelDevice(device, device->GetAddr(), true, true) == CODE_OK)
							{
								successList.append(deviceId);
							}
							else
							{
								LOGD("delete from group deviceId %s error", deviceId.c_str());
								failedList.append(deviceId);
							}
						}
					}
					else
					{
						LOGD("deviceId %s dose not exist", deviceId.c_str());
						failedList.append(deviceId);
					}
					SLEEP_MS(100);
				}
			}
			database->Sqlite_EndTransaction();
			respValue["data"]["code"] = CODE_OK;
			respValue["data"]["success"] = successList;
			respValue["data"]["failed"] = failedList;
			printGroup();
		}
		else
		{
			respValue["data"]["code"] = CODE_NOT_FOUND_GROUP;
		}
	}
	else
	{
		respValue["data"]["code"] = CODE_FORMAT_ERROR;
	}
	respValue["cmd"] = "delDevFromGroupRsp";
	return CODE_OK;
}

int Gateway::OnDeleteGroup(Json::Value &reqValue, Json::Value &respValue)
{
	if (reqValue.isMember("id") && reqValue["id"].isString())
	{
		Json::Value successList = Json::arrayValue;
		Json::Value failedList = Json::arrayValue;
		string groupId = reqValue["id"].asString();
		Group *group = getGroupFromId(groupId);
		if (group)
		{
			vector<DeviceInGroup *> devicesInGroup = group->deviceList;
			database->Sqlite_BenginTransaction();
			for (auto &deviceInGroup : devicesInGroup)
			{
				if (group->DelDevice(deviceInGroup->device, deviceInGroup->epId, true, true) == CODE_OK)
				{
					successList.append(deviceInGroup->device->GetId());
				}
				else
				{
					LOGD("delete from group deviceId %s error", deviceInGroup->device->GetId().c_str());
					failedList.append(deviceInGroup->device->GetId());
				}

				SLEEP_MS(100);
			}
			database->Sqlite_EndTransaction();
			delGroup(group);
			printGroup();

			respValue["data"]["code"] = CODE_OK;
			respValue["data"]["success"] = successList;
			respValue["data"]["failed"] = failedList;
		}
		else
		{
			respValue["data"]["code"] = CODE_NOT_FOUND_GROUP;
		}
	}
	else
	{
		respValue["data"]["code"] = CODE_FORMAT_ERROR;
	}
	respValue["cmd"] = "delGroupRsp";
	return CODE_OK;
}

int Gateway::OnUpdateGroupName(Json::Value &reqValue, Json::Value &respValue)
{
	if (reqValue.isMember("name") && reqValue["name"].isString() && reqValue.isMember("id") && reqValue["id"].isString())
	{
		string id = reqValue["id"].asString();
		string name = reqValue["name"].asString();
		Group *group = getGroupFromId(id);
		if (group)
		{
			group->SetName(name);
			database->GroupUpdate(group);
		}
		Room *room = getRoomFromId(id);
		if (room)
		{
			room->SetName(name);
			database->RoomUpdate(room);
			Json::Value temp;
			temp["cmd"] = "updateRoomName";
			temp["data"] = reqValue;
			PublishToLocalMessage(temp);
		}
	}
	Json::Value dataPushToHcApp;
	dataPushToHcApp["cmd"] = "updateGroupName";
	dataPushToHcApp["data"] = reqValue;
	PublishToLocalMessage(dataPushToHcApp);
	respValue["data"]["code"] = CODE_OK;
	respValue["cmd"] = "updateGroupNameRsp";
	return CODE_OK;
}
