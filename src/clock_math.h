#pragma once
#include <stdint.h>

// CH32V203 SysTick is configured to count UP from 0 through CMP each millisecond.
// Multiplication wraps at the normal uint32 microsecond boundary (~71 minutes).
inline uint32_t composeMicros(uint32_t milliseconds,uint32_t counter,uint32_t compare) {
  return milliseconds*1000U+uint64_t(counter)*1000U/(uint64_t(compare)+1U);
}
