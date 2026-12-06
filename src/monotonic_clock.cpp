#include "monotonic_clock.h"
#include "clock_math.h"

// The installed OpenWCH core uses (CMP+1-CNT) for the sub-millisecond part,
// although its SysTick counts upward. That makes micros() run backward inside
// every millisecond; unsigned elapsed-time checks then expire immediately.
// Project acquisition and the vendored NeoPixel latch timer both use this
// clock explicitly. The global framework installation is left unchanged.
extern "C" uint32_t colorSensorMicros(void) {
  uint32_t before,after,counter,pending;
  do {
    before=uint32_t(GetTick());
    counter=uint32_t(SysTick->CNT);
    pending=SysTick->SR&1U;
    // An unserviced rollover already belongs to the following millisecond.
    // Re-read CNT in case it rolled over between the first read and SR.
    if(pending)counter=uint32_t(SysTick->CNT);
    after=uint32_t(GetTick());
  } while(before!=after);
  return composeMicros(before+(pending?1U:0U),counter,uint32_t(SysTick->CMP));
}
