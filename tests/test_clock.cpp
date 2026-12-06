#include <cassert>
#include <iostream>
#include "../src/clock_math.h"
int main() {
  constexpr uint32_t compare=143999;
  uint32_t previous=composeMicros(10,0,compare);
  for(uint32_t ms=10;ms<30;ms++)for(uint32_t counter=0;counter<=compare;counter+=144){
    uint32_t now=composeMicros(ms,counter,compare);
    assert(uint32_t(now-previous)<=1);previous=now;
  }
  assert(composeMicros(123,72000,compare)==123500);
  uint32_t start=composeMicros(10,72000,compare);
  assert(composeMicros(10,72144,compare)-start==1); // Old core underflowed here.
  assert(composeMicros(11,0,compare)-start==500);
  assert(composeMicros(13,115200,compare)-start==3300);
  uint32_t nearWrap=composeMicros(4294967,28800,compare);
  uint32_t afterWrap=composeMicros(4294968,28800,compare);
  assert(uint32_t(afterWrap-nearWrap)==1000);
  std::cout<<"Monotonic clock, millisecond transition and uint32 rollover checks passed\n";
}
