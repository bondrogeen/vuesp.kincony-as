#include "./storage.h"

namespace storage {

String normalizePath(const String& input) {
  String path = input;
  if (!path.length()) path = "/";
  if (!path.startsWith("/")) path = "/" + path;
  while (path.length() > 1 && path.endsWith("/")) path.remove(path.length() - 1);
  return path;
}

String childPath(const String& dir, const String& name) {
  if (name.startsWith("/")) return name;

  String child = dir;
  if (!child.length()) child = "/";
  if (!child.endsWith("/")) child += "/";
  child += name;
  return child;
}

String jsonEscape(const String& input) {
  String out;
  for (size_t i = 0; i < input.length(); i++) {
    const char c = input[i];
    if (c == '"' || c == '\\') out += '\\';
    if ((uint8_t)c < 0x20) {
      out += ' ';
    } else {
      out += c;
    }
  }
  return out;
}

void ensureDir(fs::FS& volume, const String& dir) {
  if (!dir.length() || dir == "/") return;

  int index = 1;
  while ((index = dir.indexOf('/', index)) >= 0) {
    const String sub = dir.substring(0, index);
    if (sub.length() && !volume.exists(sub)) volume.mkdir(sub);
    index++;
  }
  if (!volume.exists(dir)) volume.mkdir(dir);
}

bool removeTree(fs::FS& volume, const String& path) {
  fs::File dir = volume.open(path, "r");
  if (!dir) return false;
  if (!dir.isDirectory()) {
    dir.close();
    return volume.remove(path);
  }

  bool ok = true;
  fs::File entry = dir.openNextFile();
  while (entry) {
    const String child = childPath(path, entry.name());
    const bool isDir = entry.isDirectory();
    entry.close();
    if (isDir ? !removeTree(volume, child) : !volume.remove(child)) ok = false;
    entry = dir.openNextFile();
  }
  dir.close();
  if (!ok) return false;
  return volume.rmdir(path);
}

bool copyTree(fs::FS& source, fs::FS& target, const String& srcPath, const String& destDir) {
  fs::File entry = source.open(srcPath, "r");
  if (!entry) return false;

  const String base = srcPath.substring(srcPath.lastIndexOf('/') + 1);
  const String dest = childPath(destDir, base);

  if (entry.isDirectory()) {
    if (!target.exists(dest)) target.mkdir(dest);
    bool ok = true;
    fs::File child = entry.openNextFile();
    while (child) {
      const String childSrc = storage::childPath(srcPath, child.name());
      child.close();
      if (!copyTree(source, target, childSrc, dest)) ok = false;
      child = entry.openNextFile();
    }
    entry.close();
    return ok;
  }

  const int slash = dest.lastIndexOf('/');
  ensureDir(target, slash > 0 ? dest.substring(0, slash) : String("/"));
  fs::File out = target.open(dest, "w");
  if (!out) {
    entry.close();
    return false;
  }

  uint8_t buffer[512];
  while (entry.available()) {
    const size_t got = entry.read(buffer, sizeof(buffer));
    if (!got) break;
    if (out.write(buffer, got) != got) {
      out.close();
      entry.close();
      return false;
    }
  }

  out.close();
  entry.close();
  return true;
}

uint64_t dirSize(fs::FS& volume, const String& path) {
  fs::File dir = volume.open(path, "r");
  if (!dir || !dir.isDirectory()) {
    if (dir) dir.close();
    return 0;
  }

  uint64_t sum = 0;
  fs::File entry = dir.openNextFile();
  while (entry) {
    const String child = storage::childPath(path, entry.name());
    const bool isDir = entry.isDirectory();
    const size_t size = entry.size();
    entry.close();
    if (isDir) {
      sum += dirSize(volume, child);
    } else {
      sum += size;
    }
    entry = dir.openNextFile();
  }
  dir.close();
  return sum;
}

}  // namespace storage
