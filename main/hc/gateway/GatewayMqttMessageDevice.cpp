#include "Gateway.h"
#include "Log.h"
#include "Db.h"

void Gateway::InitMqttMessageDevice()
{
	OnDeviceRpcCallbackRegister("controlDev", bind(&Gateway::OnControlDevice, this, placeholders::_1, placeholders::_2));
	OnDeviceRpcCallbackRegister("getDevStt", bind(&Gateway::OnGetDeviceStatus, this, placeholders::_1, placeholders::_2));
	OnDeviceRpcCallbackRegister("getAllDevStt", bind(&Gateway::OnGetAllDeviceStatus, this, placeholders::_1, placeholders::_2));
	OnDeviceRpcCallbackRegister("getDevList", bind(&Gateway::OnGetDeviceList, this, placeholders::_1, placeholders::_2));
	OnDeviceRpcCallbackRegister("newDev", bind(&Gateway::OnNewDevice, this, placeholders::_1, placeholders::_2));
	OnDeviceRpcCallbackRegister("delDev", bind(&Gateway::OnDeleteDevice, this, placeholders::_1, placeholders::_2));
	OnDeviceRpcCallbackRegister("addFavoriteDev", bind(&Gateway::OnAddFavoriteDev, this, placeholders::_1, placeholders::_2));
	OnDeviceRpcCallbackRegister("delFavoriteDev", bind(&Gateway::OnDelFavoriteDev, this, placeholders::_1, placeholders::_2));
	OnDeviceRpcCallbackRegister("getFavoriteDev", bind(&Gateway::OnGetFavoriteDev, this, placeholders::_1, placeholders::_2));
	OnDeviceRpcCallbackRegister("updateDeviceName", bind(&Gateway::OnUpdateDeviceName, this, placeholders::_1, placeholders::_2));
	OnDeviceRpcCallbackRegister("updateElementName", bind(&Gateway::OnUpdateElementName, this, placeholders::_1, placeholders::_2));

	OnLocalCallbackRegister("controlDev", bind(&Gateway::OnControlDevice, this, placeholders::_1, placeholders::_2));
	OnLocalCallbackRegister("getDevStt", bind(&Gateway::OnGetDeviceStatus, this, placeholders::_1, placeholders::_2));
	OnLocalCallbackRegister("getAllDevStt", bind(&Gateway::OnGetAllDeviceStatus, this, placeholders::_1, placeholders::_2));
	OnLocalCallbackRegister("getDevList", bind(&Gateway::OnGetDeviceList, this, placeholders::_1, placeholders::_2));
	OnLocalCallbackRegister("newDev", bind(&Gateway::OnNewDevice, this, placeholders::_1, placeholders::_2));
	OnLocalCallbackRegister("delDev", bind(&Gateway::OnDeleteDevice, this, placeholders::_1, placeholders::_2));
	OnLocalCallbackRegister("addFavoriteDev", bind(&Gateway::OnAddFavoriteDev, this, placeholders::_1, placeholders::_2));
	OnLocalCallbackRegister("delFavoriteDev", bind(&Gateway::OnDelFavoriteDev, this, placeholders::_1, placeholders::_2));
	OnLocalCallbackRegister("getFavoriteDev", bind(&Gateway::OnGetFavoriteDev, this, placeholders::_1, placeholders::_2));
	OnLocalCallbackRegister("updateDeviceName", bind(&Gateway::OnUpdateDeviceName, this, placeholders::_1, placeholders::_2));
	OnLocalCallbackRegister("updateElementName", bind(&Gateway::OnUpdateElementName, this, placeholders::_1, placeholders::_2));
	OnLocalCallbackRegister("getElementName", bind(&Gateway::OnGetElementName, this, placeholders::_1, placeholders::_2));
}

int Gateway::OnControlDevice(Json::Value &reqValue, Json::Value &respValue)
{
	LOGD("OnControlDevice");
	if (reqValue.isMember("id") && reqValue["id"].isString() &&
		reqValue.isMember("data") && reqValue["data"].isObject())
	{
		string deviceId = reqValue["id"].asString();
		Json::Value devData = reqValue["data"];
		Device *device = getDeviceFromId(deviceId);
		if (device)
		{
			int rs = device->Do(devData);
			respValue["data"]["code"] = rs;
		}
		else
		{
			LOGW("Device id %s not found", deviceId.c_str());
			respValue["data"]["code"] = CODE_NOT_FOUND_DEVICE;
		}
	}
	else
	{
		respValue["data"]["code"] = CODE_FORMAT_ERROR;
		LOGW("OnControlDevice %s format error", reqValue.toString().c_str());
	}
	respValue["cmd"] = "controlDevRsp";
	return CODE_OK;
}

int Gateway::OnGetDeviceStatus(Json::Value &reqValue, Json::Value &respValue)
{
	LOGD("OnGetDeviceStatus");
	if (reqValue.isMember("devices") && reqValue["devices"].isArray())
	{
		Json::Value devicesValueRsp = Json::arrayValue;
		Json::Value devicesValue = reqValue["devices"];
		for (auto &deviceValue : devicesValue)
		{
			if (deviceValue.isString())
			{
				string deviceId = deviceValue.asString();
				Device *device = getDeviceFromId(deviceId);
				if (device)
				{
					Json::Value deviceValue = Json::objectValue;
						deviceValue["id"] = device->GetId();
						Json::Value deviceAttbute = Json::objectValue;
						device->BuildTelemetryValue(deviceAttbute);
						deviceValue["data"] = deviceAttbute;
						devicesValueRsp.append(deviceValue);
				}
			}
		}
		respValue["data"]["code"] = CODE_OK;
		respValue["data"]["device"] = devicesValueRsp;
	}
	else
	{
		respValue["data"]["code"] = CODE_FORMAT_ERROR;
	}
	respValue["cmd"] = "deviceUpdate";
	return CODE_OK;
}

int Gateway::OnGetAllDeviceStatus(Json::Value &reqValue, Json::Value &respValue)
{
	LOGD("OnGetAllDeviceStatus");
	Json::Value devicesValueRsp = Json::arrayValue;
	deviceListMtx.lock();
	for (const auto &[id, device] : deviceList)
	{
		Json::Value deviceValue;
		deviceValue["id"] = device->GetId();
		Json::Value deviceAttbute = Json::objectValue;
		device->BuildTelemetryValue(deviceAttbute);
		deviceValue["data"] = deviceAttbute;
		devicesValueRsp.append(deviceValue);
	}
	deviceListMtx.unlock();
	respValue["data"]["code"] = CODE_OK;
	respValue["data"]["device"] = devicesValueRsp;
	respValue["cmd"] = "deviceUpdate";
	return CODE_OK;
}

int Gateway::OnGetDeviceList(Json::Value &reqValue, Json::Value &respValue)
{
	LOGD("OnGetDeviceList");
	Json::Value devicesValueRsp = Json::arrayValue;
	for (const auto &[id, device] : deviceList)
	{
		Json::Value deviceValue;
		deviceValue["id"] = device->GetId();
		deviceValue["addr"] = (Json::UInt)device->GetAddr();
		deviceValue["type"] = (Json::UInt)device->GetType();
		deviceValue["mac"] = device->GetMac();
		deviceValue["ver"] = device->GetVersionStr();
		devicesValueRsp.append(deviceValue);
	}
	respValue["data"]["devices"] = devicesValueRsp;
	respValue["data"]["code"] = CODE_OK;
	respValue["cmd"] = "getDevListRsp";
	return CODE_OK;
}

int Gateway::OnNewDevice(Json::Value &reqValue, Json::Value &respValue)
{
	if (reqValue.isMember("device") && reqValue["device"].isArray())
	{
		Json::Value device = reqValue["device"];
		for (auto &temp : device)
		{
			if (temp.isMember("id") && temp["id"].isString() &&
				temp.isMember("name") && temp["name"].isString() &&
				temp.isMember("mac") && temp["mac"].isString() &&
				temp.isMember("type") && temp["type"].isInt() &&
				temp.isMember("data") && temp["data"].isObject())
			{
				string id = temp["id"].asString();
				string name = temp["name"].asString();
				string mac = temp["mac"].asString();
				int type = temp["type"].asInt();
				AddNewDevice(id, name, mac, temp["data"], 0, type, 0, true);
			}
		}
	}
	respValue["data"]["code"] = CODE_OK;
	respValue["cmd"] = "newDevRsp";
	return CODE_OK;
}

// TODO: delete device from room, group, scene,...
int Gateway::OnDeleteDevice(Json::Value &reqValue, Json::Value &respValue)
{
	if (reqValue.isMember("device") && reqValue["device"].isArray())
	{
		Json::Value successList = Json::arrayValue;
		Json::Value failedList = Json::arrayValue;
		Json::Value devicesValue = reqValue["device"];
		for (auto &deviceValue : devicesValue)
		{
			if (deviceValue.isString())
			{
				string deviceId = deviceValue.asString();
				Device *device = getDeviceFromId(deviceId);
				if (device)
				{
					//TODO: xoa tb ra mang rf
					delDevice(device);
					successList.append(deviceId);
				}
				else
				{
					LOGD("deviceId %s dose not exist", deviceId.c_str());
					failedList.append(deviceId);
				}
			}
		}
		respValue["data"]["code"] = 0;
		respValue["data"]["success"] = successList;
		respValue["data"]["failed"] = failedList;
	}
	else
	{
		respValue["data"]["code"] = CODE_FORMAT_ERROR;
	}
	respValue["cmd"] = "delDevRsp";
	return CODE_OK;
}

int Gateway::OnAddFavoriteDev(Json::Value &reqValue, Json::Value &respValue)
{
	if (reqValue.isMember("devlist") && reqValue["devlist"].isArray())
	{
		Json::Value devs = reqValue["devlist"];
		for (auto &temp : devs)
		{
			if (temp.isString())
			{
				string temp_dev = temp.asString();
				Device *dev = getDeviceFromId(temp_dev);
				if (dev)
				{
					for (const auto &[id, device] : deviceList)
					{
						if (id == temp_dev)
						{
							device->SetIsFavorite(true);
							database->DeviceUpdateFavorite(device);
						}
					}
				}
			}
		}
	}
	respValue["data"]["code"] = CODE_OK;
	respValue["cmd"] = "addFavoriteDevRsp";
	return CODE_OK;
}

int Gateway::OnDelFavoriteDev(Json::Value &reqValue, Json::Value &respValue)
{
	if (reqValue.isMember("devlist") && reqValue["devlist"].isArray())
	{
		Json::Value devs = reqValue["devlist"];
		for (auto &temp : devs)
		{
			if (temp.isString())
			{
				string temp_dev = temp.asString();
				Device *dev = getDeviceFromId(temp_dev);
				if (dev)
				{
					for (const auto &[id, device] : deviceList)
					{
						if (id == temp_dev)
						{
							device->SetIsFavorite(false);
							database->DeviceUpdateFavorite(device);
						}
					}
				}
			}
		}
	}
	respValue["data"]["code"] = CODE_OK;
	respValue["cmd"] = "delFavoriteDevRsp";
	return CODE_OK;
}

int Gateway::OnGetFavoriteDev(Json::Value &reqValue, Json::Value &respValue)
{
	Json::Value list = Json::arrayValue;
	for (const auto &[id, device] : deviceList)
	{
		if (device->GetIsFavorite())
		{
			list.append(id);
		}
	}
	respValue["data"]["devices"] = list;
	respValue["data"]["code"] = CODE_OK;
	respValue["cmd"] = "getFavoriteDevRsp";
	return CODE_OK;
}

int Gateway::OnUpdateDeviceName(Json::Value &reqValue, Json::Value &respValue)
{
	int rs = CODE_OK;
	if (reqValue.isMember("name") && reqValue["name"].isString() && reqValue.isMember("id") && reqValue["id"].isString())
	{
		string id = reqValue["id"].asString();
		string name = reqValue["name"].asString();
		Device *device = getDeviceFromId(id);
		if (device)
		{
			device->SetName(name);
			database->DeviceUpdate(device);

			Json::Value dataPushToHcApp;
			dataPushToHcApp["cmd"] = "updateDeviceName";
			dataPushToHcApp["data"] = reqValue;
			PublishToLocalMessage(dataPushToHcApp);
		}
		else
			rs = CODE_NOT_FOUND_DEVICE;
	}
	else
		rs = CODE_FORMAT_ERROR;

	respValue["data"]["code"] = rs;
	respValue["cmd"] = "updateDeviceNameRsp";
	return CODE_OK;
}

int Gateway::OnUpdateElementName(Json::Value &reqValue, Json::Value &respValue)
{
	int rs = CODE_OK;
	if (reqValue.isMember("id") && reqValue["id"].isString())
	{
		string id = reqValue["id"].asString();
		Device *device = getDeviceFromId(id);
		if (device)
		{
			Json::Value dataJson = device->GetData();
			string name = "";
			for (int i = 0; i < device->GetNumElement(); i++)
			{
				if (reqValue.isMember("nameElement" + to_string(i + 1)) && reqValue["nameElement" + to_string(i + 1)].isString())
				{
					name = reqValue["nameElement" + to_string(i + 1)].asString();
					device->SetNameElement(name, i);
					if (dataJson.isObject())
					{
						dataJson["nameElement" + to_string(i + 1)] = name;
					}
				}
			}

			device->SetData(dataJson);
			database->DeviceUpdateData(device);

			Json::Value dataPushToHcApp;
			dataPushToHcApp["cmd"] = "updateElementName";
			dataPushToHcApp["data"] = reqValue;
			PublishToLocalMessage(dataPushToHcApp);
		}
		else
			rs = CODE_NOT_FOUND_DEVICE;
	}
	else
		rs = CODE_FORMAT_ERROR;

	respValue["data"]["code"] = rs;
	respValue["cmd"] = "updateElementNameRsp";
	return CODE_OK;
}

int Gateway::OnGetElementName(Json::Value &reqValue, Json::Value &respValue)
{
	if (reqValue.isMember("id") && reqValue["id"].isString())
	{
		string devId = reqValue["id"].asString();
		Device *device = getDeviceFromId(devId);
		if (device)
		{
			respValue["data"]["id"] = devId;
			for (int i = 0; i < device->GetNumElement(); i++)
			{
				string nameElement = device->GetNameElement(i);
				if (nameElement == "")
					nameElement = "Nút " + to_string(i + 1);
				respValue["data"]["nameElement" + to_string(i + 1)] = nameElement;
			}
			respValue["data"]["code"] = CODE_OK;
		}
		else
		{
			LOGW("Device %s not found", devId.c_str());
			respValue["data"]["code"] = CODE_NOT_FOUND_DEVICE;
		}
	}
	else
	{
		LOGW("format error %s", reqValue.toString().c_str());
		respValue["data"]["code"] = CODE_FORMAT_ERROR;
	}
	respValue["cmd"] = "getElementNameRsp";
	return CODE_OK;
}

static int indexBt(string bt)
{
	string a[] = {"bt", "bt2", "bt3", "bt4", "bt5", "bt6"};
	for (int i = 0; i < 6; i++)
	{
		if (a[i] == bt)
		{
			return i;
		}
	}
	return -1;
}