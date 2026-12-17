#include "./device.h"

#include "../audio/audio.h"
#include "../config/ConfigStore.h"
#include "../const/features.h"
#include "../ir/ir.h"
#include "../leds/leds.h"
#include "../tasks/tasks.h"
#include "../utils/log.h"
#if VUESP_SCRIPT
#include "../data/DataSchema.h"
#include "../diag/diag.h"
#include "../files/files.h"
#include "../init/init.h"
#include "../runner/bytecode/BytecodeService.h"
#endif

Buffer myBuffer = {KEY_BUFFER};

Device device = {KEY_DEVICE, 0, 100, 1760640900, 2, "text", 0, 0, 0, "", "", 0, 100, 16};
uint32_t lastTimeDevice = 0;
uint32_t lastTimeInfo = 0;
static uint32_t lastDeviceSaveAttempt = 0;
static bool deviceSavePending = false;

static void saveDeviceConfigNow() {
  const uint32_t started = millis();
  lastDeviceSaveAttempt = started;
  device.key = KEY_DEVICE;

  TConfigStatus status =
      configStore.write("device", &device, sizeof(device), CONFIG_DEVICE_VERSION);
  if (status == TConfigStatus::NoSpace) {
    // The fixed arena keeps old pending copies until flush; flush and retry once.
    const TConfigStatus flushed = configStore.flush();
#if VUESP_LOG_LEVEL >= 1
    if (flushed != TConfigStatus::Ok && flushed != TConfigStatus::Deferred) {
      VUESP_LOG(1, "[config] device flush: %d\n", (int)flushed);
    }
#else
    (void)flushed;
#endif
    status =
        configStore.write("device", &device, sizeof(device), CONFIG_DEVICE_VERSION);
  }

  if (status == TConfigStatus::Ok) {
    deviceSavePending = false;
    return;
  }

  if (status == TConfigStatus::NoSpace) deviceSavePending = true;
#if VUESP_LOG_LEVEL >= 1
  VUESP_LOG(1, "[config] device write: %d\n", (int)status);
#endif
}

static void requestDeviceSave() {
  const uint32_t now = millis();
  if (lastDeviceSaveAttempt != 0 &&
      (uint32_t)(now - lastDeviceSaveAttempt) < 500) {
    deviceSavePending = true;
    return;
  }
  saveDeviceConfigNow();
}

static void syncRgbFields() {
  memset(device.rgbBottom, 0, sizeof(device.rgbBottom));
  memset(device.rgbTop, 0, sizeof(device.rgbTop));
  strncpy(device.rgbBottom, ledsBottomHex(), sizeof(device.rgbBottom) - 1);
  strncpy(device.rgbTop, ledsTopHex(), sizeof(device.rgbTop) - 1);
}

static void processDeviceCommand() {
  const uint8_t command = device.command;
  if (command == CMD_SET) {
    device.rgbBottom[sizeof(device.rgbBottom) - 1] = '\0';
    device.rgbTop[sizeof(device.rgbTop) - 1] = '\0';
    ledsApplyAll(device.rgbBottom, device.rgbTop);
    syncRgbFields();
    requestDeviceSave();
  } else if (command == CMD_WRITE) {
    audioBeep(1000, 150);
    device.beepCount++;
  } else if (command == CMD_CHANGE) {
    if (device.volume > 100) device.volume = 100;
    if (device.micGain < 1) device.micGain = 1;
    if (device.micGain > 32) device.micGain = 32;
    audioRequestSettings((uint8_t)device.micGain, (uint8_t)device.volume);
  } else if (command == CMD_SAVE) {
    saveDeviceConfigNow();
  }
  device.command = 0;
}

void onWsEventDevice(void* arg, uint8_t* data, size_t len, uint32_t clientId, uint8_t task) {
  (void)clientId;
  if (!arg || !data) return;
  AwsFrameInfo* info = (AwsFrameInfo*)arg;
  if (task != KEY_DEVICE || info->len != sizeof(device) ||
      len < sizeof(device)) {
    return;
  }

  const uint8_t micLevel = device.micLevel;
  const uint32_t irCode = device.irCode;
  const uint32_t irCountValue = device.irCount;
  const uint32_t beepCount = device.beepCount;
  const uint8_t volume = device.volume;
  const uint8_t micGain = device.micGain;

  memcpy(&device, data, sizeof(device));

  // Firmware-owned telemetry and counters must not be rewound by a stale UI.
  device.micLevel = micLevel;
  device.irCode = irCode;
  device.irCount = irCountValue;
  device.beepCount = beepCount;
  if (device.command != CMD_CHANGE) {
    device.volume = volume;
    device.micGain = micGain;
  }

  processDeviceCommand();
  tasks[KEY_DEVICE] = 0;
  onSendDevice();
}

void onSendDevice() {
  syncRgbFields();
  wsSendAll((uint8_t*)&device, sizeof(device));
}

// only port.interrupt == GPIO_INTERRUPT_CHANGE
void deviceGPIO(Port* port, uint8_t type) {
#if VUESP_LOG_LEVEL >= 2
  VUESP_LOG(2, "gpio:%d, value:%d", port->gpio, port->value);
  if (type == EVENT_LONG_PRESS) {
    VUESP_LOG(2, ", type:long");
  } else if (type == EVENT_REPEAT) {
    VUESP_LOG(2, ", type:repeat");
  } else if (type == EVENT_CLICK) {
    VUESP_LOG(2, ", type:click, count:%d", port->count);
  }
  VUESP_LOGLN(2, "");
#else
  (void)port;
  (void)type;
#endif
}

void setupDevice() {
  ledsApplyAll(device.rgbBottom, device.rgbTop);
  syncRgbFields();
#if VUESP_SCRIPT
  bytecodeService.addData("device", &device, kDeviceFields, kDeviceFieldCount);
  bytecodeService.addData("info", &infoFS, kInfoFields, kInfoFieldCount);
#endif
}

void setupFirstDevice() {
  const TConfigStatus status =
      configStore.read("device", &device, sizeof(device), CONFIG_DEVICE_VERSION);
  if (status == TConfigStatus::Ok) {
    device.command = 0;
  }
#if VUESP_LOG_LEVEL >= 1
  else if (status != TConfigStatus::NotFound) {
    VUESP_LOG(1, "[config] device read: %d\n", (int)status);
  }
#endif
}

void loopDevice(uint32_t now) {
  device.micLevel = audioMicLevel();
  device.volume = audioSpeakerVolume();
  device.micGain = audioMicGain();
  device.irCode = irLastCode();
  device.irCount = irCount();

  if (deviceSavePending &&
      (uint32_t)(now - lastDeviceSaveAttempt) >= 1000) {
    saveDeviceConfigNow();
  }

  if (now - lastTimeDevice > 1000) {
    lastTimeDevice = now;
    onSendDevice();
  }

#if VUESP_SCRIPT
  // Scripts read info directly from RAM, so refresh it even without a UI.
  if (now - lastTimeInfo > 5000) {
    lastTimeInfo = now;
    getInfo(&infoFS);
    diagFillInfo(infoFS);
  }
#endif

  if (tasks[KEY_BUFFER]) {
    wsSendAll((uint8_t*)&myBuffer, sizeof(myBuffer));
    tasks[KEY_BUFFER] = 0;
  };

  if (tasks[KEY_DEVICE]) {
    processDeviceCommand();
    tasks[KEY_DEVICE] = 0;
    onSendDevice();
  };
}
