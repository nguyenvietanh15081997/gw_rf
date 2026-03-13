#include "Gateway.h"
#include "Log.h"
#include "Wifi.h"
#include "Base64.h"
#include "Config.h"
#include "Db.h"
#include "Http.h"
#include <fstream>
#include <string.h>
#include <sys/stat.h>
#include <stdlib.h>
#include <unistd.h>
#include <dirent.h>

#ifdef __ANDROID__
#include "AndroidBleProtocol.h"
#endif

void Gateway::InitMqttMessageHc()
{
	OnDeviceRpcCallbackRegister("controlHc", bind(&Gateway::OnControlHc, this, placeholders::_1, placeholders::_2));
	OnDeviceRpcCallbackRegister("getHcInfo", bind(&Gateway::OnGetHcInfo, this, placeholders::_1, placeholders::_2));
	OnDeviceRpcCallbackRegister("startScanBle", bind(&Gateway::OnStartScanBle, this, placeholders::_1, placeholders::_2));
	OnDeviceRpcCallbackRegister("stopScanBle", bind(&Gateway::OnStopScanBle, this, placeholders::_1, placeholders::_2));
	// OnDeviceRpcCallbackRegister("resetHc", bind(&Gateway::OnResetHC, this, placeholders::_1, placeholders::_2));
	OnDeviceRpcCallbackRegister("versionHc", bind(&Gateway::OnVersionHC, this, placeholders::_1, placeholders::_2));
	OnDeviceRpcCallbackRegister("otaHC", bind(&Gateway::OnOtaHc, this, placeholders::_1, placeholders::_2));
	OnDeviceRpcCallbackRegister("otaHCUrl", bind(&Gateway::OnOtaHcUrl, this, placeholders::_1, placeholders::_2));
	OnDeviceRpcCallbackRegister("hcBackupData", bind(&Gateway::OnBackupData, this, placeholders::_1, placeholders::_2));
	OnDeviceRpcCallbackRegister("hcRestoreData", bind(&Gateway::OnRestoreData, this, placeholders::_1, placeholders::_2));

	OnLocalCallbackRegister("hcConnectToCloud", bind(&Gateway::OnUdpHcConnectCloud, this, placeholders::_1, placeholders::_2));
	OnLocalCallbackRegister("controlHc", bind(&Gateway::OnControlHc, this, placeholders::_1, placeholders::_2));
	OnLocalCallbackRegister("getHcInfo", bind(&Gateway::OnGetHcInfo, this, placeholders::_1, placeholders::_2));
	OnLocalCallbackRegister("startScanBle", bind(&Gateway::OnStartScanBle, this, placeholders::_1, placeholders::_2));
	OnLocalCallbackRegister("stopScanBle", bind(&Gateway::OnStopScanBle, this, placeholders::_1, placeholders::_2));
	OnLocalCallbackRegister("resetHc", bind(&Gateway::OnResetHC, this, placeholders::_1, placeholders::_2));
	OnLocalCallbackRegister("versionHc", bind(&Gateway::OnVersionHC, this, placeholders::_1, placeholders::_2));
	OnLocalCallbackRegister("otaHC", bind(&Gateway::OnOtaHc, this, placeholders::_1, placeholders::_2));
	OnLocalCallbackRegister("otaHCUrl", bind(&Gateway::OnOtaHcUrl, this, placeholders::_1, placeholders::_2));
	OnLocalCallbackRegister("setPasswordMqtt", bind(&Gateway::OnSetPasswordMqtt, this, placeholders::_1, placeholders::_2));
	OnLocalCallbackRegister("hcBackupData", bind(&Gateway::OnBackupData, this, placeholders::_1, placeholders::_2));
	OnLocalCallbackRegister("hcRestoreData", bind(&Gateway::OnRestoreData, this, placeholders::_1, placeholders::_2));
}

int Gateway::OnUdpHcConnectCloud(Json::Value &reqValue, Json::Value &respValue)
{
	LOGD("OnRpcHcConnectCloud");
	if (reqValue.isMember("latitude") && reqValue["latitude"].isDouble() &&
		reqValue.isMember("longitude") && reqValue["longitude"].isDouble())
	{
		Json::Value dataJson;
		dataJson["latitude"] = reqValue["latitude"].asDouble();
		dataJson["longitude"] = reqValue["longitude"].asDouble();
		this->setData(dataJson.toString());
		database->GatewayUpdateData(this, dataJson.toString());
	}

	if (reqValue.isMember("dormitoryId") && reqValue["dormitoryId"].isString())
	{
		string dormitoryId = reqValue["dormitoryId"].asString();
		if (getDormitory() == "")
		{
			this->setDormitory(dormitoryId);
			database->GatewayUpdateDormitory(this, dormitoryId);
		}
		else
			LOGW("Dormitory is already set");
		respValue["data"]["code"] = CODE_OK;
	}
	else
	{
		respValue["data"]["code"] = CODE_ERROR;
	}

	if (reqValue.isMember("refreshToken") && reqValue["refreshToken"].isString())
	{
		string refreshToken = reqValue["refreshToken"].asString();
		this->setRefreshToken(refreshToken);
		database->GatewayUpdateRefreshToken(this, refreshToken);
	}

	respValue["cmd"] = "hcConnectToCloudRsp";
	return CODE_OK;
}

int Gateway::OnControlHc(Json::Value &reqValue, Json::Value &respValue)
{
	LOGD("OnControlHc");
	int rs = Do(reqValue);
	respValue["data"]["code"] = rs;
	respValue["cmd"] = "controlHcRsp";
	return CODE_OK;
}

int Gateway::OnGetHcInfo(Json::Value &reqValue, Json::Value &respValue)
{
	LOGD("OnGetHcInfo");
	Json::Value dataValue;
	dataValue["mac"] = mac;
	dataValue["ip"] = Wifi::GetIP();
	dataValue["isConnectCloud"] = CloudProtocol::isConnected();
	dataValue["name"] = "RD HC";
	dataValue["type"] = MODEL;
	dataValue["ver"] = STR(VERSION);
	if (this->dormitoryId == "")
	{
		dataValue["isInHome"] = false;
	}
	else
	{
		dataValue["isInHome"] = true;
	}
	respValue["data"] = dataValue;
	respValue["cmd"] = "getHcInfoRsp";
	return CODE_OK;
}

int Gateway::OnStartScanBle(Json::Value &reqValue, Json::Value &respValue)
{
	int rsCode = CODE_OK;
	// TODO: quet tb rf
	respValue["data"]["code"] = rsCode;
	respValue["cmd"] = "startScanBle";

	return CODE_OK;
}

int Gateway::OnStopScanBle(Json::Value &reqValue, Json::Value &respValue)
{
	int rsCode = CODE_OK;
	// TODO: dung quet tb rf

	respValue["data"]["code"] = rsCode;
	respValue["cmd"] = "stopScanBle";
	return CODE_OK;
}

int Gateway::OnResetHC(Json::Value &reqValue, Json::Value &respValue)
{
	LOGW("OnResetFactory");
	ResetFactory();
	Json::Value deviceList = Json::arrayValue;
	respValue["data"]["code"] = CODE_OK;
	respValue["cmd"] = "resetHcRsp";
	return CODE_FACTORY;
}

int Gateway::OnVersionHC(Json::Value &reqValue, Json::Value &respValue)
{
	LOGD("Version HC");
	respValue["data"]["code"] = CODE_OK;
	respValue["data"]["version"] = STR(VERSION);
	respValue["cmd"] = "versionHcRsp";
	return CODE_OK;
}

int Gateway::OnOtaHc(Json::Value &reqValue, Json::Value &respValue)
{
	LOGD("OTA HC");
	respValue["cmd"] = "otaHcRsp";
	if (reqValue.isMember("url") && reqValue["url"].isString() && reqValue.isMember("checksum") && reqValue["checksum"].isString())
	{
#ifndef ESP_PLATFORM
		string url = URL_PRO + reqValue["url"].asString();
		string sha = reqValue["checksum"].asString();
		LOGD("url: %s", url.c_str());
		LOGD("sha: %s", sha.c_str());

		string cmd = "rm " TMP_FOLDER "rd.tar.gz";
		LOGD("%s", cmd.c_str());
		system(cmd.c_str());

		cmd = "rm -r " TMP_FOLDER "rd";
		LOGD("%s", cmd.c_str());
		system(cmd.c_str());

		cmd = "wget -P " TMP_FOLDER " " + url;
		LOGD("%s", cmd.c_str());
		system(cmd.c_str());

		string folderDownload = TMP_FOLDER "rd.tar.gz";
		if (Util::calculateSHA256Checksum(folderDownload) != sha)
		{
			LOGW("checksum not match");
			cmd = "rm " TMP_FOLDER "rd.tar.gz";
			system(cmd.c_str());
		}
		else
		{
			cmd = "tar -xzf " TMP_FOLDER "rd.tar.gz -C " TMP_FOLDER;
			LOGD("%s", cmd.c_str());
			system(cmd.c_str());

			string fileConfigOta = TMP_FOLDER "rd/ota.sh";
			struct stat st;
			if (stat(fileConfigOta.c_str(), &st) == 0)
			{
				cmd = "chmod +x " TMP_FOLDER "rd/ota.sh";
				LOGD("%s", cmd.c_str());
				system(cmd.c_str());
				string versionCurrent = STR(VERSION);
				cmd = TMP_FOLDER "rd/ota.sh " + versionCurrent;
				LOGD("%s", cmd.c_str());
				system(cmd.c_str());
				respValue["data"]["code"] = CODE_OK;
				return CODE_EXIT;
			}
			else
			{
				LOGW("Not found ota file");
			}
		}
#else
		string url = URL_PRO + reqValue["url"].asString();
		string sha = reqValue["checksum"].asString();
		LOGD("info ota url: %s, checksum: %s", url.c_str(), sha.c_str());
		config->SetUrlOta(url);
		config->SetCheckSumOta(sha);
		respValue["data"]["code"] = CODE_OK;
		return CODE_EXIT;
#endif
	}
	else
	{
		LOGW("Data ota error %s", reqValue.toString().c_str());
	}

	respValue["data"]["code"] = CODE_ERROR;
	return CODE_ERROR;
}

int Gateway::OnOtaHcUrl(Json::Value &reqValue, Json::Value &respValue)
{
	LOGD("OTA HC URL");
	respValue["cmd"] = "otaHcUrlRsp";
	if (reqValue.isMember("url") && reqValue["url"].isString() && reqValue.isMember("checksum") && reqValue["checksum"].isString())
	{
#ifndef ESP_PLATFORM
		string url = reqValue["url"].asString();
		string sha = reqValue["checksum"].asString();
		LOGD("url: %s", url.c_str());
		LOGD("sha: %s", sha.c_str());

		string cmd = "rm " TMP_FOLDER "rd.tar.gz";
		LOGD("%s", cmd.c_str());
		system(cmd.c_str());

		cmd = "rm -r " TMP_FOLDER "rd";
		LOGD("%s", cmd.c_str());
		system(cmd.c_str());

		cmd = "wget -P " TMP_FOLDER " " + url;
		LOGD("%s", cmd.c_str());
		system(cmd.c_str());

		string folderDownload = TMP_FOLDER "rd.tar.gz";
		if (Util::calculateSHA256Checksum(folderDownload) != sha)
		{
			LOGW("checksum not match");
			cmd = "rm " TMP_FOLDER "rd.tar.gz";
			system(cmd.c_str());
		}
		else
		{
			cmd = "tar -xzf " TMP_FOLDER "rd.tar.gz -C " TMP_FOLDER;
			LOGD("%s", cmd.c_str());
			system(cmd.c_str());

			string fileConfigOta = TMP_FOLDER "rd/ota.sh";
			struct stat st;
			if (stat(fileConfigOta.c_str(), &st) == 0)
			{
				cmd = "chmod +x " TMP_FOLDER "rd/ota.sh";
				LOGD("%s", cmd.c_str());
				system(cmd.c_str());
				string versionCurrent = STR(VERSION);
				cmd = TMP_FOLDER "rd/ota.sh " + versionCurrent;
				LOGD("%s", cmd.c_str());
				system(cmd.c_str());
				respValue["data"]["code"] = CODE_OK;
				return CODE_EXIT;
			}
			else
			{
				LOGW("Not found ota file");
			}
		}
#else
		string url = reqValue["url"].asString();
		string sha = reqValue["checksum"].asString();
		LOGD("info ota url: %s, checksum: %s", url.c_str(), sha.c_str());
		config->SetUrlOta(url);
		config->SetCheckSumOta(sha);
		respValue["data"]["code"] = CODE_OK;
		return CODE_EXIT;
#endif
	}
	else
	{
		LOGW("Data ota error %s", reqValue.toString().c_str());
	}

	respValue["data"]["code"] = CODE_ERROR;
	return CODE_ERROR;
}

/*
{
	"cmd" : "hcBackupData",
	"data":
	{
		"id" :"hcid"
	}
}

{
	"cmd" : "hcBackupDataRsp",
	"data":
	{
		"code" :0
	}
}
*/
int Gateway::OnBackupData(Json::Value &reqValue, Json::Value &respValue)
{
	LOGD("OnBackupData");
	respValue["cmd"] = "hcBackupDataRsp";
	int rs = CODE_ERROR;
	string hcId;
	if (reqValue.isMember("id") && reqValue["id"].isString())
	{
		hcId = reqValue["id"].asString();
	}

	HTTPRequest *httpRequest = new HTTPRequest();
	httpRequest->setUrl(string(URL_PRO) + string(RENEW_TOKEN));
	httpRequest->setMethod("POST");

	if (gateway->getDormitory() == "" || gateway->getRefreshToken() == "")
	{
		LOGW("Gateway does not have info dormitory,refresh token");
	}
	string token = httpRequest->GetToken(gateway->getRefreshToken(), gateway->getDormitory());
	if (token != "")
	{
		httpRequest->setToken(token);
		httpRequest->setUrl(string(URL_PRO) + string(HC_BACKUP_FILE_URL));
		httpRequest->setMethod("POST");
		string resultUpload = httpRequest->UploadFile(gateway->getRefreshToken(), gateway->getDormitory(), DB_NAME);
		LOGD("%s", resultUpload.c_str());
		if (resultUpload != "")
		{
			Json::Value payloadJson;
			if (payloadJson.parse(resultUpload) && payloadJson.isObject() && payloadJson.isMember("url"))
			{
				httpRequest->setUrl(string(URL_PRO) + string(HC_CREATE_BACKUP));
				httpRequest->setMethod("POST");
				string urlUploadFile = string(URL_PRO) + payloadJson["url"].asString();
				LOGD("url %s", urlUploadFile.c_str());
				if (httpRequest->CreateBackup(gateway->getRefreshToken(), gateway->getDormitory(), gateway->getMac(), gateway->getVersion(), "", urlUploadFile, hcId))
				{
					rs = CODE_OK;
				}
				else
				{
					LOGW("CreateBackup error");
				}
			}
			else
			{
				LOGW("url does not available");
			}
		}
		else
		{
			LOGW("upload file failed");
		}
	}
	else
	{
		LOGW("Get token failed");
	}

	delete httpRequest;

	respValue["data"]["code"] = rs;

	return rs;
}

/*
{
	"cmd" : "hcRestoreData",
	"data":
	{
		"id" : "hcid",
		"dormitoryId" : "dor",
		"backupId" : "backupId",
		"backupUrl" : "backupUrl"
	}
}

{
	"cmd" : "hcRestoreDataRsp",
	"data":
	{
		"code" : 0
	}
}
*/

int Gateway::OnRestoreData(Json::Value &reqValue, Json::Value &respValue)
{
	LOGD("OnRestoreData");
	if (reqValue.isMember("backupUrl") && reqValue["backupUrl"].isString())
	{
		respValue["cmd"] = "hcRestoreDataRsp";
		string url = reqValue["backupUrl"].asString();
		HTTPRequest *httpRequest = new HTTPRequest();
		httpRequest->setUrl(string(URL_PRO) + string(RENEW_TOKEN));
		httpRequest->setMethod("POST");

		if (gateway->getDormitory() == "" || gateway->getRefreshToken() == "")
		{
			LOGW("Gateway does not have info dormitory,refresh token");
		}

		string token = httpRequest->GetToken(gateway->getRefreshToken(), gateway->getDormitory());
		if (token != "")
		{
			httpRequest->setToken(token);

			httpRequest->setUrl(url);
			httpRequest->setMethod("POST");
			string dataRestore = httpRequest->DownloadFile(gateway->getDormitory());
			if (dataRestore != "")
			{
#ifdef __ANDROID__
				system("su");
#endif
				LOGD("dataRestore: %s", dataRestore.c_str());
#ifndef ESP_PLATFORM
				string cmd = "rm " DB_NAME "1";
				LOGD("cmd : %s", cmd.c_str());
				system(cmd.c_str());
				std::ofstream outFile(DB_NAME "1");
				if (!outFile)
				{
					respValue["data"]["code"] = CODE_ERROR;
				}

				outFile << dataRestore;
				outFile.close();
				// Doi ten file db
				cmd = "mv " DB_NAME " " TMP_FOLDER "temp.sqlite";
				LOGD("cmd : %s", cmd.c_str());
				system(cmd.c_str());
				cmd = "mv " DB_NAME "1 " DB_NAME;
				LOGD("cmd : %s", cmd.c_str());
				system(cmd.c_str());
				cmd = "mv " TMP_FOLDER "temp.sqlite " DB_NAME "1";
				LOGD("cmd : %s", cmd.c_str());
				system(cmd.c_str());

				respValue["data"]["code"] = CODE_OK;
#else
				string newDb = DB_NAME "1";
				string oldDb = DB_NAME;
				string temp = "/spiffs/temp.sqlite";
				LOGD("newDb : %s", newDb.c_str());
				LOGD("oldDb : %s", oldDb.c_str());
				LOGD("tempDb : %s", temp.c_str());

				if (database)
					delete database;

				if (remove(newDb.c_str()) != 0)
				{
					LOGE("Failed to delete file");
					respValue["data"]["code"] = CODE_ERROR;
				}

				std::ofstream outFile(DB_NAME "1");
				if (!outFile)
				{
					respValue["data"]["code"] = CODE_ERROR;
				}
				outFile << dataRestore;
				outFile.close();

				if (rename(newDb.c_str(), temp.c_str()) != 0)
				{
					LOGE("Rename file failed");
					respValue["data"]["code"] = CODE_ERROR;
					return CODE_EXIT;
				}
				if (rename(oldDb.c_str(), newDb.c_str()) != 0)
				{
					LOGE("Rename file failed");
					respValue["data"]["code"] = CODE_ERROR;
					return CODE_EXIT;
				}
				if (rename(temp.c_str(), oldDb.c_str()) != 0)
				{
					respValue["data"]["code"] = CODE_ERROR;
					return CODE_EXIT;
					LOGE("Rename file failed");
				}
				respValue["data"]["code"] = CODE_OK;
#endif
				return CODE_EXIT;
			}
			else
				LOGW("Download error");
		}
		else
			LOGW("get token failed");
	}
	else
		LOGW("Data restore error %s", reqValue.toString().c_str());

	respValue["data"]["code"] = CODE_ERROR;
	return CODE_EXIT;
}

/*
{
  "cmd": "setPasswordMqtt",
  "rqi": "abc-xyz-mnl",
  "data": {
	"password": "ABC123456"
  }
}
*/

int Gateway::OnSetPasswordMqtt(Json::Value &reqValue, Json::Value &respValue)
{
	LOGD("Set password mqtt");
	respValue["cmd"] = "setPasswordMqttRsp";
	if (reqValue.isMember("password") && reqValue["password"].isString())
	{
		string password = reqValue["password"].asString();
		string user = "";

#ifdef ESP_PLATFORM
		user = "minihub-" + mac;
#else
		user = "hc-" + mac;
#endif

#ifdef __ANDROID__
		system("su");
		string cmd = "mount -o rw,remount /system";
		system(cmd.c_str());
#endif

		if (config->SetHost("mqtt.rangdong.com.vn"))
		{
			if (config->SetPort(8883))
			{
				if (config->SetClientId(user))
				{
					if (config->SetUsername(user))
					{
						if (config->SetPassword(password))
						{
							respValue["data"]["code"] = CODE_OK;
							return CODE_EXIT;
						}
						else
							LOGW("set password error");
					}
					else
						LOGW("set username error");
				}
				else
					LOGW("set client error");
			}
			else
				LOGW("set port error");
		}
		else
			LOGW("set host error");
	}
	else
		LOGW("format error: %s", reqValue.toString().c_str());
	respValue["data"]["code"] = CODE_ERROR;
	return CODE_ERROR;
}

#ifdef __ANDROID__
int Gateway::OnGetNotify(Json::Value &reqValue, Json::Value &respValue)
{
	LOGD("OnGetNotify");
	if (reqValue.isMember("groupType") && reqValue["groupType"].isString() &&
		reqValue.isMember("startIndex") && reqValue["startIndex"].isInt() &&
		reqValue.isMember("endIndex") && reqValue["endIndex"].isInt())
	{
		string groupType = reqValue["groupType"].asString();
		int startIndex = reqValue["startIndex"].asInt();
		int endIndex = reqValue["endIndex"].asInt();
		int countIndex = 0;
		for (auto temp : notiList)
		{
			string tempType = temp.second->GetType();
			if (tempType == groupType)
			{
				if (countIndex >= startIndex)
				{
					Json::Value payloadJson;
					payloadJson.parse(temp.second->GetContent());
					payloadJson["isRead"] = temp.second->GetIsRead();
					respValue["data"].append(payloadJson);
				}
				countIndex++;
				if (countIndex > endIndex)
				{
					break;
				}
			}
		}
	}
	respValue["cmd"] = "getNotifyRsp";
	return CODE_OK;
}

int Gateway::OnUpdateReadNotify(Json::Value &reqValue, Json::Value &respValue)
{
	LOGD("OnUpdateReadNotify");
	if (reqValue.isMember("id") && reqValue["id"].isString())
	{
		string id = reqValue["id"].asString();
		Noti *noti = getNotifromId(id);
		if (noti)
		{
			noti->UpdateNoti(true);
			respValue["data"]["code"] = CODE_OK;
		}
		respValue["cmd"] = "readNotifyRsp";
	}
	return CODE_OK;
}

int Gateway::OnDelNotify(Json::Value &reqValue, Json::Value &respValue)
{
	LOGD("OnDelReadNotify");
	if (reqValue.isMember("listNotify") && reqValue["listNotify"].isArray())
	{
		Json::Value listNotify = reqValue["listNotify"];
		for (auto &noti : listNotify)
		{
			if (noti.isObject() && noti.isMember("id") && noti["id"].isString())
			{
				string id = noti["id"].asString();
				Noti *noti = getNotifromId(id);
				if (noti)
				{
					DelNoti(noti);
				}
				else
				{
					LOGW("Noti %s not found", id.c_str());
				}
			}
		}
	}
	else
	{
		LOGW("Data error %s", reqValue.toString().c_str());
	}
	respValue["data"]["id"] = CODE_OK;
	respValue["cmd"] = "deleteNotifyRsp";
	return CODE_OK;
}

int Gateway::OnStartAppTest(Json::Value &reqValue, Json::Value &respValue)
{
	LOGD("OnStartAppTest");
	system("am start -n vn.com.rd.testhardwareapp/vn.com.rd.testhardwareapp.MainActivity");
	respValue["cmd"] = "startAppTestRsp";
	respValue["data"]["code"] = CODE_OK;
	return CODE_OK;
}

int Gateway::OnStopAppTest(Json::Value &reqValue, Json::Value &respValue)
{
	LOGD("OnStopAppTest");
	system("am force-stop vn.com.rd.testhardwareapp");
	respValue["cmd"] = "stopAppTestRsp";
	respValue["data"]["code"] = CODE_OK;
	return CODE_OK;
}
#endif
