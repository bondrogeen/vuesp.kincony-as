#include "./ConfigStore.h"

#include <Arduino.h>
#include <LittleFS.h>
#include <stdio.h>
#include <string.h>

#include "./ConfigFormat.h"
#include "../const/define.h"
#include "../utils/log.h"

ConfigStore configStore;

static const char CONFIG_BAD_PATH[] = "/tmp/config.bad";

// Reads exactly `size` bytes, optionally copies them to `dst` and/or writes
// them to `out`, and updates the CRC. No large buffer is allocated.
static bool copyBytes(File& in, File* out, void* dst, size_t capacity, size_t size,
                      uint32_t* crcOut) {
  uint8_t buffer[64];
  size_t copied = 0;
  size_t remaining = size;
  uint32_t crc = storeCrc32Begin();

  while (remaining > 0) {
    const size_t chunk = remaining > sizeof(buffer) ? sizeof(buffer) : remaining;
    const size_t got = in.read(buffer, chunk);
    if (got != chunk) return false;

    crc = storeCrc32Update(crc, buffer, chunk);

    if (out) {
      if (out->write(buffer, chunk) != chunk) return false;
    }

    if (dst && copied < capacity) {
      size_t toCopy = chunk;
      if (toCopy > capacity - copied) toCopy = capacity - copied;
      memcpy((uint8_t*)dst + copied, buffer, toCopy);
      copied += toCopy;
    }

    remaining -= chunk;
  }

  if (crcOut) *crcOut = storeCrc32End(crc);
  return true;
}

// Walks the records of an already opened store file. The visitor receives the
// raw record header and its payload size and returns true to skip the payload
// and continue, or false to stop right after the header (so the caller can
// read the payload itself). Returns false when a record header is unreadable
// or its payload cannot be skipped.
template <typename Fn>
static bool forEachRecord(File& file, uint16_t recordCount, Fn visitor) {
  for (uint16_t i = 0; i < recordCount; i++) {
    uint8_t header[kStoreRecordHeaderSize];
    if (file.read(header, sizeof(header)) != sizeof(header)) return false;

    const uint16_t size = parseRecordHeader(header).size;
    if (!visitor(header, size)) return true;
    if (!file.seek(file.position() + size)) return false;
  }
  return true;
}

bool ConfigStore::begin(const char* path) {
  strncpy(_path, path, sizeof(_path) - 1);
  _path[sizeof(_path) - 1] = '\0';
  snprintf(_tmpPath, sizeof(_tmpPath), "%s.tmp", _path);

  _filePresent = false;
  _fileValid = false;
  _dirty = false;
  _lastFlush = 0;
  _pendingCount = 0;
  _arenaUsed = 0;

  if (!LittleFS.exists("/tmp")) LittleFS.mkdir("/tmp");
  LittleFS.remove(_tmpPath);

  if (!LittleFS.exists(_path)) return true;
  _filePresent = true;

  File file = LittleFS.open(_path, "r");
  if (!file) return true;

  uint16_t recordCount = 0;
  uint32_t payloadSize = 0;
  const bool valid = readHeader(file, &recordCount, &payloadSize) &&
                     validateRecords(file, recordCount, payloadSize);
  file.close();

  if (!valid) {
#if CONFIG_STORE_KEEP_BAD
    LittleFS.remove(CONFIG_BAD_PATH);
    if (LittleFS.rename(_path, CONFIG_BAD_PATH)) _filePresent = false;
#endif
    return true;
  }

  _fileValid = true;
  return true;
}

bool ConfigStore::readHeader(File& file, uint16_t* recordCount, uint32_t* payloadSize) {
  uint8_t header[kStoreHeaderSize];
  file.seek(0);
  if (file.read(header, sizeof(header)) != sizeof(header)) return false;

  const IStoreHeader parsed = parseStoreHeader(header);
  if (!parsed.magicOk) return false;
  if (parsed.format != CONFIG_STORE_FORMAT_VERSION) return false;
  if (!parsed.crcOk) return false;
  if ((size_t)kStoreHeaderSize + parsed.payloadSize > file.size()) return false;

  *recordCount = parsed.recordCount;
  *payloadSize = parsed.payloadSize;
  return true;
}

bool ConfigStore::validateRecords(File& file, uint16_t recordCount, uint32_t payloadSize) {
  uint32_t sum = 0;

  for (uint16_t i = 0; i < recordCount; i++) {
    uint8_t header[kStoreRecordHeaderSize];
    if (file.read(header, sizeof(header)) != sizeof(header)) return false;

    const uint16_t size = parseRecordHeader(header).size;
    const size_t position = file.position();
    const size_t fileSize = file.size();
    if (position > fileSize || size > fileSize - position) return false;
    if (!file.seek(position + size)) return false;

    sum += kStoreRecordHeaderSize + size;
  }

  return sum == payloadSize;
}

ConfigStore::Pending* ConfigStore::findPending(const char* key) {
  for (uint8_t i = 0; i < _pendingCount; i++) {
    if (strncmp(_pending[i].key, key, kStoreRecordKeyLen) == 0) return &_pending[i];
  }
  return nullptr;
}

TConfigStatus ConfigStore::read(const char* key, void* data, size_t capacity,
                                uint16_t version, size_t* actual) {
  if (actual) *actual = 0;
  if (!_filePresent) return TConfigStatus::NotFound;
  if (!_fileValid) return TConfigStatus::Corrupt;

  File file = LittleFS.open(_path, "r");
  if (!file) return TConfigStatus::IoError;

  uint16_t recordCount = 0;
  uint32_t payloadSize = 0;
  if (!readHeader(file, &recordCount, &payloadSize)) {
    file.close();
    return TConfigStatus::Corrupt;
  }

  TConfigStatus status = TConfigStatus::NotFound;
  const bool walked = forEachRecord(file, recordCount, [&](const uint8_t* header, uint16_t size) {
    const IStoreRecordHeader record = parseRecordHeader(header);
    if (strncmp(record.key, key, kStoreRecordKeyLen) != 0) return true;

    if (record.version != version) {
      status = TConfigStatus::VersionMismatch;
      return false;
    }
    if (size > capacity) {
      status = TConfigStatus::TooLarge;
      return false;
    }

    uint32_t crc = 0;
    if (!copyBytes(file, nullptr, data, capacity, size, &crc)) {
      status = TConfigStatus::Corrupt;
      return false;
    }
    if (crc != record.crc) {
      status = TConfigStatus::Corrupt;
      return false;
    }

    if (actual) *actual = size;
    status = TConfigStatus::Ok;
    return false;
  });

  file.close();
  return walked ? status : TConfigStatus::Corrupt;
}

TConfigStatus ConfigStore::write(const char* key, const void* data, size_t size,
                                 uint16_t version) {
  if (!key || strlen(key) >= kStoreRecordKeyLen) return TConfigStatus::Invalid;
  if (size > 0xFFFF) return TConfigStatus::TooLarge;
  if (size > 0 && !data) return TConfigStatus::Invalid;

  Pending* pending = findPending(key);
  if (!pending) {
    if (_pendingCount >= CONFIG_STORE_MAX_PENDING) return TConfigStatus::NoSpace;
    pending = &_pending[_pendingCount++];
    memset(pending, 0, sizeof(*pending));
    strncpy(pending->key, key, kStoreRecordKeyLen - 1);
  }

  if (size > (size_t)(CONFIG_STORE_ARENA_SIZE - _arenaUsed)) {
    return TConfigStatus::NoSpace;
  }

  const uint16_t offset = _arenaUsed;
  if (size > 0) memcpy(_arena + offset, data, size);
  _arenaUsed += (uint16_t)size;

  pending->offset = offset;
  pending->size = (uint16_t)size;
  pending->version = version;
  pending->remove = false;
  pending->handled = false;
  _dirty = true;
  return TConfigStatus::Ok;
}

TConfigStatus ConfigStore::remove(const char* key) {
  if (!key || strlen(key) >= kStoreRecordKeyLen) return TConfigStatus::Invalid;

  Pending* pending = findPending(key);
  if (!pending) {
    if (_pendingCount >= CONFIG_STORE_MAX_PENDING) return TConfigStatus::NoSpace;
    pending = &_pending[_pendingCount++];
    memset(pending, 0, sizeof(*pending));
    strncpy(pending->key, key, kStoreRecordKeyLen - 1);
  }

  pending->offset = 0;
  pending->size = 0;
  pending->version = 0;
  pending->remove = true;
  pending->handled = false;
  _dirty = true;
  return TConfigStatus::Ok;
}

bool ConfigStore::exists(const char* key) {
  if (!_fileValid) return false;

  File file = LittleFS.open(_path, "r");
  if (!file) return false;

  uint16_t recordCount = 0;
  uint32_t payloadSize = 0;
  if (!readHeader(file, &recordCount, &payloadSize)) {
    file.close();
    return false;
  }

  bool found = false;
  forEachRecord(file, recordCount, [&](const uint8_t* header, uint16_t) {
    if (strncmp(parseRecordHeader(header).key, key, kStoreRecordKeyLen) != 0) return true;
    found = true;
    return false;
  });

  file.close();
  return found;
}

bool ConfigStore::writeRecord(File& file, const char* key, const void* data, size_t size,
                              uint16_t version) {
  if (size > 0xFFFF) return false;

  uint8_t header[kStoreRecordHeaderSize];
  buildRecordHeader(header, key, version, (uint16_t)size,
                    storeCrc32((const uint8_t*)data, size));

  if (file.write(header, sizeof(header)) != sizeof(header)) return false;
  if (size > 0 && file.write((const uint8_t*)data, size) != size) return false;
  return true;
}

TConfigStatus ConfigStore::flush() {
  if (!_dirty) return TConfigStatus::Ok;

  const uint32_t now = millis();
  if (_lastFlush != 0 &&
      (uint32_t)(now - _lastFlush) < CONFIG_STORE_MIN_FLUSH_INTERVAL_MS) {
    return TConfigStatus::Deferred;
  }
  _lastFlush = now;

  bool hasWrite = false;
  for (uint8_t i = 0; i < _pendingCount; i++) {
    if (!_pending[i].remove) hasWrite = true;
    _pending[i].handled = false;
  }

  // Only removals and no file yet: nothing to create.
  if (!_fileValid && !hasWrite) {
    _dirty = false;
    _pendingCount = 0;
    _arenaUsed = 0;
    return TConfigStatus::Ok;
  }

  File oldFile;
  bool oldValid = _fileValid;
  if (oldValid) {
    oldFile = LittleFS.open(_path, "r");
    if (!oldFile) oldValid = false;
  }

  uint16_t oldCount = 0;
  uint32_t oldPayload = 0;
  if (oldValid && !readHeader(oldFile, &oldCount, &oldPayload)) {
    oldFile.close();
    oldValid = false;
  }

  LittleFS.remove(_tmpPath);
  File out = LittleFS.open(_tmpPath, "w");
  if (!out) {
    if (oldValid) oldFile.close();
    return TConfigStatus::IoError;
  }

  uint8_t zeroHeader[kStoreHeaderSize];
  memset(zeroHeader, 0, sizeof(zeroHeader));
  if (out.write(zeroHeader, sizeof(zeroHeader)) != sizeof(zeroHeader)) {
    out.close();
    if (oldValid) oldFile.close();
    LittleFS.remove(_tmpPath);
    return TConfigStatus::IoError;
  }

  uint16_t recordCount = 0;
  uint32_t payloadSize = 0;

  if (oldValid) {
    for (uint16_t i = 0; i < oldCount; i++) {
      uint8_t header[kStoreRecordHeaderSize];
      if (oldFile.read(header, sizeof(header)) != sizeof(header)) {
        oldFile.close();
        out.close();
        LittleFS.remove(_tmpPath);
        return TConfigStatus::Corrupt;
      }

      const IStoreRecordHeader record = parseRecordHeader(header);
      const char* key = record.key;
      const uint16_t size = record.size;
      Pending* pending = findPending(key);

      if (pending) {
        pending->handled = true;
        if (!pending->remove) {
          if (pending->offset > _arenaUsed ||
              pending->offset + pending->size > _arenaUsed ||
              !writeRecord(out, pending->key, _arena + pending->offset, pending->size,
                           pending->version)) {
            oldFile.close();
            out.close();
            LittleFS.remove(_tmpPath);
            return TConfigStatus::Corrupt;
          }
          recordCount++;
          payloadSize += kStoreRecordHeaderSize + pending->size;
        }
        if (!oldFile.seek(oldFile.position() + size)) {
          oldFile.close();
          out.close();
          LittleFS.remove(_tmpPath);
          return TConfigStatus::Corrupt;
        }
        continue;
      }

      const size_t dataPosition = oldFile.position();
      uint32_t crc = 0;
      if (!copyBytes(oldFile, nullptr, nullptr, 0, size, &crc)) {
        oldFile.close();
        out.close();
        LittleFS.remove(_tmpPath);
        return TConfigStatus::Corrupt;
      }

      if (crc != record.crc) {
#if VUESP_LOG_LEVEL >= 1
        VUESP_LOG(1, "[config] drop corrupt record %.12s\n", key);
#endif
        continue;
      }

      if (!oldFile.seek(dataPosition)) {
        oldFile.close();
        out.close();
        LittleFS.remove(_tmpPath);
        return TConfigStatus::Corrupt;
      }

      if (out.write(header, sizeof(header)) != sizeof(header)) {
        oldFile.close();
        out.close();
        LittleFS.remove(_tmpPath);
        return TConfigStatus::IoError;
      }

      if (!copyBytes(oldFile, &out, nullptr, 0, size, nullptr)) {
        oldFile.close();
        out.close();
        LittleFS.remove(_tmpPath);
        return TConfigStatus::IoError;
      }

      recordCount++;
      payloadSize += kStoreRecordHeaderSize + size;
    }

    oldFile.close();
  }

  for (uint8_t i = 0; i < _pendingCount; i++) {
    Pending& pending = _pending[i];
    if (pending.handled || pending.remove) continue;
    if (pending.offset > _arenaUsed ||
        pending.offset + pending.size > _arenaUsed ||
        !writeRecord(out, pending.key, _arena + pending.offset, pending.size,
                     pending.version)) {
      out.close();
      LittleFS.remove(_tmpPath);
      return TConfigStatus::Corrupt;
    }
    recordCount++;
    payloadSize += kStoreRecordHeaderSize + pending.size;
  }

  // Only removals on a fresh store: do not create an empty file.
  if (!oldValid && recordCount == 0) {
    out.close();
    LittleFS.remove(_tmpPath);
    _dirty = false;
    _pendingCount = 0;
    _arenaUsed = 0;
    return TConfigStatus::Ok;
  }

  uint8_t header[kStoreHeaderSize];
  buildStoreHeader(header, CONFIG_STORE_FORMAT_VERSION, recordCount, payloadSize);

  if (!out.seek(0) || out.write(header, sizeof(header)) != sizeof(header)) {
    out.close();
    LittleFS.remove(_tmpPath);
    return TConfigStatus::IoError;
  }

  out.close();

  if (!LittleFS.rename(_tmpPath, _path)) {
    LittleFS.remove(_tmpPath);
    return TConfigStatus::IoError;
  }

  _filePresent = true;
  _fileValid = true;
  _dirty = false;
  _pendingCount = 0;
  _arenaUsed = 0;
  return TConfigStatus::Ok;
}
