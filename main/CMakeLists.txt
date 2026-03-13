file(GLOB srcs
	"hc/database/*.cpp"
  "hc/object/*.cpp"
  "hc/device/*.cpp"
  "hc/device/rf/*.cpp"
  "hc/device/rf/module/*.cpp"
  "hc/gateway/*.cpp"
  "hc/room/*.cpp"
  "hc/group/*.cpp"
  "hc/json/*.cpp"
  "hc/rule/*.cpp"
  "hc/util/*.cpp"
  "log/*.cpp"
  "mqtt/*.cpp"
  "mqtt/*.c"
  "http/*.cpp"
  "led/*.cpp"
  "uart/*.cpp"
  "wifi/*.cpp"
  "timer/*.cpp"
  "sntp/*.cpp"
  "sntp/*.c"
  "ota/*.cpp"
  "ota/*.c"
  "config/*.cpp"
  "task/*.cpp"
  "*.cpp"
)

set(incs
	"hc"
	"hc/json"
	"hc/object"
	"hc/gateway"
	"hc/device"
	"hc/device/rf"
	"hc/group"
	"hc/room"
	"hc/database"
	"hc/rule"
	"hc/util"
	"mqtt"
	"http"
	"led"
	"log"
	"uart"
	"wifi"
	"timer"
	"sntp"
	"ota"
	"config"
	"task")

if(CONFIG_BLE_MESH)
	list(APPEND srcs
		"protocol/ble/BleProtocol.cpp"
		"protocol/ble/esp_ble.c"
		"protocol/ble/ble_mesh_example_init.c")

	list(APPEND incs
		"protocol/ble")
else()
	list(APPEND srcs
		"hc/protocol/rf/RfProtocol.cpp")

	list(APPEND incs
		"hc/protocol/rf")
endif()

idf_component_register(SRCS "main.cpp" "${srcs}"
	INCLUDE_DIRS "${incs}")

# littlefs_create_partition_image(storage ../spiffs_image FLASH_IN_PROJECT)
target_compile_options(${COMPONENT_LIB} PRIVATE "-std=gnu++17")

component_compile_options(-Wno-unused-variable -Wno-unused-function)
component_compile_options(-Wno-missing-field-initializers)
component_compile_options(-Wno-deprecated-declarations)
component_compile_options(-Wno-error=format= -Wno-format)
