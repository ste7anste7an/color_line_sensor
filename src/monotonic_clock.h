#pragma once
#include <Arduino.h>
#ifdef COLOR_SENSOR_MONOTONIC_CLOCK
extern "C" uint32_t colorSensorMicros(void);
#else
// Host simulation uses its injected fake Arduino clock.
inline uint32_t colorSensorMicros(void) { return micros(); }
#endif
