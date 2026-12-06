#define COLOR_SENSOR_MONOTONIC_CLOCK
#include <Arduino.h>
#include <cassert>
#include <iostream>
#include <vector>
uint32_t fakeMicros=0;
struct FakeTick {volatile uint64_t CNT=0;volatile uint32_t SR=0;volatile uint64_t CMP=143999;} tick;
FakeTick *SysTick=&tick;
std::vector<uint32_t> tickReads;size_t readIndex=0;
uint64_t GetTick(){assert(readIndex<tickReads.size());return tickReads[readIndex++];}
#include "../src/monotonic_clock.cpp"
uint32_t read(std::vector<uint32_t> ticks,uint32_t count,uint32_t pending){tickReads=ticks;readIndex=0;tick.CNT=count;tick.SR=pending;return colorSensorMicros();}
int main(){
  assert(read({100,100},72000,0)==100500);
  assert(read({100,100},72144,0)==100501);
  assert(read({100,101,101,101},0,0)==101000); // Retry if ISR advances ms during read.
  assert(read({100,100},14400,1)==101100); // Counter rolled over; ISR still pending.
  assert(read({4294967,4294967},28800,0)==4294967200U);
  std::cout<<"Actual clock reader: monotonic fraction, ISR retry and pending rollover checks passed\n";
}
