#include "Gateway.h"
#include "Log.h"
#include <unistd.h>
#include <stdio.h>
#include <algorithm>
#include <string.h>
#include <fstream>
#include <iostream>
#include <thread>
#include "json.h"
#include "Db.h"
#include "Util.h"
#include "Wifi.h"
#include "Ota.h"
#include "Base64.h"
#include "Config.h"
#include "TimerSchedule.h"

#ifdef ESP_PLATFORM
#include "Config.h"
#include "Led.h"
#include "esp_spiffs.h"
#include "esp_littlefs.h"
#endif
#include "Http.h"

#define TIME_CHECK_OTA 10800

Gateway *gateway = NULL;

Gateway::Gateway(string mac, string address, int port, string clientId, string username, string password, int keepalive,
				 string localAddress, int localPort, string localUsername, string localPassword, int localKeepalive)
	: CloudProtocol(mac, address, port, clientId, username, password, keepalive, true),
	  LocalProtocol(mac, localAddress, localPort, mac, localUsername, localPassword, localKeepalive, false),
	  Udp(8181)
{
	this->mac = mac;
	this->id = "";
	this->dormitoryId = "";
	this->refresh_token = "";
	this->ble_addr = 0;
	this->ble_iv_index = 0;
	this->ble_netkey = "";
	this->ble_appkey = "";
	this->ble_devicekey = "";
	this->data = "";
	this->isAutoOta = true;
	this->lastTimePingGwBle = time(NULL);
}

Gateway::~Gateway()
{
}

#ifdef ESP_PLATFORM
static void startCheckOnlineThread(void *data)
{
	Gateway *gateway = (Gateway *)data;
	gateway->CheckOnlineThread();
	vTaskDelete(NULL);
}

static void startUdpThread(void *data)
{
	Gateway *gateway = (Gateway *)data;
	gateway->UdpBroadcastThread();
	vTaskDelete(NULL);
}
#endif

void Gateway::init()
{
	Device::InitDeviceModelList();
	database->GatewayRead();
	LocalProtocol::init();
	CloudProtocol::init();
	Udp::init();

	InitUdpMessage();
	InitMqttMessageDevice();
	InitMqttMessageGroup();
	InitMqttMessageRoom();
	InitMqttMessageRule();
	InitMqttMessageHc();

#ifdef ESP_PLATFORM
	LOGI("Free memory: %d bytes, internal: %d bytes", esp_get_free_heap_size(), esp_get_free_internal_heap_size());
	// if (xTaskCreate(startUdpThread, "Udp", 5120, this, 7, NULL) != pdPASS)
	// {
	// 	LOGE("Failed to create task");
	// 	SetLedService(false);
	// }
	// vTaskDelay(10);
	if (xTaskCreate(startCheckOnlineThread, "CheckOnline", 5120, this, 7, NULL) != pdPASS)
	{
		LOGE("Failed to create task");
		SetLedService(false);
	}
	vTaskDelay(10);
#else
	thread udpBroadcastThread(bind(&Gateway::UdpBroadcastThread, this));
	udpBroadcastThread.detach();
	thread checkOnlineThread(bind(&Gateway::CheckOnlineThread, this));
	checkOnlineThread.detach();
#endif

	database->DeviceRead();
	database->DeviceBleChildRead();
#ifdef CONFIG_SAVE_ATTRIBUTE
	database->DeviceAttributeRead();
#endif
	database->RoomRead();
	database->GroupRead();
	database->DeviceInGroupRead();
	database->DeviceInRoomRead();
	database->RuleRead();

	if (gateway->getId().compare("") == 0)
	{
		id = mac;
		gateway->setId(id);
		database->GatewayAdd(gateway);
		database->GatewayRead();
	}

	string firmwareVer = STR(VERSION);
	if (getVersion() != firmwareVer)
	{
		setVersion(firmwareVer);
		database->GatewayUpdateVersion(this, firmwareVer);
	}

	LocalConnect();
	int cloudConnected = CloudConnect();

	// Get data isAutoOta
	Json::Value dataJson;
	dataJson.parse(gateway->getData());
	if (dataJson.isObject() && dataJson.isMember("isAutoOta") && dataJson["isAutoOta"].isBool())
	{
		this->isAutoOta = dataJson["isAutoOta"].asBool();
	}

	if (timerSchedule) // Pre-instantiated timerSchedule for gateway
	{
		timerSchedule->RegisterTimer(TIME_CHECK_OTA, std::bind(&Gateway::CheckAutoOta, this));
	}
}

void Gateway::OnCloudConnect(bool isConnected, bool isReconnect)
{
	LOGI("OnCloudConnect: %d", isConnected);
	Json::Value jsonValue;
	Json::Value dataValue;
	dataValue["status"] = isConnected ? 1 : 0;
	dataValue["version"] = STR(VERSION);
	dataValue["ip"] = Wifi::GetIP();
	jsonValue["cmd"] = "homeController";
	jsonValue["data"] = dataValue;
	LocalPublish(jsonValue);

	if (isConnected)
	{
		Util::LedInternet(true);
		OnlineHC(mac);
		GatewayConnectToCloudNotice();
		if (!isReconnect)
		{
			deviceListMtx.lock();
			for (const auto &[id, device] : deviceList)
			{
				device->PushAttributes();
			}
			deviceListMtx.unlock();
		}
		SendStatusDev();
#ifdef ESP_PLATFORM
		SetLedInternet(true);
#endif
	}
	else
	{
		Util::LedInternet(false);
#ifdef ESP_PLATFORM
		if (GetModeLedInternet() != LED_BLINK && GetModeLedInternet() != LED_FLASH)
			SetLedInternet(false);
#endif
	}
}

void Gateway::OnLocalConnect(bool isConnected, bool isReconnect)
{
	LOGI("OnLocalConnect: %d", isConnected);
}

void Gateway::DelDatabase()
{
	LOGW("delete db");
	delete database;
#ifdef ESP_PLATFORM
	if (unlink(DB_NAME) != 0)
	{
		LOGE("Failed to delete file\n");
	}

	if (database->IsHaveDb(DB_NAME_V1))
	{
		if (unlink(DB_NAME_V1) != 0)
		{
			LOGE("Failed to delete file db_v1\n");
		}
	}

	if (database->IsHaveDb(DB_NAME "1"))
	{
		if (unlink(DB_NAME "1") != 0)
		{
			LOGE("Failed to delete file db_restore\n");
		}
	}
// Unmount SPIFFS
#ifdef CONFIG_ENABLE_LITTLEFS
	esp_vfs_littlefs_unregister("/spiffs");
#else
	esp_vfs_spiffs_unregister("/spiffs");
#endif
#else
	string rmDb = "rm " DB_NAME;
	system(rmDb.c_str());
#endif
}

void Gateway::ResetFactory()
{
	LOGI("ResetFactory");
	//TODO: xoa mang rf

	DelDatabase();
	LOGE("tp4-1");
}

void Gateway::CheckAutoOta()
{
	if (this->getAutoOta())
	{
		Json::Value data;
		data["cmd"] = "checkAutoOta";
		data["rqi"] = Util::genRandRQI(16);
		data["data"]["mac"] = this->getMac();
		data["data"]["version"] = this->getVersion();
#ifdef ESP_PLATFORM
		data["data"]["type"] = 2;
#elif defined(__OPENWRT__)
		data["data"]["type"] = 1;
#elif defined(__ANDROID__)
		data["data"]["type"] = 3;
#endif
		CloudPublish(data);
	}
}

int Gateway::RestartBleGw()
{
	LOGW("Restart Gateway Ble");
#ifdef __ANDROID__
	Util::ExecuteCMD("su");
	Util::ExecuteCMD("echo 100 > /sys/class/gpio/export");
	Util::ExecuteCMD("echo out > /sys/class/gpio/gpio100/direction");
	Util::ExecuteCMD("echo 1 > /sys/class/gpio/gpio100/value");
	sleep(1);
	Util::ExecuteCMD("echo 0 > /sys/class/gpio/gpio100/value");
	Util::ExecuteCMD("echo 100 > /sys/class/gpio/unexport");
#elif defined(__OPENWRT__)
	Util::ExecuteCMD("echo '0' > /sys/class/gpio/gpio1/value");
	sleep(1);
	Util::ExecuteCMD("echo '1' > /sys/class/gpio/gpio1/value");
#elif defined(ESP_PLATFORM)
	SetGpioResetGwBle();
#endif
	return CODE_OK;
}

static string ST_array_icon[18] = {"01d", "02d", "03d", "04d", "09d", "10d", "11d", "13d", "50d", "01n", "02n", "03n", "04n", "09n", "10n", "11n", "13n", "50n"};

int Gateway::CheckOnlineThread()
{
	LOGI("Start CheckOnlineThread");
	time_t currentTime = 0;
	time_t oldTime = 0;
	time_t oldTimeCheckStatus = 0;
	uint32_t allTimeCheck = 0; // time total in a loop check
	bool deviceStateChange = false;

	Json::Value devicesData;
	Json::Value onlineValue;
	Json::Value offlineValue;
	offlineValue["stt"] = 0;
	onlineValue["stt"] = 1;

	Json::Value devicesStatusOld = Json::Value::null;

	// while (1)
	// {
	// 	if (!bleProtocol->IsProvision() && !LocalProtocol::IsBusy() && !CloudProtocol::IsBusy() && bleProtocol->isInitKey)
	// 	{
	// 		// deviceListMtx.lock();
	// 		devicesData = Json::Value::null;
	// 		allTimeCheck = deviceList.size() * 4;
	// 		for (const auto &[id, device] : deviceList)
	// 		{
	// 			if (!bleProtocol->IsProvision() && !LocalProtocol::IsBusy() && !CloudProtocol::IsBusy())
	// 			{
	// 				if (device->GetAddr() != 65535)
	// 				{
	// 					currentTime = time(NULL);
	// 					deviceStateChange = false;
	// 					if (device->lastOnlineState) // online
	// 					{
	// 						// neu thiet bi ho tro ban tin check trang thai online/offline
	// 						if (device->isNeedCheckOnline())
	// 						{
	// 							// thoi gian lan cuoi cung nhan ban tin hoac lan cuoi cung check qua 1 chu ky
	// 							if ((device->lastTimeActive + allTimeCheck) <= currentTime && (device->lastTimeCheckActive + allTimeCheck) <= currentTime)
	// 							{
	// 								bleProtocol->SendOnlineCheck(device->GetAddr(), device->GetType(), device->GetVersion());
	// 								device->lastTimeCheckActive = currentTime;
	// 							}
	// 							// 2 chu ky khong co ban tin phan hoi thi bao offline
	// 							if ((device->lastTimeActive + allTimeCheck * 2 + 1) < currentTime)
	// 							{
	// 								LOGI("Device %s addr 0x%04X offline", device->GetName().c_str(), device->GetAddr());
	// 								device->lastOnlineState = false;
	// 								deviceStateChange = true;
	// 							}
	// 						}
	// 						// neu thiet bi khong ho tro ban tin check trang thai online/offline
	// 						else
	// 						{
	// 							// 1 ngay khong co ban tin moi thi bao offline
	// 							if ((device->lastTimeActive + 60 * 60 * 24) < currentTime)
	// 							{
	// 								LOGI("Device %s addr 0x%04X offline", device->GetName().c_str(), device->GetAddr());
	// 								device->lastOnlineState = false;
	// 								deviceStateChange = true;
	// 							}
	// 						}
	// 					}
	// 					else
	// 					{
	// 						if (device->isNeedCheckOnline())
	// 						{
	// 							// thoi gian check qua 1 chu ky thi check lai
	// 							if ((device->lastTimeCheckActive + allTimeCheck) <= currentTime)
	// 							{
	// 								bleProtocol->SendOnlineCheck(device->GetAddr(), device->GetType(), device->GetVersion());
	// 								device->lastTimeCheckActive = currentTime;
	// 							}
	// 							// neu co ban tin moi trong vong 2 chu ky check thi bao online
	// 							if ((device->lastTimeActive + allTimeCheck * 2) >= currentTime)
	// 							{
	// 								LOGI("Device %s addr 0x%04X online", device->GetName().c_str(), device->GetAddr());
	// 								device->lastOnlineState = true;
	// 								deviceStateChange = true;
	// 							}
	// 						}
	// 						else
	// 						{
	// 							// trong ngay co ban tin thi online
	// 							if ((device->lastTimeActive + 60 * 60 * 24) >= currentTime)
	// 							{
	// 								LOGI("Device %s addr 0x%04X online", device->GetName().c_str(), device->GetAddr());
	// 								device->lastOnlineState = true;
	// 								deviceStateChange = true;
	// 							}
	// 						}
	// 					}
	// 					// send device state to server
	// 					if (deviceStateChange)
	// 					{
	// 						Json::Value deviceData;
	// 						deviceData["id"] = device->GetId();
	// 						if (device->lastOnlineState)
	// 							deviceData["data"] = onlineValue;
	// 						else
	// 							deviceData["data"] = offlineValue;
	// 						devicesData.append(deviceData);
	// 					}
	// 				}
	// 			}
	// 			else
	// 				break;
	// 		}

	// 		// deviceListMtx.unlock();
	// 		if (!devicesData.isNull())
	// 		{
	// 			Json::Value dataValue;
	// 			dataValue["device"] = devicesData;
	// 			gateway->pushDeviceUpdateLocal(dataValue);
	// 			gateway->pushDeviceUpdateCloud(dataValue);
	// 		}

	// 		if (allTimeCheck > 0)
	// 		{
	// 			currentTime = time(NULL);
	// 			// LOGE("current: %ld", currentTime);
	// 			// LOGE("lastime: %ld", getLastTimePingGwBle());
	// 			// LOGE("alltime: %d", allTimeCheck);
	// 			if (currentTime - getLastTimePingGwBle() > allTimeCheck)
	// 			{
	// 				setLastTimePingGwBle(time(NULL));
	// 				if (!bleProtocol->IsProvision())
	// 				{
	// 					// RestartBleGw();
	// 				}
	// 			}
	// 		}
	// 	}
	// 	sleep(1);
	// }
	return CODE_OK;
}

void Gateway::SendStatusDev()
{
	deviceListMtx.lock();
	map<string, Device *> tempDevList = deviceList;
	deviceListMtx.unlock();

	Json::Value devicesData;
	Json::Value onlineValue;
	Json::Value offlineValue;
	offlineValue["stt"] = 0;
	onlineValue["stt"] = 1;

	if (tempDevList.size() > 0)
	{
		for (auto &[id, dev] : tempDevList)
		{
			Json::Value deviceData;
			deviceData["id"] = dev->GetId();
			if (dev->isOnline())
				deviceData["data"] = onlineValue;
			else
				deviceData["data"] = offlineValue;
			devicesData.append(deviceData);
		}

		if (!devicesData.isNull())
		{
			Json::Value dataValue;
			dataValue["device"] = devicesData;
			pushDeviceUpdateLocal(dataValue);
			pushDeviceUpdateCloud(dataValue);
		}
	}
}

int Gateway::UdpBroadcastThread()
{
	LOGI("Start UdpBroadcastThread");
	struct sockaddr_in s;
	memset(&s, 0, sizeof(struct sockaddr_in));
	s.sin_family = AF_INET;
	s.sin_port = htons(8181);
	string ip = Wifi::GetIP();
	LOGD("IP: %s", ip.c_str());
	if (ip.compare("10.10.10.1") == 0)
	{
		inet_pton(AF_INET, "10.10.10.255", &s.sin_addr);
	}
	else
	{
		s.sin_addr.s_addr = htonl(INADDR_BROADCAST);
	}

	Json::Value hcBroadcastValue;
	Json::Value hcInfoValue;
	Json::Value appInfoValaue;
	Json::Value dataValue;
	hcBroadcastValue["CMD"] = "HC_BROADCAST";
#ifdef ESP_PLATFORM
	hcBroadcastValue["NAME"] = "minihub" + mac;
#else
	hcBroadcastValue["NAME"] = "hc" + mac;
#endif
	hcBroadcastValue["REQUEST_ID"] = Util::genRandRQI(16);
	hcBroadcastValue["TIME"] = Util::GetCurrentTimeStr();
	hcBroadcastValue["CONNECTION_TYPE"] = 0;
	hcInfoValue["TYPE"] = 3;
	hcInfoValue["DORMITORY_ID"] = dormitoryId;
	hcInfoValue["MAC"] = mac;
	hcInfoValue["VERSION"] = STR(VERSION);
	hcInfoValue["IP"] = Wifi::GetIP();
	hcBroadcastValue["FROM"] = hcInfoValue;
	appInfoValaue["TYPE"] = 0;
	hcBroadcastValue["TO"] = appInfoValaue;
	if (Wifi::GetIP().compare("10.10.10.1") == 0)
	{
		dataValue["CONNECTION_MODE"] = "Wifi";
	}
	else
	{
		dataValue["CONNECTION_MODE"] = "Lan";
	}
	hcBroadcastValue["DATA"] = dataValue;
	string dataStr = hcBroadcastValue.toString();
	bool ledInternet = Util::GetStatusLedInternet();
	isUdpBroadcasting = false;
	while (1)
	{
		if (isUdpBroadcasting)
		{
			Util::LedInternet(false);
			SLEEP_MS(500);
			send(dataStr, &s, sizeof(s));
			Util::LedInternet(true);
			SLEEP_MS(500);
		}
		else
		{
			sleep(1);
		}
	}
	return CODE_OK;
}

void Gateway::StartUdpBroadcast()
{
	LOGW("StartUdpBroadcast");
	isUdpBroadcasting = true;
}

void Gateway::StopUdpBroadcast()
{
	LOGW("StopUdpBroadcast");
	isUdpBroadcasting = false;
}

int Gateway::GatewayConnectToCloudNotice()
{
	LOGD("OnGatewayConnectToCloudNotice");
	Json::Value respValue;
	Json::Value from;
	Json::Value to;
	Json::Value data;

	respValue["CMD"] = "HC_UPDATE";
	respValue["REQUEST_ID"] = Util::genRandRQI(16);
	respValue["TIME"] = Util::GetCurrentTimeStr();
	respValue["CONNECTION_TYPE"] = 3; // Connect mqtt to cloud

	from["TYPE"] = 2;
	from["DORMITORY_ID"] = dormitoryId;
	from["IP"] = Wifi::GetIP();
	from["MAC"] = mac;
	from["VERSION"] = STR(VERSION);
	respValue["FROM"] = from;

	to["TYPE"] = 1;
	to["ENVIRONMENT"] = "test";
	respValue["TO"] = to;

	// respValue["DATA"] = data;

	return CloudPublish(respValue.toString());
}

void Gateway::AddDeviceToScanList(Device *scanDevice)
{
	Json::Value jsonValue;
	Json::Value dataValue;
	if (!scanDevice)
	{
		LOGW("scanDevice null");
		return;
	}
	Device *temp_dev = getDeviceFromId(scanDevice->GetId());
	if (temp_dev)
	{
		database->DelDevExist(temp_dev);
	}

	Json::Value devValue;
	devValue["id"] = scanDevice->GetId();
	devValue["addr"] = scanDevice->GetAddr();
	devValue["ver"] = scanDevice->GetVersionStr();
	devValue["mac"] = scanDevice->GetMac();
	devValue["data"] = scanDevice->GetData();
	devValue["type"] = (Json::Value::UInt)scanDevice->GetType();
	jsonValue["device"].append(devValue);
	pushNewDeviceCloud(jsonValue);
	pushNewDeviceLocal(jsonValue);
}

Device *Gateway::AddNewDevice(string id, string name, string mac, Json::Value &dataJson, uint16_t addr, uint32_t type, uint16_t version, bool addDatabase)
{
	LOGI("Add new device id: %s, name: %s, mac: %s, addr: 0x%04X, type: 0x%04X, verion: %d", id.c_str(), name.c_str(), mac.c_str(), addr, type, version);
	Device *device = getDeviceFromId(id);
	if (device)
	{
		//TODO: xoa device cu
	}

	switch (type)
	{
	case 0:
		break;

	default:
		LOGW("Add new device not support type: 0x%04X", type);
		break;
	}

	if (device)
	{
		deviceList[id] = device;
		if (addDatabase)
		{
			database->DeviceAdd(device);
		}
	}
	else
	{
		LOGW("Add new device not support type: 0x%04X", type);
	}
	return device;
}

Group *Gateway::AddNewGroup(Group *group, bool addDatabase)
{
	if (group)
	{
		if (addDatabase)
		{
			int rs = database->GroupAdd(group);
			if (rs)
			{
				LOGW("rs: %d", rs);
				return NULL;
			}
		}
		groupListMtx.lock();
		groupList[group->GetId()] = group;
		groupListMtx.unlock();
	}
	return group;
}

Rule *Gateway::AddRule(Json::Value &ruleValue, bool addDatabase)
{
	LOGD("OnAddRule");
	if (ruleValue.isMember("id") && ruleValue["id"].isString() &&
		ruleValue.isMember("name") && ruleValue["name"].isString() &&
		ruleValue.isMember("type") && ruleValue["type"].isInt() &&
		ruleValue.isMember("input") && ruleValue["input"].isObject() &&
		ruleValue.isMember("output") && ruleValue["output"].isArray())
	{
		string id = ruleValue["id"].asString();
		int type = ruleValue["type"].asInt();
		Json::Value inputValue = ruleValue["input"];
		Json::Value outputValues = ruleValue["output"];
		string name = ruleValue["name"].asString();
		int repeat = 255;
		uint16_t addr = 0;
		Rule *rule = NULL;

		if (inputValue.isMember("timer") && inputValue["timer"].isObject())
		{
			Json::Value timer = inputValue["timer"];
			if (timer.isMember("start") && timer["start"].isString())
			{
				repeat = 0;
				if (inputValue.isMember("repeat") && inputValue["repeat"].isInt())
				{
					repeat = inputValue["repeat"].asInt();
				}
				string startAt = timer["start"].asString();
				string endAt = "";
				if (timer.isMember("end") && timer["end"].isString())
				{
					endAt = timer["end"].asString();
				}
				int startAtInt = Util::ConvertStrTimeToInt(startAt);
				int endAtInt = Util::ConvertStrTimeToInt(endAt);
				if ((startAtInt == endAtInt) || (startAtInt > 0 && endAtInt < 0))
				{
					rule = new Rule(id, (RuleType)type, repeat, name, addr, ruleValue);
					RuleInputTimer *ruleInputTimer = new RuleInputTimer(rule, startAtInt, repeat);
					rule->AddRuleInput(ruleInputTimer);
				}
				else
					rule = new Rule(id, (RuleType)type, repeat, name, addr, startAtInt, endAtInt, ruleValue, false);
			}
		}
		else
		{
			rule = new Rule(id, (RuleType)type, repeat, name, addr, ruleValue);
		}

		if (rule)
		{
			if (ruleValue.isMember("enable") && ruleValue["enable"].isInt())
				rule->SetStatus(ruleValue["enable"].asInt());
			// if (ruleValue.isMember("isFirstRun") && ruleValue["isFirstRun"].isBool())
			// {
			// 	rule->SetFirstRun(ruleValue["isFirstRun"].asBool());
			// }

			if (inputValue.isMember("device") && inputValue["device"].isArray())
			{
				Json::Value devicesJson = inputValue["device"];
				for (auto &deviceJson : devicesJson)
				{
					if (deviceJson.isObject() && deviceJson.isMember("id") && deviceJson["id"].isString() &&
						deviceJson.isMember("data") && deviceJson["data"].isObject())
					{
						string deviceId = deviceJson["id"].asString();
						Device *deviceInRule = getDeviceFromId(deviceId);
						if (deviceInRule)
						{
							Json::Value dataJson = deviceJson["data"];
							RuleInputDevice *ruleInputDevice = new RuleInputDevice(rule, deviceInRule, dataJson);
							rule->AddRuleInput(ruleInputDevice);
						}
						else
							LOGW("Device not found");
					}
				}
			}

			for (Json::Value::ArrayIndex i = 0; i < outputValues.size(); i++)
			{
				Json::Value outputValue = outputValues[i];
				if (outputValue.isMember("delay"))
				{
					RuleOutputDelay *ruleOutputDelay = new RuleOutputDelay(outputValue["delay"].asInt());
					rule->AddRuleOutput(ruleOutputDelay);
				}
				else if (outputValue.isMember("deviceId"))
				{
					if (outputValue["deviceId"].isString() && outputValue.isMember("data") && outputValue["data"].isObject())
					{
						Json::Value dataValue = outputValue["data"];
						string id = outputValue["deviceId"].asString();
						Device *device = gateway->getDeviceFromId(id);
						if (device)
						{
							RuleOutputDevice *ruleOutputDevice = new RuleOutputDevice(device, dataValue);
							rule->AddRuleOutput(ruleOutputDevice);
						}
						else
							LOGW("Device not found");
					}
				}
				else if (outputValue.isMember("groupId"))
				{
					if (outputValue["groupId"].isString() && outputValue.isMember("data") && outputValue["data"].isObject())
					{
						Json::Value dataValue = outputValue["data"];
						string id = outputValue["groupId"].asString();
						Group *group = gateway->getGroupFromId(id);
						if (group)
						{
							RuleOutputGroup *ruleOutputGroup = new RuleOutputGroup(group, dataValue);
							rule->AddRuleOutput(ruleOutputGroup);
						}
					}
				}
			}
			ruleListMtx.lock();
			ruleList[id] = rule;
			ruleListMtx.unlock();
			if (addDatabase)
			{
				string ruleStr = ruleValue.toString();
				// ruleStr.erase(remove_if(ruleStr.begin(), ruleStr.end(), ::isspace), ruleStr.end());
				database->RuleAdd(rule, ruleStr, 0);
				bool isFirstStt = false;
				if (repeat == 0)
				{
					isFirstStt = true;
				}
				rule->SetFirstRun(isFirstStt);
				database->RuleUpdateFirstRun(rule, isFirstStt);
			}

			if (ruleValue.isMember("roomId") && ruleValue["roomId"].isString())
			{
				string roomId = ruleValue["roomId"].asString();
				Room *room = getRoomFromId(roomId);
				if (room)
				{
					room->AddRule(rule, true, true);
				}
			}
		}
		else
			LOGW("Rule null");
		return rule;
	}
	else
		LOGE("New rule error, out of memory");
	return NULL;
}

Rule *Gateway::AddRuleV2(Json::Value &ruleValue, bool addDatabase)
{
	// TODO: Check Rule id exist
	LOGD("OnAddRuleV2");
	if (ruleValue.isMember("id") && ruleValue["id"].isString() &&
		ruleValue.isMember("name") && ruleValue["name"].isString() &&
		ruleValue.isMember("type") && ruleValue["type"].isInt() &&
		ruleValue.isMember("input") && ruleValue["input"].isObject() &&
		ruleValue.isMember("output") && ruleValue["output"].isArray())
	{
		string id = ruleValue["id"].asString();
		int type = ruleValue["type"].asInt();
		Json::Value inputValue = ruleValue["input"];
		Json::Value outputValues = ruleValue["output"];
		string name = ruleValue["name"].asString();
		uint16_t addr = 0;
		Rule *rule = NULL;
		bool isFullDay = true;
		int repeat = 255;

		if (ruleValue.isMember("time") && ruleValue["time"].isObject())
		{
			Json::Value timeRule = ruleValue["time"];
			if (timeRule.isMember("fullDay") && timeRule["fullDay"].isBool() &&
				timeRule.isMember("repeat") && timeRule["repeat"].isInt())
			{
				isFullDay = timeRule["fullDay"].asBool();
				repeat = timeRule["repeat"].asInt();
				if (isFullDay)
				{
					rule = new Rule(id, (RuleType)type, repeat, name, addr, ruleValue);
				}
				else
				{
					if (timeRule.isMember("start") && timeRule["start"].isString() &&
						timeRule.isMember("end") && timeRule["end"].isString())
					{
						string startRule = timeRule["start"].asString();
						string endRule = timeRule["end"].asString();
						rule = new Rule(id, (RuleType)type, repeat, name, addr, Util::ConvertStrTimeToInt(startRule), Util::ConvertStrTimeToInt(endRule), ruleValue, false);
					}
					else
					{
						LOGW("Time format error");
						return NULL;
					}
				}
			}
		}

		if (rule)
		{
			if (ruleValue.isMember("enable") && ruleValue["enable"].isInt())
				rule->SetStatus(ruleValue["enable"].asInt());

			// if (ruleValue.isMember("isFirstRun") && ruleValue["isFirstRun"].isBool())
			// 	rule->SetFirstRun(ruleValue["isFirstRun"].asBool());

			// parse input
			if (inputValue.isMember("timer") && inputValue["timer"].isArray())
			{
				Json::Value timersJson = inputValue["timer"];
				for (auto &timerJson : timersJson)
				{
					if (timerJson.isMember("time") && timerJson["time"].isString() &&
						timerJson.isMember("repeat") && timerJson["repeat"].isInt())
					{
						string timerTime = timerJson["time"].asString();
						int timerRepeat = timerJson["repeat"].asInt();
						RuleInputTimer *ruleInputTimer = new RuleInputTimer(rule, Util::ConvertStrTimeToInt(timerTime), timerRepeat);
						rule->AddRuleInput(ruleInputTimer);
					}
				}
			}

			if (inputValue.isMember("device") && inputValue["device"].isArray())
			{
				Json::Value devicesJson = inputValue["device"];
				for (auto &deviceJson : devicesJson)
				{
					if (deviceJson.isObject() && deviceJson.isMember("id") && deviceJson["id"].isString() &&
						deviceJson.isMember("data") && deviceJson["data"].isObject())
					{
						string deviceId = deviceJson["id"].asString();
						Device *deviceInRule = getDeviceFromId(deviceId);
						if (deviceInRule)
						{
							Json::Value dataJson = deviceJson["data"];
							RuleInputDevice *ruleInputDevice = new RuleInputDevice(rule, deviceInRule, dataJson);
							rule->AddRuleInput(ruleInputDevice);
						}
						else
							LOGW("Device not found");
					}
				}
			}

			// parse output
			for (Json::Value::ArrayIndex i = 0; i < outputValues.size(); i++)
			{
				Json::Value outputValue = outputValues[i];
				if (outputValue.isMember("time") && outputValue["time"].isInt())
				{
					RuleOutputDelay *ruleOutputDelay = new RuleOutputDelay(outputValue["time"].asInt());
					rule->AddRuleOutput(ruleOutputDelay);
				}
				else if (outputValue.isMember("devId"))
				{
					if (outputValue["devId"].isString() && outputValue.isMember("data") && outputValue["data"].isObject())
					{
						Json::Value dataValue = outputValue["data"];
						string id = outputValue["devId"].asString();
						Device *device = gateway->getDeviceFromId(id);
						if (device)
						{
							RuleOutputDevice *ruleOutputDevice = new RuleOutputDevice(device, dataValue);
							rule->AddRuleOutput(ruleOutputDevice);
						}
						else
							LOGW("Device not found");
					}
				}
				else if (outputValue.isMember("groupId"))
				{
					if (outputValue["groupId"].isString() && outputValue.isMember("data") && outputValue["data"].isObject())
					{
						Json::Value dataValue = outputValue["data"];
						string id = outputValue["groupId"].asString();
						Group *group = gateway->getGroupFromId(id);
						if (group)
						{
							RuleOutputGroup *ruleOutputGroup = new RuleOutputGroup(group, dataValue);
							rule->AddRuleOutput(ruleOutputGroup);
						}
					}
				}
			}
			ruleListMtx.lock();
			ruleList[id] = rule;
			ruleListMtx.unlock();
			if (addDatabase)
			{
				ruleValue["typeRule"] = 2;
				string ruleStr = ruleValue.toString();
				// ruleStr.erase(remove_if(ruleStr.begin(), ruleStr.end(), ::isspace), ruleStr.end());
				database->RuleAdd(rule, ruleStr, 0);

				rule->SetFirstRun(false);
				database->RuleUpdateFirstRun(rule, false);
			}
		}
		else
			LOGW("Rule null");
		return rule;
	}
	else
		LOGE("New rule error, out of memory");
	return NULL;
}

Room *Gateway::AddNewRoom(Room *room, bool addDatabase)
{
	if (room)
	{
		roomList[room->GetId()] = room;
		if (addDatabase)
		{
			database->RoomAdd(room);
		}
	}
	AddNewGroup(room, false);
	return room;
}

uint16_t Gateway::getBleAddr()
{
	return ble_addr;
}

uint32_t Gateway::getBleIvIndex()
{
	return ble_iv_index;
}

string Gateway::getBleNetKey()
{
	return ble_netkey;
}

string Gateway::getBleAppKey()
{
	return ble_appkey;
}

string Gateway::getBleDeviceKey()
{
	return ble_devicekey;
}

string Gateway::getDormitory()
{
	return dormitoryId;
}

string Gateway::getId()
{
	return id;
}

string Gateway::getVersion()
{
	return version;
}

string Gateway::getName()
{
	return "";
}

string Gateway::getRefreshToken()
{
	return refresh_token;
}

string Gateway::getData()
{
	return data;
}

string Gateway::getMac()
{
	return mac;
}

bool Gateway::getAutoOta()
{
	return this->isAutoOta;
}

void Gateway::setBleAddr(uint16_t addr)
{
	this->ble_addr = addr;
}

void Gateway::setBleIvIndex(uint32_t ivIndex)
{
	this->ble_iv_index = ivIndex;
}

void Gateway::setBleNetkey(string netkey)
{
	this->ble_netkey = netkey;
}

void Gateway::setBleAppkey(string appkey)
{
	this->ble_appkey = appkey;
}

void Gateway::setBleDevicekey(string devicekey)
{
	this->ble_devicekey = devicekey;
}

void Gateway::setDormitory(string dormitory)
{
	this->dormitoryId = dormitory;
}

void Gateway::setRefreshToken(string refresh_token)
{
	this->refresh_token = refresh_token;
}
void Gateway::setData(string data)
{
	this->data = data;
}

void Gateway::setId(string id)
{
	this->id = id;
}

void Gateway::setMac(string mac)
{
	this->mac = mac;
}

void Gateway::setVersion(string version)
{
	this->version = version;
}

void Gateway::setName(string name)
{
}

void Gateway::setAutoOta(bool isAutoOta)
{
	this->isAutoOta = isAutoOta;
}

int Gateway::OnRpcSetPwMqttOnline(Json::Value &reqValue, Json::Value &respValue)
{
	if (reqValue.isMember("DATA") && reqValue["DATA"].isObject())
	{
		respValue["CMD"] = "SET_PASSWD_MQTT_ONLINE";
		Json::Value dataJsonRsp = Json::objectValue;
		int status = 0;
		Json::Value dataValue = reqValue["DATA"];
		if (dataValue.isMember("PASSWD") && dataValue["PASSWD"].isString())
		{
			string password = dataValue["PASSWD"].asString();
			string user = "";

#ifdef ESP_PLATFORM
			user = "minihub-" + mac;
#else
			user = "hc-" + mac;
#endif

			if (config->SetClientId(user))
			{
				if (config->SetUsername(user))
				{
					if (config->SetPort(8883))
					{
						if (config->SetPassword(password))
						{
							status = 1;
						}
						else
						{
							status = 0;
						}
					}
					else
					{
						status = 0;
					}
				}
				else
				{
					status = 0;
				}
			}
			else
			{
				status = 0;
			}
			dataJsonRsp["STATUS"] = status;
			respValue["DATA"] = dataJsonRsp;
			return CODE_EXIT;
		}
	}
	return CODE_ERROR;
}

void Gateway::DelAllDevice()
{
	deviceListMtx.lock();
	for (auto &[id, device] : deviceList)
		delete device;
	deviceList.clear();
	deviceListMtx.unlock();
}

void Gateway::DelAllGroup()
{
	groupListMtx.lock();
	for (auto &[id, group] : groupList)
		delete group;
	groupList.clear();
	groupListMtx.unlock();
}

void Gateway::DelAllRule()
{
	ruleListMtx.lock();
	for (auto &[id, rule] : ruleList)
		delete rule;
	ruleList.clear();
	ruleListMtx.unlock();
}
void Gateway::DelAllRoom()
{
	roomListMtx.lock();
	for (auto &[id, room] : roomList)
		delete room;
	roomList.clear();
	roomListMtx.unlock();
}

int Gateway::Do(Json::Value &dataValue)
{
	LOGV("Do data: %s", dataValue.toString().c_str());
	return CODE_FORMAT_ERROR;
}

int Gateway::pushDeviceUpdateLocal(Json::Value &dataValue)
{
	return PublishToLocalMessage("deviceUpdate", dataValue, "deviceUpdateRsp", NULL, 0);
}

int Gateway::pushDeviceUpdateCloud(Json::Value &dataValue)
{
	return PublishToCloudMessage("deviceUpdate", dataValue, "deviceUpdateRsp", NULL);
}

int Gateway::pushNewDeviceCloud(Json::Value &dataValue)
{
	return PublishToCloudMessage("newDev", dataValue, "newDevRsp", NULL);
}

int Gateway::pushNewDeviceLocal(Json::Value &dataValue)
{
	return PublishToLocalMessage("newDev", dataValue, "newDevRsp", NULL, 0);
}

int Gateway::pushStartAddHc(Json::Value &dataValue)
{
	return PublishToLocalMessage("startAddHc", dataValue, "startAddHcRsp", NULL, 0);
}

int Gateway::pushStopAddHc(Json::Value &dataValue)
{
	return PublishToLocalMessage("stopAddHc", dataValue, "stopAddHcRsp", NULL, 0);
}

void Gateway::printGroup()
{
	for (auto &[id, grp] : groupList)
	{
		LOGI("group: %s", id.c_str());
		for (auto &dev : grp->deviceList)
		{
			LOGI("\tdev:%s: %d", dev->device->GetId().c_str(), dev->epId);
		}
	}
}

time_t Gateway::getLastTimePingGwBle()
{
	return this->lastTimePingGwBle;
}

void Gateway::setLastTimePingGwBle(time_t timeUpdate)
{
	this->lastTimePingGwBle = timeUpdate;
}

void Gateway::printRoom()
{
	for (auto &[id, rm] : roomList)
	{
		LOGI("room: %s", id.c_str());
		for (auto &dev : rm->deviceList)
		{
			LOGI("\tdev:%s: %d: %d", dev->device->GetId().c_str(), dev->device->GetAddr(), dev->epId);
		}
	}
}
