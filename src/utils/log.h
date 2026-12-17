#ifndef UTILS_LOG_H
#define UTILS_LOG_H

#include <Arduino.h>

#include "../generated/vuespConfig.h"

// Единый debug-лог в Serial. level — число, сравнивается с VUESP_LOG_LEVEL
// на этапе препроцессинга: при выключенном уровне вызов исчезает целиком.
// Формат повторяет прежние прямые вызовы Serial, поэтому привычные бут-логи
// не меняются побайтово:
//   VUESP_LOG(level, fmt, ...) — как Serial.printf, без перевода строки;
//   VUESP_LOGLN(level, value)  — как Serial.println, добавляет \r\n.
// Уровни: 1 — ошибки и boot, 2 — события и жизненный цикл скриптов,
// 3 — отладка по портам (см. logging.level в vuesp.config.yaml).

#define VUESP_LOG(level, fmt, ...) VUESP_LOG_##level(fmt, ##__VA_ARGS__)
#define VUESP_LOGLN(level, value) VUESP_LOGLN_##level(value)

#if VUESP_LOG_LEVEL >= 1
#define VUESP_LOG_1(fmt, ...) Serial.printf(fmt, ##__VA_ARGS__)
#define VUESP_LOGLN_1(value) Serial.println(value)
#else
#define VUESP_LOG_1(fmt, ...) ((void)0)
#define VUESP_LOGLN_1(value) ((void)0)
#endif

#if VUESP_LOG_LEVEL >= 2
#define VUESP_LOG_2(fmt, ...) Serial.printf(fmt, ##__VA_ARGS__)
#define VUESP_LOGLN_2(value) Serial.println(value)
#else
#define VUESP_LOG_2(fmt, ...) ((void)0)
#define VUESP_LOGLN_2(value) ((void)0)
#endif

#if VUESP_LOG_LEVEL >= 3
#define VUESP_LOG_3(fmt, ...) Serial.printf(fmt, ##__VA_ARGS__)
#define VUESP_LOGLN_3(value) Serial.println(value)
#else
#define VUESP_LOG_3(fmt, ...) ((void)0)
#define VUESP_LOGLN_3(value) ((void)0)
#endif

#endif
