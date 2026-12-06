#pragma once
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <string>
struct String : std::string { using std::string::string; String(const std::string &s):std::string(s){} String(unsigned n):std::string(std::to_string(n)){} void toLowerCase(){for(char &c:*this)if(c>='A'&&c<='Z')c+=32;} };
#define PA0 0
#define PA1 1
#define PA2 2
#define PA3 3
#define PB6 6
#define PB7 7
#define PB11 11
#define INPUT_ANALOG 1
extern uint32_t fakeMicros;
inline uint32_t micros(){return fakeMicros;}
inline uint32_t millis(){return fakeMicros/1000;}
inline void delay(int n){fakeMicros+=n*1000;}
inline void pinMode(int,int){}
inline void analogReadResolution(int){}
inline void noInterrupts(){}
inline void interrupts(){}
int analogRead(int);
struct Stream {virtual int available(){return 0;}virtual int read(){return -1;}virtual int peek(){return -1;}virtual void flush(){}virtual size_t write(uint8_t){return 1;}virtual size_t write(const uint8_t*,size_t n){return n;}void begin(int){}};
inline Stream Serial;
#include <algorithm>
#include <stdio.h>
using std::min;
inline char *ltoa(long n,char *s,int){snprintf(s,16,"%ld",n);return s;}
inline char *ultoa(unsigned long n,char *s,int){snprintf(s,16,"%lu",n);return s;}
