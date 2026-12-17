// Shared helpers for the host-side generators that print firmware tables as JSON.
// Included by data_schema_gen.cpp and script_manifest_gen.cpp so both emit the
// same escaping rules for the strings they read from the C++ tables.

#ifndef VUESP_GENERATORS_GEN_COMMON_H
#define VUESP_GENERATORS_GEN_COMMON_H

#include <stdio.h>

static void printString(const char* value) {
  putchar('"');
  if (value) {
    for (const char* p = value; *p; p++) {
      if (*p == '"' || *p == '\\') putchar('\\');
      putchar(*p);
    }
  }
  putchar('"');
}

#endif
