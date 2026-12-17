#include <stdio.h>
#include <string.h>

#include "../generated/scriptManifest.h"
#include "../runner/bytecode/BytecodeJson.h"

using namespace vuesp::bytecode;

static int failures = 0;

static void expect(bool condition, const char* message) {
  if (!condition) {
    printf("FAIL: %s\n", message);
    failures++;
  }
}

// Byte-for-byte output of GET /api/vm/capabilities on the device
// (manifest with 13 functions and 9 events).
static const char kCapabilitiesExpected[] =
    "{\"vm\":1,\"maxScripts\":15,\"cacheSlots\":6,\"maxCodeBytes\":512,\"maxStack\":64,\"vars\":{\"u\":10,\"i\":10,\"f\":5,\"s\":2,\"a\":5,\"p\":40,\"e\":4,\"c\":4},\"maxStringLen\":32,\"maxArrayLen\":64,\"functions\":[{\"id\":1,\"name\":\"fade\",\"min\":3,\"max\":3,\"ret\":\"int\"},{\"id\":2,\"name\":\"udp\",\"min\":2,\"max\":2,\"ret\":\"int\"},{\"id\":3,\"name\":\"beep\",\"min\":1,\"max\":2,\"ret\":\"int\"},{\"id\":4,\"name\":\"micLevel\",\"min\":0,\"max\":0,\"ret\":\"uint\"},{\"id\":5,\"name\":\"irCode\",\"min\":0,\"max\":0,\"ret\":\"uint\"},{\"id\":6,\"name\":\"rgb\",\"min\":2,\"max\":4,\"ret\":\"int\"},{\"id\":8,\"name\":\"udpData\",\"min\":1,\"max\":1,\"ret\":\"any\"},{\"id\":9,\"name\":\"play\",\"min\":1,\"max\":2,\"ret\":\"int\"},{\"id\":10,\"name\":\"playStop\",\"min\":0,\"max\":0,\"ret\":\"int\"},{\"id\":11,\"name\":\"record\",\"min\":0,\"max\":2,\"ret\":\"int\"},{\"id\":12,\"name\":\"recordStop\",\"min\":0,\"max\":0,\"ret\":\"int\"},{\"id\":14,\"name\":\"ds\",\"min\":1,\"max\":1,\"ret\":\"float\"},{\"id\":15,\"name\":\"dsCount\",\"min\":0,\"max\":0,\"ret\":\"uint\"}],\"events\":[{\"id\":1,\"name\":\"btn\",\"params\":2},{\"id\":2,\"name\":\"btn_c\",\"params\":3},{\"id\":3,\"name\":\"btn_l\",\"params\":2},{\"id\":4,\"name\":\"btn_r\",\"params\":2},{\"id\":5,\"name\":\"ir\",\"params\":1},{\"id\":6,\"name\":\"time\",\"params\":2},{\"id\":7,\"name\":\"record_done\",\"params\":1},{\"id\":8,\"name\":\"play_done\",\"params\":1},{\"id\":10,\"name\":\"udp\",\"params\":3}],\"limits\":{\"instrPerTick\":32,\"usPerTick\":300,\"updateBudgetUs\":3000}}";

// Byte-for-byte output of GET /api/vm/list with the three factory scripts
// (92 bytes).
static const char kListExpected[] =
    "[{\"name\":\"boot\",\"state\":10},{\"name\":\"gpio_demo\",\"state\":0},{\"name\":\"gpio_events\",\"state\":2}]";

static const char kListOneExpected[] = "[{\"name\":\"boot\",\"state\":10}]";

// The static buffers used by BytecodeService must cover the generated manifest.
static_assert(sizeof(kCapabilitiesExpected) <= kCapabilitiesJsonBytes,
              "capabilities buffer covers the generated manifest");
static_assert(sizeof(kListExpected) <= kListJsonBytes,
              "list buffer covers the factory scripts");

static Capabilities makeCaps() {
  Capabilities caps = Capabilities();
  caps.vmVersion = 1;
  caps.maxCodeBytes = kScriptLimits.maxCodeBytes;
  caps.maxStack = kScriptLimits.stackSize;
  for (uint8_t i = 0; i < 8; i++) caps.vars[i] = kScriptLimits.vars[i];
  caps.maxStringLen = kScriptLimits.maxStringLen;
  caps.maxArrayLen = kScriptLimits.maxArrayLen;
  caps.instrPerTick = kScriptLimits.instrPerTick;
  caps.usPerTick = kScriptLimits.usPerTick;
  caps.updateBudgetUs = kScriptLimits.updateBudgetUs;
  caps.functions = kScriptFunctions;
  caps.functionCount = kScriptFunctionCount;
  caps.events = kScriptEvents;
  caps.eventCount = kScriptEventCount;
  return caps;
}

static void testCapabilitiesExact() {
  const Capabilities caps = makeCaps();
  char buf[kCapabilitiesJsonBytes];
  const size_t len = formatCapabilities(buf, sizeof(buf), caps,
                                        kScriptLimits.maxSavedScripts,
                                        kScriptLimits.cacheSlots);
  expect(len == sizeof(kCapabilitiesExpected) - 1, "capabilities length");
  expect(strcmp(buf, kCapabilitiesExpected) == 0, "capabilities bytes");
}

static void testCapabilitiesExactFit() {
  const Capabilities caps = makeCaps();
  char buf[kCapabilitiesJsonBytes];
  const size_t need = sizeof(kCapabilitiesExpected);
  const size_t len = formatCapabilities(buf, need, caps,
                                        kScriptLimits.maxSavedScripts,
                                        kScriptLimits.cacheSlots);
  expect(len == need - 1, "capabilities exact fit length");
  expect(strcmp(buf, kCapabilitiesExpected) == 0, "capabilities exact fit bytes");
}

static void testCapabilitiesOverflow() {
  const Capabilities caps = makeCaps();
  const size_t need = sizeof(kCapabilitiesExpected) - 1;
  for (size_t cap = 0; cap < need; cap++) {
    char buf[kCapabilitiesJsonBytes];
    memset(buf, 0xAA, sizeof(buf));
    const size_t len = formatCapabilities(buf, cap, caps,
                                          kScriptLimits.maxSavedScripts,
                                          kScriptLimits.cacheSlots);
    // A zero capacity cannot hold even the NUL, anything written would be an
    // out-of-bounds write.
    if (len != 0 || (cap > 0 && buf[0] != '\0')) {
      printf("FAIL: capabilities overflow cap=%u len=%u\n", (unsigned)cap,
             (unsigned)len);
      failures++;
      return;
    }
  }
  char empty[1];
  expect(formatCapabilities(empty, 0, caps, kScriptLimits.maxSavedScripts,
                            kScriptLimits.cacheSlots) == 0,
         "capabilities zero capacity");
  expect(formatCapabilities(nullptr, kCapabilitiesJsonBytes, caps,
                            kScriptLimits.maxSavedScripts,
                            kScriptLimits.cacheSlots) == 0,
         "capabilities null buffer");
}

// Worst case the buffer formula is sized for: every number at its maximum and
// names at the per-entry allowance (17 chars for a function, 15 for an event).
static void testCapabilitiesWorstCase() {
  FunctionSpec functions[kScriptFunctionCount];
  EventSpec events[kScriptEventCount];
  for (uint8_t i = 0; i < kScriptFunctionCount; i++) {
    functions[i].id = 255;
    functions[i].name = "abcdefghijklmnopq";
    functions[i].minArgs = 255;
    functions[i].maxArgs = 255;
    functions[i].ret = VALUE_STRING;
    functions[i].description = nullptr;
  }
  for (uint8_t i = 0; i < kScriptEventCount; i++) {
    events[i].id = 255;
    events[i].name = "abcdefghijklmno";
    events[i].params = 255;
    events[i].args = nullptr;
    events[i].description = nullptr;
  }
  Capabilities caps = makeCaps();
  caps.vmVersion = 255;
  caps.maxCodeBytes = 65535;
  caps.maxStack = 65535;
  for (uint8_t i = 0; i < 8; i++) caps.vars[i] = 255;
  caps.maxStringLen = 255;
  caps.maxArrayLen = 255;
  caps.instrPerTick = 65535;
  caps.usPerTick = 65535;
  caps.updateBudgetUs = 65535;
  caps.functions = functions;
  caps.functionCount = kScriptFunctionCount;
  caps.events = events;
  caps.eventCount = kScriptEventCount;

  char buf[kCapabilitiesJsonBytes];
  const size_t len = formatCapabilities(buf, sizeof(buf), caps, 255, 255);
  expect(len > 0, "capabilities worst case fits");
  expect(len < kCapabilitiesJsonBytes, "capabilities worst case has room for NUL");
}

static void testScriptListExact() {
  ScriptListEntry entries[3];
  strcpy(entries[0].name, "boot");
  entries[0].state = 10;
  strcpy(entries[1].name, "gpio_demo");
  entries[1].state = 0;
  strcpy(entries[2].name, "gpio_events");
  entries[2].state = 2;

  char buf[kListJsonBytes];
  const size_t len = formatScriptList(buf, sizeof(buf), entries, 3);
  expect(len == sizeof(kListExpected) - 1, "list length");
  expect(strcmp(buf, kListExpected) == 0, "list bytes");
}

static void testScriptListEmpty() {
  char buf[kListJsonBytes];
  expect(formatScriptList(buf, sizeof(buf), nullptr, 0) == 2, "empty list length");
  expect(strcmp(buf, "[]") == 0, "empty list bytes");
}

static void testScriptListOverflow() {
  ScriptListEntry entries[1];
  strcpy(entries[0].name, "boot");
  entries[0].state = 10;
  const size_t need = sizeof(kListOneExpected);
  for (size_t cap = 0; cap < need; cap++) {
    char buf[kListJsonBytes];
    memset(buf, 0xAA, sizeof(buf));
    const size_t len = formatScriptList(buf, cap, entries, 1);
    if (len != 0 || (cap > 0 && buf[0] != '\0')) {
      printf("FAIL: list overflow cap=%u len=%u\n", (unsigned)cap,
             (unsigned)len);
      failures++;
      return;
    }
  }
  char buf[kListJsonBytes];
  expect(formatScriptList(buf, need, entries, 1) == need - 1,
         "list exact fit length");
  expect(strcmp(buf, kListOneExpected) == 0, "list exact fit bytes");
}

static void testScriptListMaxEntries() {
  ScriptListEntry entries[kPackMaxEntries];
  for (uint8_t i = 0; i < kPackMaxEntries; i++) {
    memset(entries[i].name, 'a' + (i % 26), kPackNameLen);
    entries[i].name[kPackNameLen] = '\0';
    entries[i].state = 255;
  }
  char buf[kListJsonBytes];
  const size_t len =
      formatScriptList(buf, sizeof(buf), entries, kPackMaxEntries);
  // 2 brackets + kPackMaxEntries entries of 39 bytes + kPackMaxEntries - 1
  // separators.
  const size_t expected =
      2 + (size_t)kPackMaxEntries * 39 + (size_t)kPackMaxEntries - 1;
  expect(len == expected, "list max entries length");
  expect(len < kListJsonBytes, "list max entries has room for NUL");
  expect(buf[0] == '[' && buf[len - 1] == ']', "list max entries brackets");
}

int main() {
  testCapabilitiesExact();
  testCapabilitiesExactFit();
  testCapabilitiesOverflow();
  testCapabilitiesWorstCase();
  testScriptListExact();
  testScriptListEmpty();
  testScriptListOverflow();
  testScriptListMaxEntries();

  if (failures == 0) {
    printf("All bytecode json tests passed\n");
    return 0;
  }
  printf("%d bytecode json test(s) failed\n", failures);
  return 1;
}
