#ifndef PROTOCOL_H
#define PROTOCOL_H

#include <stdint.h>

#define SERIAL_BUFFER 128

enum key : uint8_t {
  KEY_INIT = 0,
  KEY_SETTINGS = 1,
  KEY_INFO = 2,
  KEY_PING = 3,
  KEY_SCAN = 4,
  KEY_PROGRESS = 5,
  KEY_FILES = 6,
  KEY_REBOOT = 7,
  KEY_EVENT = 8,
  KEY_PORT = 9,
  KEY_MESSAGE = 10,
  KEY_DALLAS = 11,
  KEY_BUFFER = 12,
  KEY_DEVICE = 13,
  KEY_DISCOVERY = 14,
  KEY_MODBUS = 15,
  KEY_MODBUSPROFILE = 16,
  KEY_MODBUSRAW = 17,
  KEY_SCRIPTCMD = 18,
  KEY_SCRIPTSTATUS = 19,
  KEY_SERIALPORT = 20,
  KEY_MODBUSBANK = 21,
  KEY_END
};

enum cmd : uint8_t {
  CMD_NONE = 0,
  CMD_GET = 1,
  CMD_SET = 2,
  CMD_GET_ALL = 3,
  CMD_CHANGE = 4,
  CMD_RESTORE = 5,
  CMD_READ = 6,
  CMD_WRITE = 7,
  CMD_SAVE = 254,
  CMD_END
};

enum scriptAct : uint8_t {
  SCRIPTACT_STATUS = 0,
  SCRIPTACT_RUN = 1,
  SCRIPTACT_STOP = 2,
  SCRIPTACT_STOP_ALL = 3,
  SCRIPTACT_REMOVE = 4,
  SCRIPTACT_SAVE = 5,
  SCRIPTACT_END
};

enum scriptRes : uint8_t {
  SCRIPTRES_OK = 0,
  SCRIPTRES_NOT_FOUND = 1,
  SCRIPTRES_INVALID = 2,
  SCRIPTRES_BUSY = 3,
  SCRIPTRES_IO = 4,
  SCRIPTRES_CRC = 5,
  SCRIPTRES_VERIFY = 6,
  SCRIPTRES_NO_SPACE = 7,
  SCRIPTRES_NO_CACHE = 8,
  SCRIPTRES_END
};

enum scriptState : uint8_t {
  SCRIPT_STATE_ACTIVE = 0x01,
  SCRIPT_STATE_LOADED = 0x02,
  SCRIPT_STATE_ERROR = 0x04,
  SCRIPT_STATE_BOOT = 0x08
};

// Firmware-only flag: the web triggers a run with the HTTP query run=1.
#define SCRIPT_FLAG_RUN 0x01

enum portMode : uint16_t {
  PORT_NONE = 0,
  PORT_INPUT = 1 << 0,
  PORT_INPUT_PULLUP = 1 << 1,
  PORT_OUTPUT = 1 << 2,
  PORT_OUTPUT_OPEN_DRAIN = 1 << 3,
  PORT_PWM = 1 << 4,
  PORT_ONEWIRE = 1 << 5,
  PORT_ADC = 1 << 6,
  PORT_DAC = 1 << 7
};

enum modbusLimits : uint16_t {
  MODBUS_DEVICES_MAX = 8,
  MODBUS_POINTS_MAX = 64
};

#pragma pack(push, 1)

struct Init {
  uint8_t key;
};
struct Settings {
  uint8_t key;
  uint8_t wifiDhcp;
  uint8_t wifiMode;
  uint8_t authMode;
  uint16_t version;
  uint16_t device;

  uint8_t discovery;
  uint8_t discoveryInterval;
  uint16_t discoveryPort;

  uint8_t wifiIp[4];
  uint8_t wifiSubnet[4];
  uint8_t wifiGateway[4];
  uint8_t wifiDns[4];

  char wifiSsid[32];
  char wifiPass[32];
  char authLogin[12];
  char authPass[12];

  // Ethernet settings stay in the struct even when features.ethernet is off:
  // the binary layout must match between firmware and web builds.
  uint8_t ethEnabled;
  uint8_t ethDhcp;
  uint8_t ethIp[4];
  uint8_t ethSubnet[4];
  uint8_t ethGateway[4];
  uint8_t ethDns[4];
};

struct Info {
  uint8_t key;
  uint8_t firmware[3];
  uint32_t totalBytes;
  uint32_t usedBytes;
  uint32_t id;
  uint64_t uptime;
  uint32_t date;
  char name[20];
  uint32_t board;

  uint32_t freeHeap;
  uint32_t minFreeHeap;
  uint32_t maxBlock;
  uint32_t stackFree;
  uint32_t loopLastUs;
  uint32_t loopMaxUs;
  uint32_t loopP95Us;
  uint32_t loopCount;
  uint16_t fragmentation;
  uint8_t clients;
  uint8_t scripts;
  uint8_t peers;
  uint8_t wifi;
  uint8_t diagnostics;
  uint8_t ethernet;
  uint8_t ethSpeed;
  uint8_t ethIp[4];
};

struct Ping {
  uint8_t key;
};

struct Scan {
  uint8_t key;
  uint8_t id;
  uint8_t isHidden;
  uint8_t encryptionType;
  int32_t channel;
  int32_t rssi;
  char ssid[32];
};

struct Progress {
  uint8_t key;
  uint8_t status;
  uint16_t empty;
  uint32_t size;
  uint32_t length;
};

struct Files {
  uint8_t key;
  uint8_t isDir;
  uint8_t isFile;
  uint8_t command;
  uint32_t size;
  char name[32];
};

struct Event {
  uint8_t key;
  uint8_t command;
  uint16_t subCommand;
  uint32_t value1;
  uint32_t value2;
  char name[32];
};

struct Port {
  uint8_t key;
  uint8_t gpio;
  uint16_t value;
  uint8_t mode;
  uint8_t interrupt;
  uint16_t list;
  uint8_t disabled;
  uint8_t isButton;
  uint8_t command;
  uint8_t isPressed;
  uint8_t count;
  uint8_t empty;
  uint16_t valueOld;
  uint32_t pressStart;
};

struct Message {
  uint8_t key;
  uint8_t type;
  uint8_t id;
  uint8_t active;
  uint8_t handler;
  uint8_t index;
  uint16_t len;
  uint32_t date;
  char text[256];
};

struct Dallas {
  uint8_t key;
  uint8_t command;
  uint8_t index;
  uint8_t gpio;
  uint8_t address[8];
  float temp;
};

struct Buffer {
  uint8_t key;
  uint8_t empty;
  uint16_t head;
  uint16_t tail;
  uint16_t count;
  int8_t data[256];
};
struct Device {
  uint8_t key;
  uint8_t command;
  uint16_t analog;
  uint32_t now;
  uint32_t list;
  char message[32];
  uint8_t micLevel;       // 0..100
  uint32_t irCode;        // last NEC raw 32-bit (0 if none)
  uint32_t irCount;       // received IR frames
  char rgbBottom[8];      // "#RRGGBB" or ""
  char rgbTop[8];         // "#RRGGBB" or ""
  uint32_t beepCount;     // played beep counter
  uint8_t volume;         // 0..100
  uint8_t micGain;        // 1..32
};

// Module-owned protocol structs. Generated from vuesp.config.yaml; enabled
// modules are included in a deterministic order (see config/modules/*.yaml).
// Included inside the packed region so module structs keep 1-byte alignment.
#include "generated/protocol.modules.h"

#pragma pack(pop)

#include "protocol.generated.h"

#endif
