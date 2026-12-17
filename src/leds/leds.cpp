#include "./leds.h"

#include <Arduino.h>
#include <driver/rmt.h>
#include <string.h>

#include "./color.h"
#include "../const/features.h"
#include "../device/device.h"
#include "../utils/log.h"
#if VUESP_SCRIPT
#include "../runner/bytecode/BytecodeService.h"
#endif

// WS2812B timing at 40 MHz (clk_div = 2 on the 80 MHz APB clock, 25 ns tick):
// T0H 16, T0L 32, T1H 32, T1L 16; reset >= 50 us (2400 ticks = 60 us).
static const uint8_t kLedBottomPin = 15;
static const uint8_t kLedTopPin = 16;
static const uint8_t kBottomCount = 3;
static const uint8_t kTopCount = 1;
static const uint8_t kClkDiv = 2;
static const uint16_t kT0H = 16;
static const uint16_t kT0L = 32;
static const uint16_t kT1H = 32;
static const uint16_t kT1L = 16;
static const uint16_t kResetTicks = 2400;

static rmt_channel_t kBottomChannel = RMT_CHANNEL_0;
static rmt_channel_t kTopChannel = RMT_CHANNEL_1;

static bool bottomReady = false;
static bool topReady = false;
static char bottomHex[8] = "";
static char topHex[8] = "";

static void syncDeviceFields() {
  memset(device.rgbBottom, 0, sizeof(device.rgbBottom));
  memset(device.rgbTop, 0, sizeof(device.rgbTop));
  strncpy(device.rgbBottom, bottomHex, sizeof(device.rgbBottom) - 1);
  strncpy(device.rgbTop, topHex, sizeof(device.rgbTop) - 1);
}

static bool initStrip(rmt_channel_t channel, uint8_t gpio) {
  rmt_config_t config = {};
  config.rmt_mode = RMT_MODE_TX;
  config.channel = channel;
  config.gpio_num = (gpio_num_t)gpio;
  config.clk_div = kClkDiv;
  config.mem_block_num = 2;
  config.flags = 0;
  config.tx_config.carrier_freq_hz = 38000;
  config.tx_config.carrier_level = RMT_CARRIER_LEVEL_HIGH;
  config.tx_config.idle_level = RMT_IDLE_LEVEL_LOW;
  config.tx_config.carrier_duty_percent = 33;
#if SOC_RMT_SUPPORT_TX_LOOP_COUNT
  config.tx_config.loop_count = 0;
#endif
  config.tx_config.carrier_en = false;
  config.tx_config.loop_en = false;
  config.tx_config.idle_output_en = true;

  esp_err_t err = rmt_config(&config);
  if (err != ESP_OK) {
#if VUESP_LOG_LEVEL >= 1
    VUESP_LOG(1, "[leds] rmt_config gpio %u: %d\n", (unsigned)gpio, (int)err);
#endif
    return false;
  }

  err = rmt_driver_install(channel, 0, 0);
  if (err != ESP_OK) {
#if VUESP_LOG_LEVEL >= 1
    VUESP_LOG(1, "[leds] rmt_driver_install ch %u: %d\n", (unsigned)channel, (int)err);
#endif
    return false;
  }

  return true;
}

static void sendStrip(bool ready, rmt_channel_t channel, uint8_t leds,
                      uint8_t r, uint8_t g, uint8_t b, bool rgbOrder) {
  if (!ready) return;

  rmt_item32_t items[3 * 24 + 1];
  uint16_t count = 0;
  // Verified on hardware: the bottom strip (GPIO15) uses GRB, while the top
  // strip (GPIO16) uses RGB with red and green channels swapped.
  const uint8_t bytes[3] = {rgbOrder ? r : g, rgbOrder ? g : r, b};

  for (uint8_t led = 0; led < leds; led++) {
    for (uint8_t byte = 0; byte < 3; byte++) {
      const uint8_t value = bytes[byte];
      for (int8_t bit = 7; bit >= 0; bit--) {
        const bool one = (value >> bit) & 1;
        items[count].duration0 = one ? kT1H : kT0H;
        items[count].level0 = 1;
        items[count].duration1 = one ? kT1L : kT0L;
        items[count].level1 = 0;
        count++;
      }
    }
  }

  // Reset low time after the last bit.
  items[count].duration0 = kResetTicks;
  items[count].level0 = 0;
  items[count].duration1 = 0;
  items[count].level1 = 0;
  count++;

  const esp_err_t err = rmt_write_items(channel, items, count, true);
  if (err != ESP_OK) {
#if VUESP_LOG_LEVEL >= 1
    VUESP_LOG(1, "[leds] rmt_write_items ch %u: %d\n", (unsigned)channel, (int)err);
#endif
  }
}

static void sendBottom(uint8_t r, uint8_t g, uint8_t b) {
  sendStrip(bottomReady, kBottomChannel, kBottomCount, r, g, b, false);
}

static void sendTop(uint8_t r, uint8_t g, uint8_t b) {
  sendStrip(topReady, kTopChannel, kTopCount, r, g, b, true);
}

static bool matchStrip(uint8_t selector, uint8_t strip) {
  if (selector == LEDS_STRIP_ALL || selector == 3) return true;
  if (selector == strip) return true;
  if (selector == 2 && strip == 1) return true;
  return false;
}

static void applyOne(uint8_t strip, uint8_t r, uint8_t g, uint8_t b) {
  char formatted[8];
  if (!rgbFormatHex(r, g, b, formatted, sizeof(formatted))) return;

  if (strip == LEDS_STRIP_BOTTOM) {
    strncpy(bottomHex, formatted, sizeof(bottomHex) - 1);
    bottomHex[sizeof(bottomHex) - 1] = '\0';
    sendBottom(r, g, b);
  } else {
    strncpy(topHex, formatted, sizeof(topHex) - 1);
    topHex[sizeof(topHex) - 1] = '\0';
    sendTop(r, g, b);
  }
  syncDeviceFields();
}

static void parseAndApply(uint8_t strip, const char* hex) {
  char local[8] = "";
  if (hex) {
    strncpy(local, hex, sizeof(local) - 1);
    local[sizeof(local) - 1] = '\0';
  }

  uint8_t r = 0;
  uint8_t g = 0;
  uint8_t b = 0;
  if (!rgbParseHex(local, r, g, b)) {
#if VUESP_LOG_LEVEL >= 1
    VUESP_LOG(1, "[leds] invalid color: %s\n", local);
#endif
    r = 0;
    g = 0;
    b = 0;
  }

  if (matchStrip(strip, LEDS_STRIP_BOTTOM)) applyOne(LEDS_STRIP_BOTTOM, r, g, b);
  if (matchStrip(strip, LEDS_STRIP_TOP)) applyOne(LEDS_STRIP_TOP, r, g, b);
}

#if VUESP_SCRIPT
static bool valueToInt(const Value& value, int32_t& out) {
  if (value.type == VAL_INT) {
    out = value.intVal;
    return true;
  }
  if (value.type == VAL_UINT) {
    out = (int32_t)value.uintVal;
    return true;
  }
  if (value.type == VAL_FLOAT) {
    out = (int32_t)value.floatVal;
    return true;
  }
  return false;
}

static bool scriptStrip(int32_t raw, uint8_t& strip) {
  if (raw == -1 || raw == 255 || raw == 3) {
    strip = LEDS_STRIP_ALL;
    return true;
  }
  if (raw == 0) {
    strip = LEDS_STRIP_BOTTOM;
    return true;
  }
  if (raw == 1) {
    strip = LEDS_STRIP_TOP;
    return true;
  }
  return false;
}

static bool rgbHandler(uint8_t paramCount, const Value* params, Value& result, void*) {
  if (paramCount < 2 || !params) return false;

  int32_t rawStrip = 0;
  if (!valueToInt(params[0], rawStrip)) return false;
  uint8_t strip = LEDS_STRIP_ALL;
  if (!scriptStrip(rawStrip, strip)) return false;

  if (paramCount == 2) {
    if (params[1].type != VAL_STRING) return false;
    char hex[16];
    uint8_t len = params[1].stringVal.len;
    if (len > sizeof(hex) - 1) len = sizeof(hex) - 1;
    memcpy(hex, params[1].stringVal.data, len);
    hex[len] = '\0';
    // An empty color clears the strip: rgbParseHex("") resolves to black.
    ledsApplyColor(strip, hex);
  } else if (paramCount == 4) {
    int32_t values[3];
    for (uint8_t i = 0; i < 3; i++) {
      if (!valueToInt(params[i + 1], values[i])) return false;
      if (values[i] < 0) values[i] = 0;
      if (values[i] > 255) values[i] = 255;
    }
    char formatted[8];
    if (!rgbFormatHex((uint8_t)values[0], (uint8_t)values[1], (uint8_t)values[2],
                      formatted, sizeof(formatted))) {
      return false;
    }
    ledsApplyColor(strip, formatted);
  } else {
    return false;
  }

  result.type = VAL_INT;
  result.intVal = 1;
  return true;
}
#endif

void ledsSetup() {
  bottomReady = initStrip(kBottomChannel, kLedBottomPin);
  topReady = initStrip(kTopChannel, kLedTopPin);

  // Start dark; the saved colors are applied right after setup by the caller.
  sendBottom(0, 0, 0);
  sendTop(0, 0, 0);

#if VUESP_SCRIPT
  bytecodeService.vm().registerFunction(6, rgbHandler);
#endif
}

void ledsApplyColor(uint8_t strip, const char* hex) {
  parseAndApply(strip, hex);
}

void ledsOff(uint8_t mask) {
  if (matchStrip(mask, LEDS_STRIP_BOTTOM)) applyOne(LEDS_STRIP_BOTTOM, 0, 0, 0);
  if (matchStrip(mask, LEDS_STRIP_TOP)) applyOne(LEDS_STRIP_TOP, 0, 0, 0);
}

void ledsApplyAll(const char* bottom, const char* top) {
  // Copy both values first: the callers often pass device.rgb* buffers that
  // are updated in place while the strip is applied.
  char bottomLocal[8] = "";
  char topLocal[8] = "";
  if (bottom) {
    strncpy(bottomLocal, bottom, sizeof(bottomLocal) - 1);
    bottomLocal[sizeof(bottomLocal) - 1] = '\0';
  }
  if (top) {
    strncpy(topLocal, top, sizeof(topLocal) - 1);
    topLocal[sizeof(topLocal) - 1] = '\0';
  }
  parseAndApply(LEDS_STRIP_BOTTOM, bottomLocal);
  parseAndApply(LEDS_STRIP_TOP, topLocal);
}

const char* ledsBottomHex() {
  return bottomHex;
}

const char* ledsTopHex() {
  return topHex;
}
