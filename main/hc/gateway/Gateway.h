#pragma once

#include <string>
#include <map>
#include <functional>
#include <thread>
#include <mutex>
#include "json.h"
#include "Define.h"
#include "ErrorCode.h"
#include "CloudProtocol.h"
#include "LocalProtocol.h"
#include "Udp.h"
#include "Device.h"
#include "Group.h"
#include "Device.h"
#include "DeviceRf.h"
#include "RuleInputTimer.h"
#include "RuleOutputDevice.h"
#include "RuleOutputGroup.h"
#include "RuleOutputDelay.h"
#include "Room.h"
#include "Util.h"

using namespace std;

#define ROOM_ADDR_START 4096
#define ROOM_NUM_GROUPS_MAX 256
#define NUM_ROOMS_MAX 45

class Gateway : public CloudProtocol, public LocalProtocol, public Udp
{
private:
	string id;
	string mac;
	string version;
	string ble_netkey;
	string ble_appkey;
	string ble_devicekey;
	uint16_t ble_addr;
	uint32_t ble_iv_index;
	string dormitoryId;
	string refresh_token;
	string data;
	thread *udpBroadcastThread;
	atomic<bool> isUdpBroadcasting;
	atomic<bool> isAutoOta;

	bool isInternet;

	map<string, Device *> deviceList;
	map<string, Group *> groupList;
	map<string, Rule *> ruleList;
	map<string, Room *> roomList;

	mutex deviceListMtx;
	mutex groupListMtx;
	mutex ruleListMtx;
	mutex roomListMtx;

	time_t lastTimePingGwBle;

	void OnCloudConnect(bool isConnected, bool isReconnect);
	void OnLocalConnect(bool isConnected, bool isReconnect);

	int GatewayConnectToCloudNotice();

	// Udp message handle
	void InitUdpMessage();
	int OnUdpScanHc(Json::Value &reqValue, Json::Value &respValue);
	int OnUdpHcScanWifi(Json::Value &reqValue, Json::Value &respValue);
	int OnUdpHcSetup(Json::Value &reqValue, Json::Value &respValue);
	int OnUdpHcInfo(Json::Value &reqValue, Json::Value &respValue);
	int OnRpcSetPwMqttOnline(Json::Value &reqValue, Json::Value &respValue);
	int OnScanIpHc(Json::Value &reqValue, Json::Value &respValue);

	// Device
	void InitMqttMessageDevice();
	int OnControlDevice(Json::Value &reqValue, Json::Value &respValue);
	int OnGetDeviceStatus(Json::Value &reqValue, Json::Value &respValue);
	int OnGetAllDeviceStatus(Json::Value &reqValue, Json::Value &respValue);
	int OnGetDeviceList(Json::Value &reqValue, Json::Value &respValue);
	int OnNewDevice(Json::Value &reqValue, Json::Value &respValue);
	int OnDeleteDevice(Json::Value &reqValue, Json::Value &respValue);
	int OnAddFavoriteDev(Json::Value &reqValue, Json::Value &respValue);
	int OnDelFavoriteDev(Json::Value &reqValue, Json::Value &respValue);
	int OnGetFavoriteDev(Json::Value &reqValue, Json::Value &respValue);
	int OnUpdateDeviceName(Json::Value &reqValue, Json::Value &respValue);
	int OnUpdateElementName(Json::Value &reqValue, Json::Value &respValue);
	int OnGetElementName(Json::Value &reqValue, Json::Value &respValue);

	// Group
	void InitMqttMessageGroup();
	int OnControlGroup(Json::Value &reqValue, Json::Value &respValue);
	int OnGetGroupList(Json::Value &reqValue, Json::Value &respValue);
	int OnGetDevListInGroup(Json::Value &reqValue, Json::Value &respValue);
	int OnAddDeviceGroupBle(Json::Value &deviceList, Json::Value &respSuccessList, Json::Value &respFailList, Group *group);
	int OnCreateGroup(Json::Value &reqValue, Json::Value &respValue);
	int OnAddDeviceToGroup(Json::Value &reqValue, Json::Value &respValue);
	int OnDelDeviceGroupBle(Json::Value &deviceList, Json::Value &respSuccessList, Json::Value &respFailList, Group *group);
	int OnDeleteDeviceFromGroup(Json::Value &reqValue, Json::Value &respValue);
	int OnDeleteGroup(Json::Value &reqValue, Json::Value &respValue);
	int OnUpdateGroupName(Json::Value &reqValue, Json::Value &respValue);

	// Room
	void InitMqttMessageRoom();
	int DelDeviceFromAllRoom(string deviceId);
	int OnGetRoomList(Json::Value &reqValue, Json::Value &respValue);
	int OnGetDevListInRoom(Json::Value &reqValue, Json::Value &respValue);
	int CheckAddDevToRoom(Device *device, Room *room);
	int AddDevToGroupInRoom(Device *device, Group *group, uint32_t type);
	int OnCreateRoom(Json::Value &reqValue, Json::Value &respValue);
	int OnAddDeviceToRoom(Json::Value &reqValue, Json::Value &respValue);
	int OnDeleteDeviceFromRoom(Json::Value &reqValue, Json::Value &respValue);
	int OnDeleteRoom(Json::Value &reqValue, Json::Value &respValue);
	int OnGetGroupIntoRoom(Json::Value &reqValue, Json::Value &respValue);
	int OnUpdateRoomName(Json::Value &reqValue, Json::Value &respValue);

	// Rule
	void InitMqttMessageRule();
	int OnGetRuleList(Json::Value &reqValue, Json::Value &respValue);
	int OnGetRuleInfo(Json::Value &reqValue, Json::Value &respValue);
	// Rule V1
	int OnCreateRule(Json::Value &reqValue, Json::Value &respValue);
	int OnEditRule(Json::Value &reqValue, Json::Value &respValue);
	int OnDeleteRule(Json::Value &reqValue, Json::Value &respValue);
	int OnActiveRule(Json::Value &reqValue, Json::Value &respValue);
	int OnActionRule(Json::Value &reqValue, Json::Value &respValue);
	// Rule V2
	int OnCreateRuleV2(Json::Value &reqValue, Json::Value &respValue);
	int OnEditRuleV2(Json::Value &reqValue, Json::Value &respValue);
	int OnDeleteRuleV2(Json::Value &reqValue, Json::Value &respValue);
	int OnActiveRuleV2(Json::Value &reqValue, Json::Value &respValue);
	int OnActionRuleV2(Json::Value &reqValue, Json::Value &respValue);
	int OnActionRuleCloud(Json::Value &reqValue, Json::Value &respValue);
	int OnActionRuleCloudV3(Json::Value &reqValue, Json::Value &respValue);
	int OnAddFavoriteRule(Json::Value &reqValue, Json::Value &respValue);
	int OnDelFavoriteRule(Json::Value &reqValue, Json::Value &respValue);
	int OnGetFavoriteRule(Json::Value &reqValue, Json::Value &respValue);

	// Hc
	void InitMqttMessageHc();
	int OnUdpHcConnectCloud(Json::Value &reqValue, Json::Value &respValue);
	int OnControlHc(Json::Value &reqValue, Json::Value &respValue);
	int OnGetHcInfo(Json::Value &reqValue, Json::Value &respValue);
	int OnStartScanBle(Json::Value &reqValue, Json::Value &respValue);
	int OnStopScanBle(Json::Value &reqValue, Json::Value &respValue);
	int OnResetHC(Json::Value &reqValue, Json::Value &respValue);
	int OnVersionHC(Json::Value &reqValue, Json::Value &respValue);
	int OnOtaHc(Json::Value &reqValue, Json::Value &respValue);
	int OnOtaHcUrl(Json::Value &reqValue, Json::Value &respValue);
	int OnSetPasswordMqtt(Json::Value &reqValue, Json::Value &respValue);
	int OnBackupData(Json::Value &reqValue, Json::Value &respValue);
	int OnRestoreData(Json::Value &reqValue, Json::Value &respValue);

public:
	Gateway(string mac, string address, int port, string clientId, string username, string password, int keepalive, string localAddress = "localhost", int localPort = 1883, string localUsername = "", string localPassword = "", int localKeepalive = 10);
	~Gateway();
	void init();

	/**
	 * @brief Factory reset (call when hold reset button in 5s)
	 *
	 */
	void ResetFactory();
	void DelDatabase();

	/**
	 * @brief Send udp broadcast message to app when HC enters pairing mode
	 *
	 */
	void StartUdpBroadcast();
	void StopUdpBroadcast();
	int UdpBroadcastThread();

	void CheckAutoOta();
	int RestartBleGw();
	int CheckOnlineThread();
	void SendStatusDev();

	void AddDeviceToScanList(Device *scanDevice);

	Device *getDeviceFromMac(string mac);
	Device *getDeviceFromId(string id);
	DeviceRf *getDeviceRfFromAddr(uint16_t addr);

	void delDevice(Device *device);

	Group *getGroupFromId(string id);
	Group *getGroupFromAddr(uint16_t addr);
	void delGroup(Group *group);
	uint16_t getNextGroupAddr();

	Rule *getRuleFromId(string id);
	void delRule(Rule *rule);

	Room *getRoomFromId(string id);
	void delRoom(Room *room);
	uint16_t getNextRoomAddr();

	uint32_t GetNextAndroidProvisionAddr();
	uint32_t GetMaxAddrBle();
	map<string, Device *> GetListDevices();

	uint16_t getBleAddr();
	uint32_t getBleIvIndex();
	string getBleNetKey();
	string getBleAppKey();
	string getBleDeviceKey();
	string getDormitory();
	string getId();
	string getVersion();
	string getName();
	string getRefreshToken();
	string getData();
	string getMac();
	bool getAutoOta();

	void setBleAddr(uint16_t addr);
	void setBleIvIndex(uint32_t ivIndex);
	void setBleNetkey(string netkey);
	void setBleAppkey(string appkey);
	void setBleDevicekey(string devicekey);
	void setDormitory(string dormitory);
	void setId(string id);
	void setMac(string mac);
	void setVersion(string version);
	void setName(string name);
	void setRefreshToken(string refresh_token);
	void setData(string data);
	void setAutoOta(bool isAutoOta);

	void DelAllDevice();
	void DelAllGroup();
	void DelAllRule();
	void DelAllRoom();

	Device *AddNewDevice(string id, string name, string mac, Json::Value &dataJson, uint16_t addr, uint32_t type, uint16_t version, bool addDatabase);
	Group *AddNewGroup(Group *group, bool addDatabase);
	Room *AddNewRoom(Room *room, bool addDatabase);
	Rule *AddRule(Json::Value &ruleValue, bool addDatabase);
	Rule *AddRuleV2(Json::Value &ruleValue, bool addDatabase);

	int Do(Json::Value &dataValue);

	int pushDeviceUpdateCloud(Json::Value &dataValue);
	int pushNewDeviceLocal(Json::Value &dataValue);
	int pushDeviceUpdateLocal(Json::Value &dataValue);
	int pushNewDeviceCloud(Json::Value &dataValue);
	int pushStartAddHc(Json::Value &dataValue);
	int pushStopAddHc(Json::Value &dataValue);

	int isDevFast2Room(Device *device);

	time_t getLastTimePingGwBle();
	void setLastTimePingGwBle(time_t timeUpdate);

	// debug
	void printGroup();
	void printRoom();
};

extern Gateway *gateway;
