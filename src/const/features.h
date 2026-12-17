#ifndef VUESP_FEATURES_H
#define VUESP_FEATURES_H

#include "../generated/vuespConfig.h"

// Feature flags come from vuesp.config.yaml through the generated header.
// A build flag such as -DVUESP_MODBUS=1 can still override the generated value.
//
// Sources of disabled features remain in the repository; the feature is either
// excluded from the build or guarded by #if VUESP_*.

#if VUESP_ETHERNET && !defined(ESP32)
#error "VUESP_ETHERNET needs an ESP32 board with an RMII PHY."
#endif

#endif
