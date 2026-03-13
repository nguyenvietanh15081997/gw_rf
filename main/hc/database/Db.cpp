#include "Db.h"
#include "Log.h"
#include "Util.h"
#include <sys/stat.h>

#ifdef ESP_PLATFORM
// #define CONFIG_ENABLE_LITTLEFS

#ifdef CONFIG_ENABLE_LITTLEFS
#include "esp_littlefs.h"
#else
#include "esp_spiffs.h"
#endif
#endif


#define STRINGIZE_(x) #x
#define STRINGIZE(x) STRINGIZE_(x)

Db *database = NULL;

Db::Db()
{
	LOGI("Init db");
}

Db::~Db()
{
	if (db)
		sqlite3_close_v2(db);
}

void Db::init(void)
{
#ifdef ESP_PLATFORM
#ifdef CONFIG_ENABLE_LITTLEFS
	LOGI("Initializing LITTLEFS");
	esp_vfs_littlefs_conf_t conf = {
#else
	LOGI("Initializing SPIFFS");
	esp_vfs_spiffs_conf_t conf = {
#endif
		.base_path = "/spiffs",
		.partition_label = "storage",
#ifndef CONFIG_ENABLE_LITTLEFS
		.max_files = 5,
#endif
		.format_if_mount_failed = true,
#ifdef CONFIG_ENABLE_LITTLEFS
		.dont_mount = false,
#endif
	};

	// Use settings defined above to initialize and mount LITTLEFS filesystem.
	// Note: esp_vfs_littlefs_register is an all-in-one convenience function.
#ifdef CONFIG_ENABLE_LITTLEFS
	esp_err_t ret = esp_vfs_littlefs_register(&conf);
#else
	esp_err_t ret = esp_vfs_spiffs_register(&conf);
#endif

	if (ret != ESP_OK)
	{
		if (ret == ESP_FAIL)
		{
			LOGE("Failed to mount or format filesystem");
		}
		else if (ret == ESP_ERR_NOT_FOUND)
		{
			LOGE("Failed to find LITTLEFS partition");
		}
		else
		{
			LOGE("Failed to initialize LITTLEFS (%s)", esp_err_to_name(ret));
		}
		return;
	}

#ifndef CONFIG_ENABLE_LITTLEFS
	// LOGI("Performing SPIFFS_check().");
	// ret = esp_spiffs_check(conf.partition_label);
	// if (ret != ESP_OK)
	// {
	// 	LOGE("SPIFFS_check() failed (%s)", esp_err_to_name(ret));
	// 	// return ret;
	// }
	// else
	// {
	// 	LOGI("SPIFFS_check() successful");
	// }
#endif

	size_t total = 0, used = 0;
#ifdef CONFIG_ENABLE_LITTLEFS
	ret = esp_littlefs_info(conf.partition_label, &total, &used);
#else
	ret = esp_spiffs_info(conf.partition_label, &total, &used);
#endif
	if (ret != ESP_OK)
	{
		LOGE("Failed to get fs partition information (%s)", esp_err_to_name(ret));
	}
	else
	{
		LOGI("Partition size: total: %d, used: %d", total, used);
	}

	sqlite3_initialize();

// // All done, unmount partition and disable LITTLEFS
// esp_vfs_littlefs_unregister(conf.partition_label);
// LOGI("LITTLEFS unmounted");
#endif

	if (!IsHaveDb(DB_NAME))
	{
		sqlite3_open_v2(DB_NAME, &db, SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE | SQLITE_OPEN_MAIN_JOURNAL, 0);
		createTableIfNotExists();
	}
	else
	{
		sqlite3_open_v2(DB_NAME, &db, SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE | SQLITE_OPEN_MAIN_JOURNAL, 0);
	}
}

bool Db::IsHaveDb(const char * dbName)
{
	struct stat st;
	return !stat(dbName, &st);
}

int Db::createTableIfNotExists()
{
	string sql = "CREATE TABLE IF NOT EXISTS Device (mac VARCHAR, device_id VARCHAR NOT NULL, name VARCHAR, addr INTEGER, type INTEGER, firmware_version INTEGER, hardware_version INTEGER, active_time INTEGER, update_time INTEGER, data TEXT, is_favorite BOOLEAN, PRIMARY KEY (device_id)) WITHOUT ROWID;"
				 "CREATE TABLE IF NOT EXISTS DeviceAttribute (device_id VARCHAR NOT NULL, attribute TEXT, value DOUBLE, PRIMARY KEY (device_id, attribute)) WITHOUT ROWID;"
				 "CREATE TABLE IF NOT EXISTS DeviceBleChild (device_id VARCHAR NOT NULL, parent_id VARCHAR NOT NULL, data TEXT, PRIMARY KEY (device_id, parent_id)) WITHOUT ROWID;"
				 "CREATE TABLE IF NOT EXISTS DeviceInGroup (group_id VARCHAR NOT NULL, device_id VARCHAR NOT NULL, element INTEGER, create_at INTEGER, data TEXT, PRIMARY KEY (group_id, device_id, element)) WITHOUT ROWID;"
				 "CREATE TABLE IF NOT EXISTS DeviceInRoom (room_id VARCHAR NOT NULL, device_id VARCHAR NOT NULL, create_at INTEGER, data TEXT, PRIMARY KEY (room_id, device_id)) WITHOUT ROWID;"
				 "CREATE TABLE IF NOT EXISTS DeviceInSceneBle (scene_ble_id VARCHAR NOT NULL, device_id VARCHAR NOT NULL, create_at INTEGER, data TEXT, PRIMARY KEY (scene_ble_id, device_id)) WITHOUT ROWID;"
				 "CREATE TABLE IF NOT EXISTS Gateway (mac VARCHAR NOT NULL ,gateway_id VARCHAR, name VARCHAR, version VARCHAR, ble_netkey VARCHAR, ble_appkey VARCHAR, ble_devicekey VARCHAR, ble_addr INTEGER, ble_iv_index INTEGER, dormitory TEXT, refresh_token TEXT, zigbee_netkey VARCHAR, create_at INTEGER, data TEXT, PRIMARY KEY (mac)) WITHOUT ROWID;"
				 "CREATE TABLE IF NOT EXISTS [Group] (group_id VARCHAR NOT NULL, group_addr INTEGER, name VARCHAR, room_id TEXT, create_at INTEGER, data TEXT, PRIMARY KEY (group_id)) WITHOUT ROWID;"
				 "CREATE TABLE IF NOT EXISTS Room (room_id VARCHAR NOT NULL, room_addr INTEGER, name VARCHAR, create_at INTEGER, data TEXT, PRIMARY KEY (room_id)) WITHOUT ROWID;"
				 "CREATE TABLE IF NOT EXISTS Rule (rule_id VARCHAR NOT NULL, data TEXT NOT NULL, type INTEGER, enable BOOLEAN, rule_addr INTEGER, create_at INTEGER, is_favorite BOOLEAN, is_first_run BOOLEAN, PRIMARY KEY (rule_id)) WITHOUT ROWID;"
				 "CREATE TABLE IF NOT EXISTS SceneBle (scene_ble_id VARCHAR NOT NULL, scene_ble_addr INTEGER, name VARCHAR, room_id TEXT, is_favorite BOOLEAN, create_at INTEGER, data TEXT, PRIMARY KEY (scene_ble_id)) WITHOUT ROWID;"
				 "CREATE TABLE IF NOT EXISTS Noti (id TEXT NOT NULL, type TEXT, is_read BOOLEAN, content TEXT, update_time INTEGER, create_time INTEGER, PRIMARY KEY (id)) WITHOUT ROWID;";
	return Sqlite_Exec(sql);
}

static int sqlite_callback(void *NotUsed, int argc, char **argv, char **azColName)
{
	int i;
	for (i = 0; i < argc; i++)
	{
		LOGD("%s = %s\n", azColName[i], argv[i] ? argv[i] : "NULL");
	}
	LOGD("\n");
	return CODE_OK;
}

int Db::Sqlite_BenginTransaction()
{
	int rc = SQLITE_ERROR;
	char *err_msg = 0;
	mtx.lock();
	rc = sqlite3_exec(db, "BEGIN TRANSACTION", NULL, NULL, &err_msg);
	if (rc != SQLITE_OK)
	{
		LOGE("Error executing sql statement :%s", err_msg);
		sqlite3_free(err_msg);
	}
	mtx.unlock();
	return rc;
}

int Db::Sqlite_EndTransaction()
{
	int rc = SQLITE_ERROR;
	char *err_msg = 0;
	mtx.lock();
	rc = sqlite3_exec(db, "COMMIT", NULL, NULL, &err_msg);
	if (rc != SQLITE_OK)
	{
		LOGE("Error executing sql statement :%s", err_msg);
		sqlite3_free(err_msg);
	}
	mtx.unlock();
	return rc;
}

int Db::Sqlite_Exec(string &sql)
{
	LOGD("Sqlite_Exec sql: %s", sql.c_str());
	int rc = SQLITE_ERROR;
	char *err_msg = 0;
	mtx.lock();
	rc = sqlite3_exec(db, sql.c_str(), sqlite_callback, NULL, &err_msg);
	if (rc != SQLITE_OK)
	{
		LOGE("Error executing sql statement :%s", err_msg);
		sqlite3_free(err_msg);
	}
	mtx.unlock();
	return rc;
}

int Db::ReadAll(string table, void *listPtr, int (*Parse)(sqlite3_stmt *, void *))
{
	int rc = SQLITE_ERROR;
	sqlite3_stmt *stmt;
	string sql = "SELECT * FROM " + table + ";";

	if (!Parse)
	{
		LOGW("Parse func NULL");
		return CODE_ERROR;
	}

	LOGD("ReadAll table %s", table.c_str());
	mtx.lock();
	rc = sqlite3_prepare_v2(db, sql.c_str(), sql.length(), &stmt, NULL);
	if (rc == SQLITE_OK)
	{
		LOGD("sqlite3_prepare_v2 successfully");
		Parse(stmt, listPtr);
		sqlite3_finalize(stmt);
	}
	else
	{
		LOGW("SQL error: %d - %s", rc, sqlite3_errmsg(db));
	}
	mtx.unlock();
	SLEEP_MS(1);
	return rc;
}
