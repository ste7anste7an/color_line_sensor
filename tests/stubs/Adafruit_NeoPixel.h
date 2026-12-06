#pragma once
#include <Arduino.h>
#include <cassert>
#define NEO_GRB 0
#define NEO_KHZ800 0
struct Adafruit_NeoPixel {int shown=0,color=3;Adafruit_NeoPixel(int,int,int){}void setPixelColor(int,uint8_t r,uint8_t g,uint8_t b){assert((r==0||r==255)&&(g==0||g==255)&&(b==0||b==255));assert((r!=0)+(g!=0)+(b!=0)<=1);color=r?0:g?1:b?2:3;}void show(){shown++;}void begin(){}void clear(){color=3;}};
