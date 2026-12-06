#pragma once
#include <stdint.h>
#include <stddef.h>

namespace Color {
enum Label { UNKNOWN, BLACK, WHITE, RED, GREEN, BLUE, YELLOW, CYAN, MAGENTA, ORANGE };
static const uint8_t references[10][3] = {
  {0,0,0},{0,0,0},{255,255,255},{255,0,0},{0,255,0},
  {0,0,255},{255,255,0},{0,255,255},{255,0,255},{255,128,0}
};
inline uint16_t get16(const uint8_t *p) { return p[0] | (uint16_t(p[1]) << 8); }
inline void put16(uint8_t *p, uint16_t v) { p[0]=v; p[1]=v>>8; }
inline uint8_t scale(uint16_t v, uint16_t lo, uint16_t hi) {
  if (hi <= lo) return uint32_t(v)*255/4095;
  if (v <= lo) return 0;
  if (v >= hi) return 255;
  return uint32_t(v-lo)*255/(hi-lo);
}
inline uint8_t scaleSigned(int16_t value,int16_t low,int16_t high) {
  if(high<=low)return 0;
  if(value<=low)return 0;
  if(value>=high)return 255;
  return uint32_t(int32_t(value)-low)*255/(int32_t(high)-low);
}
inline uint8_t maximum(const uint8_t *v) { uint8_t m=v[0]; for(int c=1;c<3;c++) if(v[c]>m)m=v[c]; return m; }
inline uint8_t minimum(const uint8_t *v) { uint8_t m=v[0]; for(int c=1;c<3;c++) if(v[c]<m)m=v[c]; return m; }
inline uint8_t match(const uint8_t *v, uint8_t target) {
  uint8_t hi=maximum(v), lo=minimum(v);
  if(target==BLACK) return 255-hi;
  if(target==WHITE) return lo;
  if(target<RED || target>ORANGE || hi==0) return 0;
  uint16_t difference=0;
  for(int c=0;c<3;c++) {
    int d=int(uint16_t(v[c])*255/hi)-references[target][c];
    difference += d<0 ? -d : d;
  }
  // Suppress dark and near-neutral surfaces for a chromatic target.
  uint8_t score=255-difference/3;
  uint8_t saturation=uint16_t(hi-lo)*255/hi;
  return uint32_t(score)*saturation/255;
}
inline uint8_t classify(const uint8_t *v, uint8_t black, uint8_t white, uint8_t margin) {
  uint8_t hi=maximum(v),lo=minimum(v);
  if(hi<=black) return BLACK;
  if(lo>=white && hi-lo<=margin) return WHITE;
  if(hi-lo<=margin) return UNKNOWN;
  // Orange occupies the red/green region below the default yellow boundary.
  if(v[0]==hi && uint16_t(v[2])*100<uint16_t(hi)*35 &&
     uint16_t(v[1])*100>=uint16_t(hi)*20 && uint16_t(v[1])*100<uint16_t(hi)*65)return ORANGE;
  uint8_t mask=0;
  for(int c=0;c<3;c++) if(uint16_t(v[c])*100 >= uint16_t(hi)*65) mask|=1<<c;
  static const uint8_t labels[8]={UNKNOWN,RED,GREEN,YELLOW,BLUE,MAGENTA,CYAN,UNKNOWN};
  return labels[mask];
}
inline void chromaticity(const uint8_t *v,uint8_t *out) {
  uint8_t hi=maximum(v);
  for(int c=0;c<3;c++)out[c]=hi?uint16_t(v[c])*255/hi:0;
}
inline uint16_t distance(const uint8_t *a,const uint8_t *b) {
  uint16_t total=0;for(int c=0;c<3;c++){int d=int(a[c])-b[c];total+=d<0?-d:d;}return total;
}
inline uint8_t classifySamples(const uint8_t *v,uint8_t black,uint8_t white,uint8_t margin,
                              const uint8_t samples[7][12],uint8_t mask,uint8_t sensor) {
  uint8_t base=classify(v,black,white,margin);
  if(!mask || base==BLACK || base==WHITE || maximum(v)-minimum(v)<=margin)return base;
  uint8_t normalized[3];chromaticity(v,normalized);
  uint16_t best=0xffff;uint8_t label=UNKNOWN;bool tie=false;
  for(int color=RED;color<=ORANGE;color++) {
    const uint8_t *reference=mask&(1<<(color-RED))?samples[color-RED]+sensor*3:references[color];
    uint16_t d=distance(normalized,reference);
    if(d<best){best=d;label=color;tie=false;}else if(d==best)tie=true;
  }
  return tie?UNKNOWN:best<=192?label:base;
}
inline uint8_t matchSample(const uint8_t *v,uint8_t target,const uint8_t samples[7][12],uint8_t mask,uint8_t sensor,uint8_t classified) {
  if(target<RED || target>ORANGE || !mask)return match(v,target);
  if(classified!=target)return 0; // Closely spaced taught colors must not match each other's line.
  uint8_t hi=maximum(v);if(!hi)return 0;
  uint8_t normalized[3];chromaticity(v,normalized);
  const uint8_t *reference=mask&(1<<(target-RED))?samples[target-RED]+sensor*3:references[target];
  uint8_t score=255-distance(normalized,reference)/3;
  return uint32_t(score)*(hi-minimum(v))/hi;
}
inline bool position(const uint8_t scores[4], uint8_t threshold, int16_t &pos, uint8_t &mask) {
  static const int16_t weights[4]={-1000,-333,333,1000};
  uint16_t sum=0; int32_t weighted=0; mask=0;
  for(int i=0;i<4;i++) if(scores[i]>threshold) {
    uint8_t w=scores[i]-threshold; mask|=1<<i; sum+=w; weighted+=int32_t(w)*weights[i];
  }
  pos=sum ? weighted/sum : 0;
  return sum!=0;
}
inline uint16_t crc16(const uint8_t *data, size_t n) {
  uint16_t crc=0xffff;
  while(n--) { crc^=uint16_t(*data++)<<8; for(int b=0;b<8;b++) crc=crc&0x8000 ? (crc<<1)^0x1021 : crc<<1; }
  return crc;
}
}
