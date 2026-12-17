#include "./files.h"

#include "./init/init.h"

#include "../utils/log.h"

void initFS() {
  if (!LittleFS.begin()) {
    if (LittleFS.format()) {
#if VUESP_LOG_LEVEL >= 1
      VUESP_LOGLN(1, F("Filesystem formatted!"));
#endif
      LittleFS.begin();
    }
  }
  // ConfigStore and temporary uploads live in /tmp; the directory is not part
  // of the data/ image, so create it on every boot.
  if (!LittleFS.exists("/tmp")) LittleFS.mkdir("/tmp");
}

void getInfo(Info* infoFS) {
  infoFS->totalBytes = LittleFS.totalBytes();
  infoFS->usedBytes = LittleFS.usedBytes();
  updateEthernetInfo(infoFS);
  return;
}

bool createDir(const char* path) {
  return LittleFS.mkdir(path);
}

uint8_t readFile(const char* path, uint8_t* buf, size_t size) {
  File file = LittleFS.open(path, "r");
  if (!file || file.isDirectory()) {
    return 0;
  } else {
    while (file.available()) {
      file.read(buf, size);
    }
    file.close();
    return 1;
  }
}

void writeFile(const char* path, const uint8_t* buf, size_t size) {
  if (!LittleFS.exists(path)) {
    if (strchr(path, '/')) {
      char* pathStr = strdup(path);
      if (pathStr) {
        char* ptr = strchr(pathStr, '/');
        while (ptr) {
          *ptr = 0;
          LittleFS.mkdir(pathStr);
          *ptr = '/';
          ptr = strchr(ptr + 1, '/');
        }
      }
      free(pathStr);
    }
  }

  File file = LittleFS.open(path, "w");
  if (!file) return;
  file.write(buf, size);
  delay(1);
  file.close();
}

void getLoadDef(const char* path, uint8_t* buf, size_t size) {
  uint8_t isOk = readFile(path, buf, size);
  if (!isOk) {
    writeFile(path, buf, size);
  }
}
