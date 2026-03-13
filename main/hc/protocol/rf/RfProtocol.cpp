#include <cstring>
#include <cstdio>
#include <cstdint>
#include <cstdlib>
#include <unistd.h>
#include <sys/time.h>
#include <pthread.h>
#include <byteswap.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "driver/gpio.h"
#include "esp_log.h"
#include "RfProtocol.h"
#include "Uart.h"
#include "UserTask.h"

using namespace std;

#define TAG "RF"


RfProtocol* RfProtocol::Rf = nullptr;
// External variables (from other modules)
extern char mac_str[];

// Forward declarations for static variables

static uint8_t number_dev_status[2] = {3, 2};
static bool need_update_device_list = false;
static bool check_self_kickout = true;
static bool check_rsp_topic_listdev = false;
static bool check_test_network = false;
static uint8_t scanning_device = 0;
static TickType_t time_counting_scanning = 0;
static dev_data_t dev_data = {0};

#define RF_TX_GPIO GPIO_NUM_21
#define RF_RX_GPIO GPIO_NUM_20
#define RF_UART_NUM UART_NUM_1
#define RF_UART_BAUDRATE 115200

static alarm_t alarm_list[] = {
	{RF_SMOKE_ALARM, "Smoke Triggered"},
	{RF_TAMPER_ALARM, "Tamper Event"},
	{RF_SMOKE_RESTORE, "Alarm Restored"},
	{RF_TAMPER_RESTORE, "Tamper Recovery"},
	{RF_TEST_RING, "Test Event"},
	{RF_LOW_BATTERY, "Low Battery"},
	{RF_LOW_BAT_RESTORE, "Low Battery Restored"},
	{RF_HEAT_ALARM, "Heat Triggered"},
	{BUTTON_ALARM_PRESS, "Button has been pressed"},
	{BUTTON_HUSH_PRESS, "Alarm has been canceled"},
	{SIREN_BAT_BACKUP, "Siren is running on battery backup"},
	{BUTTON_LOCATE_DEVICE, "Locate Device"},
	{BUTTON_SILENCE_DEVICE, "Silence Device"}
};

RfProtocol *RfProtocol::GetInstance()
{
	if (Rf == nullptr)
	{
		Rf = new RfProtocol(RF_UART_NUM, RF_TX_GPIO, RF_RX_GPIO, RF_UART_BAUDRATE);
	}
	return Rf;
}

RfProtocol::RfProtocol(uart_port_t num, int txPin, int rxPin, int baudrate) : Uart(num, txPin, rxPin, baudrate)
{

}

string RfProtocol::HexToUnicode(const uint8_t *data, uint8_t len)
{
    if (data == nullptr || len < 2)
        return "";

    std::string text;
    text.reserve(len / 2);

    for (uint8_t i = 0; i < len / 2; i++)
    {
        text.push_back(static_cast<char>(data[2 * i + 1]));
    }

    return text;
}

uint8_t RfProtocol::CharToHex(uint8_t *data)
{
	if (*data > 0x2F && *data < 0x3A)
		return (*data - 48);
	else if (*data > 0x40 && *data < 0x47)
		return (*data - 55);
	return 0x00;
}

uint8_t RfProtocol::HexAsyn(uint8_t *data)
{
	uint8_t first_byte = CharToHex(data + 1);
	uint8_t last_byte = CharToHex(data + 3);
	uint8_t result = first_byte * 16 + last_byte;
	return result;
}

void RfProtocol::SendMessage(uint8_t cmd, uint8_t *payload, uint16_t len)
{
	// mtxWaitSendUart.lock();
	xSemaphoreTake(mtxWaitSendUart, portMAX_DELAY);
	rf_uart_tx_data_t *rf_uart_tx_data = (rf_uart_tx_data_t *)(tx_buff);
	rf_uart_tx_data->header = 0xaa55;
	rf_uart_tx_data->version = 0x00;
	rf_uart_tx_data->cmd = cmd;
	rf_uart_tx_data->len = __bswap16(len);
	if (payload != nullptr)
	{
		memcpy(rf_uart_tx_data->payload, payload, len);
	}
	rf_uart_tx_data->payload[len] = 0;
	for (size_t i = 0; i < len + 6; i++)
	{
		rf_uart_tx_data->payload[len] += tx_buff[i];
	}
	Write(tx_buff, len + 7);
	// mtxWaitSendUart.unlock();
	xSemaphoreGive(mtxWaitSendUart);
}

// Message sending functions
void RfProtocol::SendHeartbeats()
{
	SendMessage(0x00, nullptr, 0x0000);
}

void RfProtocol::SendQueryProduct()
{
	SendMessage(0x01, nullptr, 0x0000);
}

void RfProtocol::SendQueryWorking()
{
	SendMessage(0x02, nullptr, 0x0000);
}

void RfProtocol::SendReportNetStatus(uint8_t status)
{
	SendMessage(0x03, &status, 0x0001);
}

void RfProtocol::RspWifiConnect()
{
	SendMessage(0x05, nullptr, 0x0000);
}

void RfProtocol::RspSysTime()
{
	uint8_t payload[7];
	payload[0] = 0x01;          // 0x00: fail, 0x01: success
	payload[1] = 0x1a;      // year
	payload[2] = 0x03;      // month
	payload[3] = 0x0A;      // day
	payload[4] = 0x0C;      // hour
	payload[5] = 0x1E;      // minute
	payload[6] = 0x2A;      // second
	SendMessage(0x0c, payload, 0x0007);
}

void RfProtocol::SendRspPairing()
{
	SendMessage(0x05, nullptr, 0x0000);
}

void RfProtocol::SendRspResetWifi()
{
	SendMessage(0x04, nullptr, 0x0000);
}

// Device control
void RfProtocol::StartScanDev()
{
	uint8_t payload[6] = {0x26, 0x00, 0x00, 0x02, 0x06, 0xFF};
	SendMessage(0x06, payload, 0x0006);
	time_counting_scanning = xTaskGetTickCount();
}

void RfProtocol::StopScanDev()
{
	uint8_t payload[6] = {0x26, 0x00, 0x00, 0x02, 0x06, 0x00};
	SendMessage(0x06, payload, 0x0006);
}

void RfProtocol::DelDev(uint8_t id)
{
	uint8_t payload[7] = {0x26, 0x00, 0x00, 0x03, 0x05, 0x07, id};
	SendMessage(0x06, payload, 0x0007);
}

void RfProtocol::RequestSumDev()
{
	uint8_t payload[6] = {0x26, 0x00, 0x00, 0x02, 0x01, 0x07};
	SendMessage(0x06, payload, 0x0006);
}

void RfProtocol::RequestSumDevFault()
{
	dev_data.check_rsp = 0;
	uint8_t payload[6] = {0x26, 0x00, 0x00, 0x02, 0x01, 0x08};
	SendMessage(0x06, payload, 0x0006);
}

void RfProtocol::RequestAllDevice()
{
	uint8_t payload[6] = {0x26, 0x00, 0x00, 0x02, 0x02, 0x07};
	SendMessage(0x06, payload, 0x0006);
}

void RfProtocol::SetVolumeSiren(uint8_t id, uint8_t vol)
{
	uint8_t payload[9] = {0x26, 0x00, 0x00, 0x05, 0x07, 0x07, 0x00, 0x08, 0x00};
	payload[6] = id;
	payload[8] = vol;
	SendMessage(0x06, payload, 0x0009);
}

void RfProtocol::EnableSoundSiren(uint8_t id, uint8_t status)
{
	uint8_t payload[9] = {0x26, 0x00, 0x00, 0x05, 0x07, 0x07, 0x00, 0x07, 0x00};
	payload[6] = id;
	payload[8] = status;
	SendMessage(0x06, payload, 0x0009);
}

void RfProtocol::RenameDev(uint8_t id, uint8_t type, uint8_t bat, const char *name)
{
	uint8_t len = strlen(name);
	uint8_t *data = new uint8_t[2 * len];
	for (int i = 0; i < 2 * len; i++)
	{
		if (i % 2 == 0)
		{
			data[i] = 0x00;
		}
		else
		{
			data[i] = *(name + (i - 1) / 2);
		}
	}
	uint16_t len_mes = static_cast<uint16_t>(len) * 2 + 17;
	uint8_t payload[] = {0x26, 0, 0, 0, 0x04, 0x07, id, type, 0xff, 0xff, 0, 0, 0, 0, bat, 0x01, static_cast<uint8_t>(2 * len)};
	payload[3] = static_cast<uint8_t>((len_mes - 4) & 0xFF);
	payload[2] = static_cast<uint8_t>(((len_mes - 4) >> 8) & 0xFF);
	for (uint8_t i = 0; i < 2 * len; i++)
	{
		payload[i + 17] = data[i];
	}
	SendMessage(0x06, payload, len_mes);
	delete[] data;
}

void RfProtocol::TestSound(uint8_t id)
{
	uint8_t payload[] = {0x26, 0x00, 0x00, 0x04, 0x07, 0x07, id, 0x04};
	SendMessage(0x06, payload, 0x0008);
}

void RfProtocol::TestSoundAll()
{
	uint8_t payload[] = {0x26, 0x00, 0x00, 0x04, 0x07, 0x07, 0xFF, 0x02};
	SendMessage(0x06, payload, 0x0008);
}

void RfProtocol::TestNetwork()
{
	check_test_network = false;
	uint8_t payload[] = {0x26, 0x00, 0x00, 0x05, 0x07, 0x07, 0xFF, 0x03, 0x3C};
	SendMessage(0x06, payload, 0x0009);
}

void RfProtocol::LocationAlarm()
{
	uint8_t payload[] = {0x26, 0x00, 0x00, 0x04, 0x07, 0x07, 0x01, 0x01};
	SendMessage(0x06, payload, 0x0008);
}

void RfProtocol::SilenceAlarm()
{
	uint8_t payload[] = {0x26, 0x00, 0x00, 0x04, 0x07, 0x07, 0x02, 0x05};
	SendMessage(0x06, payload, 0x0008);
}

void RfProtocol::ProcessCharacter(uint8_t c)
{
	if (rx_buff_count < RF_BUFF_LEN - 1)
	{
		rx_buff[rx_buff_count++] = c;
	}
	if (rx_buff_count > 6)
	{
		rf_uart_rx_data_t *rf_uart_rx_data = reinterpret_cast<rf_uart_rx_data_t *>(rx_buff);
		if (rf_uart_rx_data->header == 0xaa55)
		{
			uint16_t len = __bswap_16(rf_uart_rx_data->len) + 7;
			if (rx_buff_count == len)
			{
				rf_rx_t rf_rx = {
					static_cast<char *>(malloc(len)),
					len
				};
				memcpy(rf_rx.data, rx_buff, len);
				xQueueSend(rfRxQueueHandle, reinterpret_cast<void *>(&rf_rx), 0);
				rx_buff_count = 0;
			}
		}
		else
		{
			ESP_LOGW(TAG, "Need reset buffer");
			rx_buff_count = 0;
		}
	}
}

int RfProtocol::OnMessage(unsigned char *data, int len)
{
	if(RfProtocol::GetInstance() == nullptr) return -1;
	for(int i =0; i < len; i++)
	{
		ProcessCharacter(data[i]);
	}
	return 0;
}

void RfProtocol::HandleDataAttr1(uint8_t *data, uint8_t list_type)
{
	// if (list_type == 0x07)
	// {
	// 	device_list.total_dev = 0;
	// }
	// else if (list_type == 0x08)
	// {
	// 	dev_data.dev_fault = data[0];
	// 	dev_data.dev_total = device_list.total_dev;
	// 	dev_data.check_rsp = 1;
	// }
}

int RfProtocol::HandleDataAttrBase(dev_attr_base_t *dev_attr_base)
{
	std::string name_dev = HexToUnicode(dev_attr_base->name, dev_attr_base->len_name);
	// memcpy(device, dev_attr_base, offsetof(dev_attr_base_t, name));
	// strcpy(device->name, name_dev.c_str());
	// char buff[300];
	// sprintf(buff, "{\"%s-%u-%u\":{\"id\":%u,\"type\":%u,\"bat\":%u,\"enable_association\":%u,\"status\":%u,\"bat_noti\":%u,\"tamper_status\":%u,\"fault_status\":%u,\"temp\":%u,\"smoke\":%u,\"intensity\":%u,\"status_on\":%u,\"ver\":%u,\"name\":\"%s\"}}",
	// 	mac_str, dev_attr_base->id, dev_attr_base->type, dev_attr_base->id,
	// 	dev_attr_base->type, dev_attr_base->bat_level, dev_attr_base->enable_association, dev_attr_base->status, dev_attr_base->bat_noti,
	// 	dev_attr_base->tamper_status, dev_attr_base->fault_status, dev_attr_base->tem, __bswap16(dev_attr_base->smoke),
	// 	dev_attr_base->intensity, dev_attr_base->status_on, dev_attr_base->soft_ver, name_dev);
	// ESP_LOGI(TAG, "buff: %s", buff);
	// tb_publish_attributes_gateway(buff);
	return dev_attr_base->len;
}

void RfProtocol::HandleDataAttr2(uint8_t *data, int len)
{
	dev_attr_2_t *dev_attr_2 = (dev_attr_2_t *)(data);
	uint8_t total_dev = dev_attr_2->total_dev;
	uint8_t *payload = dev_attr_2->payload;
	for (int i = 0; i < total_dev; i++)
	{
		HandleDataAttrBase((dev_attr_base_t *)(payload));
	}
}

void RfProtocol::HandleDataAttr3(uint8_t *data)
{
	dev_attr_3_t *dev_attr_3 = reinterpret_cast<dev_attr_3_t *>(data);
	std::string name_dev = HexToUnicode(dev_attr_3->name, dev_attr_3->len_name);

	//Todo: pub inf device to server

	// for (uint8_t i = 0; i < device_list.total_dev; i++)
	// {
	// 	if (dev_attr_3->id == device_list.device[i].id)
	// 	{
	// 		memcpy(reinterpret_cast<uint8_t *>(&device_list.device[i]) + 1, dev_attr_3, offsetof(dev_attr_3_t, name));
	// 		strcpy(device_list.device[i].name, name_dev);
	// 		event_log(EVENT_LOG_INFO, "Cập nhật dữ liệu thiết bị: %s", name_dev);
	// 		char buff[300];
	// 		sprintf(buff, "{\"%s-%u-%u\":{\"id\":%u,\"type\":%u,\"bat\":%u,\"enable_association\":%u,\"status\":%u,\"bat_noti\":%u,\"tamper_status\":%u,\"fault_status\":%u,\"temp\":%u,\"smoke\":%u,\"intensity\":%u,\"status_on\":%u,\"ver\":%u,\"name\":\"%s\"}}",
	// 			mac_str, device_list.device[i].id, device_list.device[i].type, device_list.device[i].id,
	// 			device_list.device[i].type, device_list.device[i].bat_level, device_list.device[i].enable_association, device_list.device[i].status, device_list.device[i].bat_noti,
	// 			device_list.device[i].tamper_status, device_list.device[i].fault_status, device_list.device[i].tem, __bswap16(device_list.device[i].smoke),
	// 			device_list.device[i].intensity, device_list.device[i].status_on, device_list.device[i].soft_ver, name_dev);
	// 		ESP_LOGI(TAG, "buff: %s", buff);
	// 		tb_publish_attributes_gateway(buff);
	// 		if (device_list.device[i].status_on == 0)
	// 		{
	// 			tb_publish_dev_offline(dev_attr_3->id, dev_attr_3->type);
	// 		}
	// 		break;
	// 	}
	// }
}

// change name device
void RfProtocol::HandleDataAttr4(uint8_t *data)
{
	dev_attr_4_t *dev_attr_4 = reinterpret_cast<dev_attr_4_t *>(data);
	std::string name = HexToUnicode(dev_attr_4->name, dev_attr_4->len_name);

	//Todo: pub inf device to server

	// char buff[300];
	// sprintf(buff, "{\"%s-%u-%u\":{\"id\":%u,\"type\":%u,\"bat\":%u,\"enable_association\":%u,\"status\":%u,\"bat_noti\":%u,\"tamper_status\":%u,\"fault_status\":%u,\"temp\":%u,\"smoke\":%u,\"intensity\":%u,\"status_on\":%u,\"ver\":%u,\"name\":\"%s\"}}",
	// 	mac_str, dev_attr_4->id, dev_attr_4->type,
	// 	dev_attr_4->id, dev_attr_4->type, dev_attr_4->bat_level, dev_attr_4->enable_association, dev_attr_4->status, dev_attr_4->bat_noti,
	// 	dev_attr_4->tamper_status, dev_attr_4->fault_status, dev_attr_4->tem,
	// 	__bswap16(dev_attr_4->smoke), dev_attr_4->intensity, dev_attr_4->status_on, dev_attr_4->soft_ver, name);
	// ESP_LOGI(TAG, "buff: %s", buff);
	// tb_publish_attributes_gateway(buff);
}

void RfProtocol::HandleDataAttr5(uint8_t *data)
{
	dev_attr_5_t *dev_attr_5 = reinterpret_cast<dev_attr_5_t *>(data);
	int id = dev_attr_5->id;
	// DeviceManager *device_manager = DeviceManager::GetInstance();
	// if (device_manager->RemoveDevice(id))
	// {
	// 	ESP_LOGI(TAG, "Device with ID %d removed successfully.", id);
	// }
	// else
	// {
	// 	ESP_LOGW(TAG, "Device with ID %d not found.", id);
	// }
}
	

// Handle add device sub-handler
int RfProtocol::HandleDataAttr6Sub(uint8_t *data)
{
	dev_attr_6_t *dev_attr_6 = reinterpret_cast<dev_attr_6_t *>(data);
	// for (uint8_t i = 0; i < device_list.total_dev; i++)
	// {
	// 	if (dev_attr_6->id == device_list.device[i].id)
	// 	{
	// 		ESP_LOGI(TAG, "Thiet bi them da ton tai");
	// 		return dev_attr_6->len_dp;
	// 	}
	// }
	std::string name_dev = HexToUnicode(dev_attr_6->name, dev_attr_6->len_name);

	// if (dev_attr_6->type == SMOKE_TYPE)
	// {
	// 	tb_publish_dev_add_gate(SMOKE_SENSOR, buff);
	// }
	// else if (dev_attr_6->type == TEMPER_TYPE)
	// {
	// 	tb_publish_dev_add_gate(TEMPER_SENSOR, buff);
	// }
	// else if (dev_attr_6->type == SIREN_TYPE)
	// {
	// 	tb_publish_dev_add_gate(SIREN, buff);
	// }
	// else if (dev_attr_6->type == FIREALARMBUTTON_TYPE)
	// {
	// 	tb_publish_dev_add_gate(FIREALARM_BUTTON, buff);
	// }

// 	sprintf(buff, "{\"%s-%u-%u\":{\"id\":%u,\"type\":%u,\"bat\":%u,\"enable_association\":%u,\"status\":%u,\"bat_noti\":%u,\"tamper_status\":%u,\"fault_status\":%u,
// \"temp\":%u,\"smoke\":%u,\"intensity\":%u,\"status_on\":%u,\"ver\":%u,\"name\":\"%s\"}}",
// 			mac_str, dev_attr_6->id, dev_attr_6->type,
// 			dev_attr_6->id, dev_attr_6->type, dev_attr_6->bat_level, dev_attr_6->enable_association, dev_attr_6->status, dev_attr_6->bat_noti,
// 			dev_attr_6->tamper_status, dev_attr_6->fault_status, dev_attr_6->tem,
// 			__bswap16(dev_attr_6->smoke), dev_attr_6->intensity, dev_attr_6->status_on, dev_attr_6->soft_ver, name_dev);
// 	ESP_LOGI(TAG, "buff: %s", buff);
// 	tb_publish_attributes_gateway(buff);

	//Todo: pub add dev
	// DeviceManager *device_manager = DeviceManager::GetInstance();
	// if (device_manager->AddDevice(dev_attr_6->id))
	// {
	// 	ESP_LOGI(TAG, "Device with ID %d added successfully.", dev_attr_6->id);
	// }
	// else
	// {
	// 	ESP_LOGW(TAG, "Device with ID %d already exists.", dev_attr_6->id);
	// }
	return dev_attr_6->len_dp;
}

void RfProtocol::HandleDataAttr6(uint8_t *data, int length_cmd)
{
	uint8_t *par = data;
	int len = 0;
	while (length_cmd > 10)
	{
		len = HandleDataAttr6Sub(par);
		par += len + 1;
		length_cmd -= len + 1;
	}
}

void RfProtocol::HandleDataAttr7(uint8_t *data)
{
	dev_attr_7_t *dev_attr_7 = reinterpret_cast<dev_attr_7_t *>(data);
	if (dev_attr_7->mode == 0x03)
	{
		ESP_LOGI(TAG, "Test NetWork Rsp");
		check_test_network = true;
		dev_data.dev_total = dev_attr_7->number_on;
		dev_data.dev_fault = dev_attr_7->number_off;
	}
}

void RfProtocol::HandleDataAlarm(uint8_t *data, int len)
{
	std::string data_string = HexToUnicode(data, len);
	char *data_str = strdup(data_string.c_str());
	ESP_LOGI(TAG, "data_str: %s", data_str);
	
	char *c = strrchr(data_str, ' ');
	char id_char[3];
	char len_name[3];
	char len_event[3];
	id_char[0] = c[6];
	id_char[1] = c[7];
	id_char[2] = 0;
	len_name[0] = c[8];
	len_name[1] = c[9];
	len_name[2] = '\0';
	len_event[0] = c[10];
	len_event[1] = c[11];
	len_event[2] = '\0';
	uint8_t length_name = strtol(len_name, nullptr, 16) / 2;
	uint8_t length_event = strtol(len_event, nullptr, 16) / 2;
	int id = strtol(id_char, nullptr, 16);
	ESP_LOGI(TAG, "id_sensor: %d,id_char: %s", id, id_char);
	ESP_LOGI(TAG, "length_name: %d", length_name);
	ESP_LOGI(TAG, "length_event: %d", length_event);
	char name[20];
	char event[50];
	strncpy(name, data_str, length_name);
	strncpy(event, data_str + length_name + 1, length_event);
	name[length_name] = '\0';
	event[length_event] = '\0';
	ESP_LOGI(TAG, "name: %s", name);
	ESP_LOGI(TAG, "event: %s", event);

	static uint32_t time_count = 0;
	static uint32_t time_count_same_id = 0;
	static int id_pre = 0;
	static char evt_pre[50] = {0};
	if (xTaskGetTickCount() - time_count > 100 / portTICK_PERIOD_MS)
	{
		ESP_LOGI(TAG, "id_pre: %d,evt_pre : %s", id_pre, evt_pre);
		if (id_pre != id || ((strncmp(evt_pre, event, length_event) != 0)) || ((xTaskGetTickCount() - time_count_same_id) > 5000 / portTICK_PERIOD_MS))
		{
			if (id_pre != id || (strncmp(evt_pre, event, length_event) != 0))
				time_count_same_id = xTaskGetTickCount();
			for (int i = 0; i < sizeof(alarm_list) / sizeof(alarm_t); i++)
			{
				if (strncmp(event, alarm_list[i].event_alarm, length_event) == 0)
				{
					rf_alarm_notify_t rf_data_alarm = {
						.op_code = alarm_list[i].opcode,
						.id = id,
						.name = static_cast<char *>(malloc((length_name + 1) * sizeof(char))),
					};
					strcpy(rf_data_alarm.name, name);
					UBaseType_t num_items;
					num_items = uxQueueMessagesWaiting(rfAlarmQueueHandle);
					if (num_items < 45)
					{
						int ret = xQueueSend(rfAlarmQueueHandle, reinterpret_cast<void *>(&rf_data_alarm), 0);
						ESP_LOGI(TAG, "send queue alarm rf, num_items: %d", num_items);
						if (ret != pdTRUE)
						{
							ESP_LOGW(TAG, "event queue send failed, event rf_alarm_notify queue is full");
						}
					}
					break;
				}
			}
		}
		time_count = xTaskGetTickCount();
	}
	id_pre = id;
	strncpy(evt_pre, event, length_event);
	free(data_str);
}

void RfProtocol::HandleDpCmd(uint8_t *data, uint16_t len)
{
	printf("handle_dp_cmd:");
	for (size_t i = 0; i < len; i++)
	{
		printf(" %02X", data[i]);
	}
	printf("\r\n");

	switch (data[0])
	{
	case 0x26:
	{
		rf_dp_cmd_t *rf_dp_cmd = reinterpret_cast<rf_dp_cmd_t *>(data);
		switch (rf_dp_cmd->cmd)
		{
		case 0x01:
			HandleDataAttr1(rf_dp_cmd->data, rf_dp_cmd->list_type);
			break;
		case 0x02:
			if (__bswap16(rf_dp_cmd->len) > 15)
			{
				HandleDataAttr2(rf_dp_cmd->data, __bswap16(rf_dp_cmd->len) - 2);
			}
			break;
		case 0x03:
			HandleDataAttr3(rf_dp_cmd->data);
			break;
		case 0x04:
			HandleDataAttr4(rf_dp_cmd->data);
			need_update_device_list = true;
			break;
		case 0x05:
			HandleDataAttr5(rf_dp_cmd->data);
			break;
		case 0x06:
			HandleDataAttr6(rf_dp_cmd->data, __bswap16(rf_dp_cmd->len) - 2);
			break;
		case 0x07:
			HandleDataAttr7(rf_dp_cmd->data);
			break;
		default:
			break;
		}
	}
	break;
	case 0x1A:
	case 0x65:
	{
		rf_alarm_cmd_t *rf_alarm_cmd = (rf_alarm_cmd_t *)(data);
		HandleDataAlarm(rf_alarm_cmd->data, __bswap16(rf_alarm_cmd->len));
	}
	break;
	default:
		break;
	}
}


uint8_t RfProtocol::GetVolSiren(uint8_t id)
{
	return 0;
}

int RfProtocol::GetStatusSiren(uint8_t id)
{
	return -1;
}

int test_send_stt_net(void *param)
{
	RfProtocol *rf_instance = RfProtocol::GetInstance();
	if (rf_instance == nullptr) return -1;
	uint8_t status = CONNECTED_CLOUD; 
	rf_instance -> SendReportNetStatus(status);
	return 0;
}

// Task wrappers - these get called from task context
static void rf_uart_rx_task(void *param)
{
	rf_rx_t rf_rx;
	RfProtocol *rf_instance = RfProtocol::GetInstance();
	if (rf_instance == nullptr) return;
	
	for (;;)
	{
		while (xQueueReceive(rf_instance->rfRxQueueHandle, reinterpret_cast<void *>(&rf_rx), 5))
		{
			// printf("rf_uart_rx_task:");
			// for (size_t i = 0; i < rf_rx.len; i++)
			// {
			// 	printf(" %02X", static_cast<uint8_t>(rf_rx.data[i]));
			// }
			// printf("\r\n");

			rf_uart_rx_data_t *rf_uart_rx_data = reinterpret_cast<rf_uart_rx_data_t *>(rf_rx.data);
			// ESP_LOGI(TAG, "rf input cmd: %d, len: %d", rf_uart_rx_data->cmd, __bswap_16(rf_uart_rx_data->len));
			switch (rf_uart_rx_data->cmd)
			{
			case 0x02:
			{
				
				// rf_instance->SendReportNetStatus(status);
			}
			break;
			case 0x04:
				rf_instance->SendRspResetWifi();
				break;
			case 0x05:
				rf_instance->SendRspPairing();
				TASK_ADD(test_send_stt_net,NULL,0,15000);
				break;
			case 0x07:
				rf_instance->HandleDpCmd(rf_uart_rx_data->payload, __bswap_16(rf_uart_rx_data->len));
				break;
			case 0x0c:
				rf_instance->RspSysTime();
				break;
			default:
				break;
			}
			free(rf_rx.data);
			vTaskDelay(100 / portTICK_PERIOD_MS);
		}
		// if (need_update_device_list == false)
		// {
		// 	check_self_kickout = true;
		// }
		// else
		// {
		// 	vTaskDelay(500 / portTICK_PERIOD_MS);
		// 	rf_instance->RequestAllDevice();
		// 	need_update_device_list = false;
		// }
		// if (scanning_device)
		// {
		// 	if ((xTaskGetTickCount() - time_counting_scanning) > (TIME_SCANNING_LIMIT * 1000 / portTICK_PERIOD_MS))
		// 	{
		// 		rf_instance->StopScanDev();
		// 	}
		// }
		// if (get_app_test_rf())
		// {
		// 	uint32_t tick_test_rf = get_tick_time_test_rf();
		// 	if ((xTaskGetTickCount() - tick_test_rf) < (1000 * 60 * 2 / portTICK_PERIOD_MS))
		// 	{
		// 		if (check_test_network)
		// 		{
		// 			char *topic = get_topic_test_network();
		// 			char buff[100];
		// 			uint8_t num_off = rf_instance->GetNumDevOff();
		// 			uint8_t num_on = rf_instance->GetTotalDev();
		// 			num_on -= num_off;
		// 			sprintf(buff, "{\"online\":%d,\"offline\":%d}", num_on, num_off);
		// 			sim_status_t err = tb_publish_attributes(buff);
		// 			if (err == SIM_OK)
		// 			{
		// 				send_status_alarm(SYS_SEND_TEST_NET_RF, 0, nullptr);
		// 			}
		// 			set_app_test_rf(false);
		// 		}
		// 	}
		// 	else
		// 	{
		// 		set_app_test_rf(false);
		// 	}
		// }
		vTaskDelay(100 / portTICK_PERIOD_MS);
	}
	vTaskDelete(nullptr);
}

static void rf_alarm_notify_task(void *param)
{
	rf_alarm_notify_t rf_data_alarm;
	RfProtocol *rf_instance = RfProtocol::GetInstance();
	if (rf_instance == nullptr) return;

	while (1)
	{
		if (xQueueReceive(rf_instance->rfAlarmQueueHandle, reinterpret_cast<void *>(&rf_data_alarm), 5))
		{
			ESP_LOGI(TAG, "Thiet bi %d - %s bao loi: %d", rf_data_alarm.id, rf_data_alarm.name, rf_data_alarm.op_code);
			// send_status_alarm(rf_data_alarm.op_code, rf_data_alarm.id, rf_data_alarm.name);
			switch (rf_data_alarm.op_code)
			{
			case RF_HEAT_ALARM:
			case RF_SMOKE_ALARM:
				// RD_have_fire(SENSOR_MODE, rf_data_alarm.name, rf_data_alarm.id, rf_data_alarm.op_code);
				break;
			case RF_SMOKE_RESTORE:
				break;
			case RF_TAMPER_ALARM:
				// RD_alarm_sys(SYS_RF_HEAT_FALL, rf_data_alarm.id);
				break;
			case RF_LOW_BAT_RESTORE:
			case RF_TAMPER_RESTORE:
				break;
			case RF_LOW_BATTERY:
				// RD_alarm_sys(SYS_RF_LOW_BAT, rf_data_alarm.id);
				break;
			case RF_TEST_RING:
				// RD_have_test_system(rf_data_alarm.name, rf_data_alarm.id);
				break;
			default:
				break;
			}
			free(rf_data_alarm.name);
			vTaskDelay(10 / portTICK_PERIOD_MS);
		}
		vTaskDelay(100 / portTICK_PERIOD_MS);
	}
	vTaskDelete(nullptr);
}

void RfProtocol::Init()
{
	Uart::init();
	mtxWaitSendUart = xSemaphoreCreateMutex();
	rfRxQueueHandle = xQueueCreate(10, sizeof(rf_rx_t));
	
	if (xTaskCreate(rf_uart_rx_task, "rf_uart_rx_task", 5120, nullptr, 10, nullptr) != pdPASS)
	{
		ESP_LOGE(TAG, "Failed to create task");
	}
	rfAlarmQueueHandle = xQueueCreate(50, sizeof(rf_alarm_notify_t));
	if (xTaskCreate(rf_alarm_notify_task, "rf_alarm_notify_task", 4096, nullptr, 10, nullptr) != pdPASS)
	{
		ESP_LOGE(TAG, "Failed to create task");
	}

	SendQueryWorking();
	vTaskDelay(500 / portTICK_PERIOD_MS);
	RequestAllDevice();
}