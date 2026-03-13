#pragma once

#include <cstdint>
#include <cstring>
#include <cstdlib>
#include <cstdio>
#include "Uart.h"
#include "freertos/semphr.h"
#include <string>

using namespace std;

#define RF_TX_GPIO GPIO_NUM_48
#define RF_RX_GPIO GPIO_NUM_45
#define RF_UART_NUM UART_NUM_2
#define RF_UART_BAUDRATE 115200

#define RF_BUFF_LEN 2048
#define NUM_SEN_MAX 50
#define TIME_SCANNING_LIMIT 60
#define TEMPER_SENSOR "Temperature_Sensor"
#define SMOKE_SENSOR "Smoke_Sensor"
#define SIREN "Siren"
#define FIREALARM_BUTTON "FireAlarmButton"

typedef enum{
    SKIP_ALARM_SOS      =0x00,
    SOS_ALARM           =0x01,
    RF_TEST_RING        =0x02,
    RF_SMOKE_ALARM      =0x03,
    RF_TAMPER_ALARM     =0x0D,
    RF_LOW_BATTERY      =0x0C,
    RF_HEAT_ALARM       =0x0B,
    RF_SMOKE_RESTORE    =0x10,
    RF_TAMPER_RESTORE   =0x11,
    RF_LOW_BAT_RESTORE  =0x12,
    SYS_LOW_POWER_DC        =0x0E,
    SYS_LOSS_DC_POWER       =0x0A,
    SYS_LOSS_AC_POWER       =0x09,
    SYS_LOSS_SD_CARD        =0x08,
    SYS_SEND_TEST_NET_RF    =0x0F,

    BUTTON_ALARM_PRESS = 0x13,
    BUTTON_HUSH_PRESS   = 0x14,
    SIREN_BAT_BACKUP    = 0x15,

    BUTTON_LOCATE_DEVICE,
    BUTTON_SILENCE_DEVICE,

    OTA_SUCCESS = 0x20,
    OTA_FAIL,
    // LOW_PIN_ACQUY       =0x10,   
    // POWER_AC_FAIL       =0x11,
} alarm_sys_t;

// Enums
enum
{
	TEMPER_TYPE = 18,
	SMOKE_TYPE = 2,
	SIREN_TYPE = 21,
	FIREALARMBUTTON_TYPE = 20,
};

typedef enum
{
	STATUS_ON_CHECK = 0,
	ALARM_CHECK,
	BAT_LOWER_CHECK,
	FAULT_CHECK,
	TAMPER_CHECK
} cod_check_t;

// Packed structs
typedef struct __attribute__((packed))
{
	uint16_t header;
	uint8_t version;
	uint8_t cmd;
	uint16_t len;
	uint8_t payload[];
} rf_uart_rx_data_t;

typedef struct __attribute__((packed))
{
	uint8_t len;
	uint8_t *data;
} rf_gate_send;

typedef struct __attribute__((packed))
{
	uint8_t id;
	uint8_t type;
	uint16_t len;
	uint8_t cmd;
	uint8_t list_type;
	uint8_t data[];
} rf_dp_cmd_t;

typedef struct __attribute__((packed))
{
	uint8_t dpid;
	uint8_t type;
	uint16_t len;
	uint8_t data[];
} rf_dp_alarm_cmd_t;

typedef struct __attribute__((packed)) // base- attr 0x02
{
	uint8_t len;
	uint8_t id;									// 3:
	uint8_t type;								// 4:
	uint8_t zone_properties;		// 5:
	uint8_t enable_association; // 6: 0x00 on; 0x01 closed; 0xFF does not have this function
	uint8_t status;							// 7: 0x00 normal; 0x01 alarm; 0x02 test alarm; 0x03 Test alarm recovery; 0xFF does not have this function
	uint8_t bat_noti;						// 8: 0x00 Low battery alarm recovery; 0x01 Low battery alarm; 0xFF does not have this function
	uint8_t tamper_status;			// 9:
	uint8_t fault_status;				// 10:
	uint8_t bat_level;					// 11:
	uint16_t smoke;							// 12~13:
	uint8_t tem;								// 14: tem
	uint8_t intensity;					// 15: ssid
	uint8_t status_on;					// 16: 0x00 offline status; 0x01 online status
	uint8_t soft_ver;						// 17:
	uint8_t len_name;						// 18:
	uint8_t name[];							// 19~n:
} dev_attr_base_t;

typedef struct __attribute__((packed)) // 0x01
{
	uint8_t total_dev; // 3: total device
} dev_attr_1_t;

typedef struct __attribute__((packed)) // 0x02
{
	uint8_t total_dev;		 // 3: total number dev
	uint8_t payload[2047]; // size = total_dev * sizeof(dev_attr_1_t)
} dev_attr_2_t;

typedef struct __attribute__((packed)) // 0x03
{
	uint8_t id;									// 3:
	uint8_t type;								// 4:
	uint8_t zone_properties;		// 5:
	uint8_t enable_association; // 6: 0x00 on; 0x01 closed; 0xFF does not have this function
	uint8_t status;							// 7: 0x00 normal; 0x01 alarm; 0x02 test alarm; 0x03 Test alarm recovery; 0xFF does not have this function
	uint8_t bat_noti;						// 8: 0x00 Low battery alarm recovery; 0x01 Low battery alarm; 0xFF does not have this function
	uint8_t tamper_status;			// 9:
	uint8_t fault_status;				// 10:
	uint8_t bat_level;					// 11:
	uint16_t smoke;							// 12~13:
	uint8_t tem;								// 14: tem
	uint8_t intensity;					// 15: ssid
	uint8_t status_on;					// 16: 0x00 offline status; 0x01 online status
	uint8_t soft_ver;						// 17:
	uint8_t len_name;						// 18:
	uint8_t name[];							// 19~n:
} dev_attr_3_t;

typedef struct __attribute__((packed)) // 0x04
{
	uint8_t id;									// 3:
	uint8_t type;								// 4:
	uint8_t zone_properties;		// 5:
	uint8_t enable_association; // 6: 0x00 on; 0x01 closed; 0xFF does not have this function
	uint8_t status;							// 7: 0x00 normal; 0x01 alarm; 0x02 test alarm; 0x03 Test alarm recovery; 0xFF does not have this function
	uint8_t bat_noti;						// 8: 0x00 Low battery alarm recovery; 0x01 Low battery alarm; 0xFF does not have this function
	uint8_t tamper_status;			// 9:
	uint8_t fault_status;				// 10:
	uint8_t bat_level;					// 11:
	uint16_t smoke;							// 12~13:
	uint8_t tem;								// 14: tem
	uint8_t intensity;					// 15: ssid
	uint8_t status_on;					// 16: 0x00 offline status; 0x01 online status
	uint8_t soft_ver;						// 17:
	uint8_t len_name;						// 18:
	uint8_t name[];							// 19~n:
} dev_attr_4_t;

typedef struct __attribute__((packed)) // 0x05
{
	uint8_t id; // 3:
} dev_attr_5_t;

typedef struct __attribute__((packed)) // 0x06
{
	uint8_t len_dp;
	uint8_t id;									// 3:
	uint8_t type;								// 4:
	uint8_t zone_properties;		// 5:
	uint8_t enable_association; // 6: 0x00 on; 0x01 closed; 0xFF does not have this function
	uint8_t status;							// 7: 0x00 normal; 0x01 alarm; 0x02 test alarm; 0x03 Test alarm recovery; 0xFF does not have this function
	uint8_t bat_noti;						// 8: 0x00 Low battery alarm recovery; 0x01 Low battery alarm; 0xFF does not have this function
	uint8_t tamper_status;			// 9:
	uint8_t fault_status;				// 10:
	uint8_t bat_level;					// 11:
	uint16_t smoke;							// 12~13:
	uint8_t tem;								// 14: tem
	uint8_t intensity;					// 15: ssid
	uint8_t status_on;					// 16: 0x00 offline status; 0x01 online status
	uint8_t soft_ver;						// 17:
	uint8_t len_name;						// 18:
	uint8_t name[];							// 19~n:
} dev_attr_6_t;

// typedef struct __attribute__((packed)) // 0x07
// {
// 	uint8_t id;			 // 3:
// 	uint8_t setting; // 4:set -instruction ---0x01 location feature; 0x02 Check sound;0x03 Check network; 0x04 Remote self-test; 0x05 remote muted
// } dev_attr_7_t;

typedef struct __attribute__((packed))
{
	uint8_t id;
	uint8_t mode;
	uint8_t number_on;
	uint8_t number_off;
	uint8_t number_remoted;
} dev_attr_7_t;

typedef struct
{
	uint8_t dev_total;
	uint8_t dev_fault;
	uint8_t check_rsp;
} dev_data_t;

typedef struct
{
	alarm_sys_t opcode;
	char *event_alarm;
} alarm_t;

typedef struct
{
	alarm_sys_t op_code;
	int id;
	char *name;
} rf_alarm_notify_t;

typedef struct
{
	char *data;
	int len;
} rf_rx_t;

typedef struct __attribute__((packed))
{
	uint16_t header;
	uint8_t version;
	uint8_t cmd;
	uint16_t len;
	uint8_t payload[];
	// uint8_t checksum;
} rf_uart_tx_data_t;

typedef struct __attribute__((packed))
{
	uint8_t id;
	uint8_t type;
	uint16_t len;
	uint8_t data[];
} rf_alarm_cmd_t;

enum
{
	PAIRING_EZ_MODE = 0x00,
	PAIRING_AP_MODE = 0x01,
	NOT_CONNECTED_ROUTER = 0x02,   //The Wi-Fi network is set up, but the device is not connected to the router.
	CONNECTED_ROUTER = 0x03,       //The device is connected to the router, but the router is not connected to the Internet.
	CONNECTED_CLOUD = 0x04,        //The device is connected to the cloud.
	LOW_POWER_MODE = 0x05,         //The device is in low power mode.
	EZ_AND_AP_COEXIST = 0x06,        //EZ mode and AP mode coexist. (For Wi-Fi and Bluetooth LE combo module: Bluetooth is also in pairing mode.)
};

// The LED activity in the module self-processing mode.
//  Status 1: blinking every 250 ms.
//  Status 2: blinking every 1,500 ms.
//  Status 3 or 6: steady off.
//  Status 4 or 5: steady on.

// RF Class
class RfProtocol : public Uart
{
public:
	QueueHandle_t rfRxQueueHandle;
	QueueHandle_t rfAlarmQueueHandle;
	// Singleton
	static RfProtocol *GetInstance();
	static RfProtocol *Rf;
	// Initialization
	void Init();

	// Device scanning
	void StartScanDev();
	void StopScanDev();

	// Device control
	void DelDev(uint8_t id);
	void RequestSumDev();
	void RequestSumDevFault();
	void RequestAllDevice();
	void RenameDev(uint8_t id, uint8_t type, uint8_t bat, const char *name);
	void TestSound(uint8_t id);
	void TestSoundAll();
	void TestNetwork();

	// Device location and control
	void LocationAlarm();
	void SilenceAlarm();

	// Siren control
	void SetVolumeSiren(uint8_t id, uint8_t vol);
	void EnableSoundSiren(uint8_t id, uint8_t status);
	uint8_t GetVolSiren(uint8_t id);
	int GetStatusSiren(uint8_t id);

	void SendReportNetStatus(uint8_t status);
	void SendRspResetWifi();
	void SendRspPairing();
	void HandleDpCmd(uint8_t *data, uint16_t len);
	
	std::string HexToUnicode(const uint8_t *data, uint8_t len);

	void RspWifiConnect();
	void RspSysTime();
private:

	uint8_t tx_buff[RF_BUFF_LEN];
	uint8_t rx_buff[RF_BUFF_LEN];
	uint16_t rx_buff_count = 0;

	
	// std::mutex mtxWaitSendUart;	/**< Mutex để đồng bộ khi gửi dữ liệu qua UART. */
	SemaphoreHandle_t mtxWaitSendUart;

	RfProtocol(uart_port_t num, int txPin, int rxPin, int baudrate);
	~RfProtocol();

	int OnMessage(unsigned char *data, int len);
	void SendMessage(uint8_t cmd, uint8_t *payload, uint16_t len);

	

	// Private helper functions
	
	uint8_t CharToHex(uint8_t *data);
	uint8_t HexAsyn(uint8_t *data);
	void UartSend(uint8_t *payload, uint16_t len);
	
	void SendHeartbeats();
	void SendQueryProduct();
	void SendQueryWorking();
	
	void ProcessCharacter(uint8_t c);
	void HandleDataAttr1(uint8_t *data, uint8_t list_type);
	int HandleDataAttrBase(dev_attr_base_t *dev_attr_base);
	void HandleDataAttr2(uint8_t *data, int len);
	void HandleDataAttr3(uint8_t *data);
	void HandleDataAttr4(uint8_t *data);
	void HandleDataAttr5(uint8_t *data);
	int HandleDataAttr6Sub(uint8_t *data);
	void HandleDataAttr6(uint8_t *data, int length_cmd);
	void HandleDataAttr7(uint8_t *data);
	void HandleDataAlarm(uint8_t *data, int len);
	
};