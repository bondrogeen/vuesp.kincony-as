#ifndef FILES_STORAGE_H
#define FILES_STORAGE_H

#include <Arduino.h>
#include <FS.h>

// Filesystem helpers shared by the /fs endpoint and the optional storage
// module. Nothing here knows about HTTP.
namespace storage {

String normalizePath(const String& input);
String childPath(const String& dir, const String& name);
String jsonEscape(const String& input);

void ensureDir(fs::FS& volume, const String& dir);
bool removeTree(fs::FS& volume, const String& path);
bool copyTree(fs::FS& source, fs::FS& target, const String& srcPath, const String& destDir);

// Sum of file sizes in a directory tree, marker files skipped.
uint64_t dirSize(fs::FS& volume, const String& path);

}  // namespace storage

#endif
