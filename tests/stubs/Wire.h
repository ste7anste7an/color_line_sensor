#pragma once
#include <Arduino.h>
#include <vector>
struct FakeWire {std::vector<uint8_t> in,out;size_t cursor=0;int available(){return in.size()-cursor;}int read(){return in[cursor++];}void write(const uint8_t *p,size_t n){out.assign(p,p+n);}void setSDA(int){}void setSCL(int){}void begin(int){}void onReceive(void(*)(int)){}void onRequest(void(*)()){} };
inline FakeWire Wire;
