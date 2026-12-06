#include <Arduino.h>
#include <Wire.h>
#include <Adafruit_NeoPixel.h>
#include <uRemote.h>
#include "uart1_driver.h"
#include "color_math.h"
#include "monotonic_clock.h"

// Configuration and packet layouts are shared by all three transports; see README.
static const uint8_t DEFAULTS[20]={2,0,0,0,255,0xb8,0x0b,4,1,0,3,100,20,180,30,255,0xe8,0x03,0xb8,0x0b};
uint8_t cfg[20];
uint16_t blackRef[12]={0},whiteRef[12];
uint8_t calFlags=0, capture=0, lastError=0;
uint8_t colorSampleMask=0,colorSamples[7][12]={};
uint8_t fixedValues[4]={0},fixedCalMask=0;
int16_t fixedMin[12]={0},fixedMax[12];
bool fixedSweeping=false;
int16_t sweepMin[4],sweepMax[4];
uint16_t sweepCount=0;
uint32_t sweepPositive=0,sweepNegative=0;
uint8_t sweepColor=0,sweepResult=0; // 0 idle, 1 collecting, 2 success, 3 failed, 4 cancelled
const uint8_t CALIBRATION_FRAMES=16;
uint8_t captureCount=0,captureResult=0; // 0 idle, 1 pending, 2 success, 3 failed
uint32_t captureSums[12]={0};
uint16_t lightScan[12]={0},darkScan[12]={0},completedLight[12]={0},completedDark[12]={0};
uint16_t raw[4]={0}, scan[12]={0}, completedScan[12]={0}, ambient[4]={0};
uint8_t rgb[12]={0},labels[4]={0},scores[4]={0};
uint8_t phase=0,valid=0,lineMask=0;
int16_t linePosition=0;
uint16_t sequence=0;
uint32_t phaseStart=0,lastFrame=0,frameStart=0,cycleUs=0;
uint32_t sums[4]={0};
uint32_t sampleCount=0,measurementStart=0;
enum PulseStage { SETTLING, MEASURING, OFF_DELAY };
PulseStage pulseStage=SETTLING;
uint8_t scanColor=0;
uint16_t illuminated[4]={0};
bool scanning=false;
const uint8_t adcPins[4]={PA0,PA1,PA2,PA3};
Adafruit_NeoPixel pixels(4,PB11,NEO_GRB+NEO_KHZ800);
USART1Stream SerialA;
void execute(const String&,const uRemoteArg*,uint8_t,uRemoteResponse&);
uRemote uartRemote(SerialA,execute),usbRemote(Serial,execute);

struct Snapshot { uint8_t packet[32],config[20],status[16],spectral[24],score[4],cal[48],optics[48],calStatus[4],fixed[4],fixedCal[24],colorMask,colorSample[7][13]; };
volatile Snapshot snapshots[2];
volatile uint8_t activeSnapshot=0,selectedRegister=0;
uint8_t uid[12];
struct Request { uint8_t length; uint8_t data[21]; };
volatile Request requests[8];
volatile uint8_t head=0,tail=0;
volatile bool queueOverflow=false;

void put32(uint8_t *p,uint32_t n) { for(int i=0;i<4;i++)p[i]=n>>(8*i); }
bool validConfig(const uint8_t *c) {
  uint16_t settle=Color::get16(c+5);
  return c[0]==2 && c[1]==0 && c[2]<=1 && c[3]<=2 && c[4]==255 &&
    settle>=500 && settle<=50000 && c[7]>=1 && c[7]<=32 && c[8]<=1 && c[9]<=1 &&
    c[10]>=1 && c[10]<=9 && c[12]<c[13] && c[15]>=1 &&
    Color::get16(c+16)>=100 && Color::get16(c+16)<=50000 &&
    Color::get16(c+18)>=100 && Color::get16(c+18)<=50000;
}
void illuminate(uint8_t color) {
  for(int i=0;i<4;i++) pixels.setPixelColor(i,
    color==0 ? 255:0, color==1 ? 255:0, color==2 ? 255:0);
  pixels.show();
  phase=color;
  // Start settling after the transmitted frame and allow for the latch interval.
  phaseStart=colorSensorMicros(); sampleCount=0;
  memset(sums,0,sizeof(sums));
}
void restart() {
  valid=0; memset(fixedValues,0,sizeof(fixedValues));memset(rgb,0,sizeof(rgb)); memset(labels,0,sizeof(labels));
  memset(scores,0,sizeof(scores)); lineMask=0; linePosition=0;
  memset(raw,0,sizeof(raw)); memset(scan,0,sizeof(scan)); memset(completedScan,0,sizeof(completedScan));
  memset(completedLight,0,sizeof(completedLight));memset(completedDark,0,sizeof(completedDark));
  scanning=true; scanColor=cfg[2]?0:cfg[3]; pulseStage=SETTLING;
  illuminate(scanColor); frameStart=colorSensorMicros();
}
void clearCalibration() { if(!fixedSweeping){sweepCount=0;sweepResult=0;}colorSampleMask=0;memset(colorSamples,0,sizeof(colorSamples));fixedCalMask=0;for(int j=0;j<12;j++){fixedMin[j]=0;fixedMax[j]=4095;}captureCount=0;captureResult=0;calFlags=0; memset(blackRef,0,sizeof(blackRef)); for(int i=0;i<12;i++)whiteRef[i]=4095; }
bool applyConfig(const uint8_t *c) {
  if(!validConfig(c)) {lastError=1;return false;}
  if(capture||fixedSweeping) {lastError=2;return false;}
  if(c[8]!=cfg[8] || c[9]!=cfg[9] || c[7]!=cfg[7] ||
     memcmp(c+5,cfg+5,2) || memcmp(c+16,cfg+16,4))clearCalibration();
  memcpy(cfg,c,20); lastError=0; restart(); return true;
}

// Reserve the final 4 KiB of the 64 KiB device. Never write option bytes.
const uint32_t SETTINGS_ADDRESS=0x0800F000;
const size_t STORE_SIZE=210;
void encodeStore(uint8_t *b) {
  memset(b,0,STORE_SIZE);memcpy(b,"COL4",4);memcpy(b+4,cfg,20);b[24]=calFlags;b[25]=fixedCalMask;
  for(int i=0;i<12;i++) {
    Color::put16(b+26+i*2,blackRef[i]);Color::put16(b+50+i*2,whiteRef[i]);
    Color::put16(b+74+i*2,uint16_t(fixedMin[i]));Color::put16(b+98+i*2,uint16_t(fixedMax[i]));
  }
  b[122]=colorSampleMask;memcpy(b+124,colorSamples,sizeof(colorSamples));
  Color::put16(b+208,Color::crc16(b,208));
}
bool decodeStore(const uint8_t *b) {
  bool legacy=memcmp(b,"COL2",4)==0,legacy3=memcmp(b,"COL3",4)==0;
  if((!legacy && !legacy3 && memcmp(b,"COL4",4)) ||
     (legacy?Color::get16(b+74)!=Color::crc16(b,74):legacy3?Color::get16(b+122)!=Color::crc16(b,122):Color::get16(b+208)!=Color::crc16(b,208)) ||
     !validConfig(b+4) || b[24]>3 || (!legacy && b[25]>7))return false;
  for(int j=0;j<12;j++) {
    uint16_t lo=Color::get16(b+26+j*2),hi=Color::get16(b+50+j*2);
    if(lo>4095 || hi>4095 || ((b[24]&3)==3 && hi<=lo+8))return false;
    if(!legacy && (b[25]&(1<<(j%3)))) {
      int16_t low=int16_t(Color::get16(b+74+j*2)),high=int16_t(Color::get16(b+98+j*2));
      if(low< -4095 || high>4095 || int32_t(high)-low<=8)return false;
    }
  }
  uint8_t sampleMask=legacy||legacy3?0:b[122];
  if(sampleMask>127 || (sampleMask && b[24]!=3))return false;
  for(int color=0;color<7;color++)if(sampleMask&(1<<color))for(int sensor=0;sensor<4;sensor++) {
    const uint8_t *v=b+124+color*12+sensor*3;
    if(Color::maximum(v)!=255 || Color::maximum(v)-Color::minimum(v)<=8)return false;
  }
  colorSampleMask=sampleMask;
  if(legacy||legacy3)memset(colorSamples,0,sizeof(colorSamples));else memcpy(colorSamples,b+124,sizeof(colorSamples));
  memcpy(cfg,b+4,20);calFlags=b[24];fixedCalMask=legacy?0:b[25];
  for(int j=0;j<12;j++) {
    blackRef[j]=Color::get16(b+26+j*2);whiteRef[j]=Color::get16(b+50+j*2);
    fixedMin[j]=legacy?0:int16_t(Color::get16(b+74+j*2));fixedMax[j]=legacy?4095:int16_t(Color::get16(b+98+j*2));
  }
  return true;
}
bool saveSettings() {
  if(capture||fixedSweeping){lastError=2;return false;}
  uint8_t b[STORE_SIZE]; encodeStore(b);
  if(memcmp((const void*)SETTINGS_ADDRESS,b,STORE_SIZE)==0){lastError=0;return true;}
  // Flash stalls sampling. Invalidate the in-flight scan and restart afterward.
  illuminate(3); // Never leave a full-intensity pulse on during flash programming.
  noInterrupts(); FLASH_Unlock();
  bool ok=FLASH_ErasePage(SETTINGS_ADDRESS)==FLASH_COMPLETE;
  for(size_t i=0;ok && i<STORE_SIZE;i+=2)
    ok=FLASH_ProgramHalfWord(SETTINGS_ADDRESS+i,Color::get16(b+i))==FLASH_COMPLETE;
  FLASH_Lock(); interrupts();
  ok=ok && memcmp((const void*)SETTINGS_ADDRESS,b,STORE_SIZE)==0;
  lastError=ok?0:4; restart(); return ok;
}
bool loadSettings() {
  if(capture||fixedSweeping){lastError=2;return false;}
  uint8_t b[STORE_SIZE]; memcpy(b,(const void*)SETTINGS_ADDRESS,STORE_SIZE);
  if(!decodeStore(b)){lastError=6;return false;}
  sweepCount=0;sweepResult=0;
  captureCount=0;captureResult=0;lastError=0; if(scanning)restart();return true;
}
bool startCapture(uint8_t kind) {
  if(capture||fixedSweeping){lastError=2;return false;}
  if(!cfg[2] || kind<1 || kind>2){lastError=1;return false;}
  capture=kind;captureCount=0;captureResult=1;memset(captureSums,0,sizeof(captureSums));lastError=0;restart();return true;
}
void captureFrame() {
  if(!capture)return;
  for(int i=0;i<12;i++)captureSums[i]+=scan[i];
  if(++captureCount<CALIBRATION_FRAMES)return;
  uint16_t candidate[12];bool ok=true;
  for(int i=0;i<12;i++) {
    candidate[i]=(captureSums[i]+CALIBRATION_FRAMES/2)/CALIBRATION_FRAMES;
    if(capture==1 && (calFlags&2) && candidate[i]+8>=whiteRef[i])ok=false;
    if(capture==2 && candidate[i]<=blackRef[i]+8)ok=false;
  }
  if(ok) {
    memcpy(capture==1?blackRef:whiteRef,candidate,sizeof(candidate));calFlags|=capture==1?1:2;
    colorSampleMask=0;memset(colorSamples,0,sizeof(colorSamples));
    valid=0; // Do not blend the new calibration with the old smoothing state.
  }
  lastError=ok?0:5;captureResult=ok?2:3;capture=0;
}
uint8_t sweepReadyMask() {
  uint8_t mask=0;
  for(int i=0;i<4;i++)if(sweepCount>=16 && int32_t(sweepMax[i])-sweepMin[i]>8)mask|=1<<i;
  return mask;
}
bool fixedSweepAction(uint8_t action) {
  if(action==1) {
    if(capture||fixedSweeping){lastError=2;return false;}
    if(cfg[2]!=0){lastError=1;return false;}
    fixedSweeping=true;sweepColor=cfg[3];sweepResult=1;sweepCount=0;sweepPositive=sweepNegative=0;
    for(int i=0;i<4;i++){sweepMin[i]=4095;sweepMax[i]=-4095;}
    lastError=0;restart();return true;
  }
  if(!fixedSweeping || (action!=0 && action!=2)){lastError=1;return false;}
  if(action==2){fixedSweeping=false;sweepResult=4;lastError=0;return true;}
  bool rising=sweepPositive>=16 && uint64_t(sweepPositive)>=3ULL*sweepNegative;
  bool falling=sweepNegative>=16 && uint64_t(sweepNegative)>=3ULL*sweepPositive;
  if(sweepReadyMask()!=15 || (!rising&&!falling)) {
    fixedSweeping=false;sweepResult=3;lastError=5;return false;
  }
  // Bounds are in native signed ADC response units. Infer polarity from on/off
  // response; black maps to 0 and white to 255 in either detector orientation.
  if(cfg[9]!=uint8_t(falling)){clearCalibration();cfg[9]=falling;}
  for(int i=0;i<4;i++){int j=i*3+cfg[3];fixedMin[j]=sweepMin[i];fixedMax[j]=sweepMax[i];}
  fixedCalMask|=1<<cfg[3];fixedSweeping=false;sweepResult=2;lastError=0;restart();return true;
}
void collectFixedSweep() {
  if(!fixedSweeping)return;
  for(int i=0;i<4;i++) {
    int delta=int(illuminated[i])-int(ambient[i]);
    int16_t value=cfg[8]?delta:illuminated[i];
    if(value<sweepMin[i])sweepMin[i]=value;
    if(value>sweepMax[i])sweepMax[i]=value;
    if(delta>8 && sweepPositive<0x7fffffffUL)sweepPositive++;
    if(delta< -8 && sweepNegative<0x7fffffffUL)sweepNegative++;
  }
  if(sweepCount<65535)sweepCount++;
}
void finishFrame() {
  if(cfg[2])captureFrame();else collectFixedSweep();
  memcpy(completedScan,scan,sizeof(scan));
  memcpy(completedLight,lightScan,sizeof(lightScan));memcpy(completedDark,darkScan,sizeof(darkScan));
  for(int i=0;i<4;i++) {
    if(cfg[2]) {
      for(int c=0;c<3;c++) {
        int j=i*3+c;
        uint8_t value=Color::scale(scan[j],(calFlags&1)?blackRef[j]:0,(calFlags&2)?whiteRef[j]:4095);
        rgb[j]=(valid&2)?(uint32_t(value)*cfg[15]+uint32_t(rgb[j])*(255-cfg[15])+127)/255:value;
      }
      labels[i]=(calFlags&3)==3?Color::classifySamples(rgb+i*3,cfg[12],cfg[13],cfg[14],colorSamples,colorSampleMask,i):Color::UNKNOWN;
      scores[i]=Color::matchSample(rgb+i*3,cfg[10],colorSamples,colorSampleMask,i,labels[i]);
    } else {
      int j=i*3+cfg[3];
      // Use the same response domain as RGB reference calibration. Raw ADC
      // voltages remain unmodified in the public packet.
      uint8_t level;
      if(fixedCalMask&(1<<cfg[3])) {
        int16_t native=cfg[8]?int(illuminated[i])-int(ambient[i]):illuminated[i];
        level=Color::scaleSigned(native,fixedMin[j],fixedMax[j]);
        if(cfg[9])level=255-level;
      } else level=Color::scale(scan[j],(calFlags&1)?blackRef[j]:0,(calFlags&2)?whiteRef[j]:4095);
      fixedValues[i]=level;
      // In fixed mode target BLACK means dark line; every other target means bright line.
      scores[i]=cfg[10]==Color::BLACK?255-level:level;
    }
  }
  bool found=Color::position(scores,cfg[11],linePosition,lineMask);
  valid=1 | (cfg[2]?2:0) | (found?32:0);
  sequence++;cycleUs=colorSensorMicros()-frameStart;frameStart=colorSensorMicros();lastFrame=millis();
}
// Take one set per service call; serial/I2C stay responsive throughout the window.
void accumulateSamples() {
  for(int i=0;i<4;i++) {
    analogRead(adcPins[i]); // discard first conversion after ADC mux switch
    sums[i]+=analogRead(adcPins[i]);
  }
  sampleCount++;
}
void averagedValues(uint16_t *values) {
  for(int i=0;i<4;i++)values[i]=(sums[i]+sampleCount/2)/sampleCount;
}
void sampleSensors() {
  if(pulseStage==SETTLING) {
    if(uint32_t(colorSensorMicros()-phaseStart)<uint32_t(Color::get16(cfg+5))+300)return;
    measurementStart=colorSensorMicros();pulseStage=MEASURING;
  }
  if(pulseStage==MEASURING) {
    accumulateSamples();
    if(sampleCount<cfg[7] || uint32_t(colorSensorMicros()-measurementStart)<Color::get16(cfg+16))return;
    averagedValues(illuminated);
    // End the light pulse immediately after acquiring all four detector values.
    illuminate(3);pulseStage=OFF_DELAY;return;
  }
  // The delay begins after the off frame; allow another 300 us for its latch.
  if(uint32_t(colorSensorMicros()-phaseStart)<uint32_t(Color::get16(cfg+18))+300)return;
  // Both modes measure dark after the off delay. This also lets fixed-mode
  // line scores use the same ambient-corrected references as RGB calibration.
  accumulateSamples();
  if(sampleCount<cfg[7])return;
  averagedValues(ambient);
  for(int i=0;i<4;i++) {
    lightScan[i*3+scanColor]=illuminated[i];darkScan[i*3+scanColor]=ambient[i];
    int32_t v=cfg[9]?4095-illuminated[i]:illuminated[i];
    if(cfg[8])v-=cfg[9]?4095-ambient[i]:ambient[i];
    scan[i*3+scanColor]=v>0?v:0;
  }
  if(!cfg[2]) {
    memcpy(raw,illuminated,sizeof(raw));finishFrame();
  } else {
    if(scanColor==2){memcpy(raw,illuminated,sizeof(raw));finishFrame();}
    scanColor=(scanColor+1)%3;
  }
  pulseStage=SETTLING;illuminate(scanColor);
}
void refreshSnapshot() {
  Snapshot s={};
  s.packet[0]=cfg[2];s.packet[1]=valid | ((calFlags&1)?4:0) | ((calFlags&2)?8:0) | ((capture||fixedSweeping)?16:0) | (lastError?64:0) | ((!cfg[2]&&(fixedCalMask&(1<<cfg[3])))?128:0);
  Color::put16(s.packet+2,sequence);
  for(int i=0;i<4;i++)Color::put16(s.packet+4+i*2,raw[i]);
  memcpy(s.packet+12,rgb,12);memcpy(s.packet+24,labels,4);
  Color::put16(s.packet+28,uint16_t(linePosition));s.packet[30]=lineMask;s.packet[31]=phase;
  memcpy(s.config,cfg,20);s.status[0]=1;s.status[1]=6;s.status[2]=lastError;s.status[3]=fixedSweeping?3:capture;
  put32(s.status+4,millis());put32(s.status+8,(valid&1)?millis()-lastFrame:0xffffffffUL);put32(s.status+12,cycleUs);
  for(int i=0;i<12;i++){Color::put16(s.spectral+i*2,completedScan[i]);Color::put16(s.cal+i*2,blackRef[i]);Color::put16(s.cal+24+i*2,whiteRef[i]);}
  for(int i=0;i<12;i++){Color::put16(s.optics+i*2,completedLight[i]);Color::put16(s.optics+24+i*2,completedDark[i]);}
  s.calStatus[0]=capture;s.calStatus[1]=captureCount;s.calStatus[2]=CALIBRATION_FRAMES;s.calStatus[3]=captureResult;
  s.colorMask=colorSampleMask;
  for(int color=0;color<7;color++) {
    s.colorSample[color][0]=bool(colorSampleMask&(1<<color));
    for(int j=0;j<12;j++)s.colorSample[color][j+1]=colorSamples[color][j];
  }
  memcpy(s.fixed,fixedValues,4);
  s.fixedCal[0]=1;s.fixedCal[1]=cfg[3];s.fixedCal[2]=fixedCalMask;s.fixedCal[3]=fixedSweeping;
  bool currentSweep=sweepColor==cfg[3];
  s.fixedCal[4]=currentSweep?sweepResult:0;s.fixedCal[5]=currentSweep?sweepReadyMask():0;Color::put16(s.fixedCal+6,currentSweep?sweepCount:0);
  for(int i=0;i<4;i++) {
    int j=i*3+cfg[3];
    Color::put16(s.fixedCal+8+i*2,uint16_t(fixedSweeping||(currentSweep&&sweepResult==3)?sweepMin[i]:fixedMin[j]));
    Color::put16(s.fixedCal+16+i*2,uint16_t(fixedSweeping||(currentSweep&&sweepResult==3)?sweepMax[i]:fixedMax[j]));
  }
  memcpy(s.score,scores,4);
  uint8_t next=activeSnapshot^1;
  const uint8_t *src=(const uint8_t*)&s;volatile uint8_t *dest=(volatile uint8_t*)&snapshots[next];
  for(size_t i=0;i<sizeof(s);i++)dest[i]=src[i];
  __asm__ volatile("" ::: "memory");activeSnapshot=next;
}
void i2cReceive(int) {
  uint8_t data[21],n=0;bool tooLong=false;
  while(Wire.available()){uint8_t b=Wire.read();if(n<21)data[n++]=b;else tooLong=true;}
  if(!n)return;
  if(n==1 && (data[0]<=12 || (data[0]>=0x20 && data[0]<=0x26))){selectedRegister=data[0];return;}
  if(tooLong){queueOverflow=true;return;}
  uint8_t next=(head+1)%8;if(next==tail){queueOverflow=true;return;}
  requests[head].length=n;for(int i=0;i<n;i++)requests[head].data[i]=data[i];
  head=next;
}
void i2cRead() {
  uint8_t out[48],n=0;const volatile Snapshot &s=snapshots[activeSnapshot];
  const volatile uint8_t *src=nullptr;
  switch(selectedRegister){
    case 0:src=s.packet;n=32;break;case 1:src=s.config;n=20;break;
    case 2:src=s.status;n=16;break;case 3:src=s.spectral;n=24;break;
    case 4:src=s.score;n=4;break;
    // Calibration is 48 bytes over uRemote; two 24-byte banks over I2C.
    case 5:src=s.cal;n=24;break;case 6:src=s.cal+24;n=24;break;
    case 7:src=s.optics;n=24;break;case 8:src=s.optics+24;n=24;break;
    case 9:src=s.calStatus;n=4;break;
    case 10:src=s.fixed;n=4;break;case 11:src=s.fixedCal;n=24;break;
    case 12:src=&s.colorMask;n=1;break;
    default:if(selectedRegister>=0x20 && selectedRegister<=0x26){src=s.colorSample[selectedRegister-0x20];n=13;}break;
  }
  for(int i=0;i<n;i++)out[i]=src[i];
  Wire.write(out,n);
}
bool setColorSample(uint8_t label,const uint8_t *values) {
  if(label<Color::RED || label>Color::ORANGE || calFlags!=3){lastError=1;return false;}
  for(int sensor=0;sensor<4;sensor++) {
    const uint8_t *v=values+sensor*3;
    if(Color::maximum(v)!=255 || Color::maximum(v)-Color::minimum(v)<=8){lastError=1;return false;}
    for(int color=Color::RED;color<=Color::ORANGE;color++)if(color!=label && (colorSampleMask&(1<<(color-Color::RED)))) {
      if(Color::distance(v,colorSamples[color-Color::RED]+sensor*3)<=8){lastError=7;return false;}
    }
  }
  memcpy(colorSamples[label-Color::RED],values,12);colorSampleMask|=1<<(label-Color::RED);lastError=0;return true;
}
bool mutate(uint8_t command,const uint8_t *data,uint8_t n) {
  if(command==0x18 && n==1)return fixedSweepAction(data[0]);
  if(capture||fixedSweeping){lastError=2;return false;}
  uint8_t next[20];memcpy(next,cfg,20);
  switch(command){
    case 0x10:if(n==20)return applyConfig(data);break;
    case 0x11:if(n==1){next[2]=data[0];return applyConfig(next);}break;
    case 0x12:if(n==1){next[3]=data[0];return applyConfig(next);}break;
    case 0x13:if(n==1)return startCapture(data[0]);break;
    case 0x14:if(!n)return saveSettings();break;
    case 0x15:if(!n)return loadSettings();break;
    case 0x16:if(!n){memcpy(cfg,DEFAULTS,20);clearCalibration();restart();lastError=0;return true;}break;
    case 0x19:if(n==13)return setColorSample(data[0],data+1);break;
    case 0x1A:if(!n){colorSampleMask=0;memset(colorSamples,0,sizeof(colorSamples));lastError=0;return true;}break;
    case 0x17:if(!n){clearCalibration();restart();lastError=0;return true;}break;
  }
  lastError=1;return false;
}
void processI2c() {
  if(queueOverflow){queueOverflow=false;lastError=3;}
  if(tail==head)return;
  Request r;uint8_t t=tail;r.length=requests[t].length;
  for(int i=0;i<r.length;i++)r.data[i]=requests[t].data[i];
  tail=(t+1)%8;
  mutate(r.data[0],r.data+1,r.length-1);
}
bool number(const uRemoteArg &a,uint8_t &out) {
  if(a.type==UREMOTE_TYPE_BOOL && a.length==1 && a.data[0]<=1){out=a.data[0];return true;}
  if(a.type!=UREMOTE_TYPE_NUM || !a.length || a.length>3)return false;
  int v=0;for(int i=0;i<a.length;i++){if(a.data[i]<'0'||a.data[i]>'9')return false;v=v*10+a.data[i]-'0';}
  if(v>255)return false;
  out=v;return true;
}
// Discovery strings include each request argument type in order (no return types).
static const char *const COMMANDS[]={
  "all", "get_config", "get_status", "get_rgb", "get_raw", "get_spectral",
  "get_scores", "get_calibration", "get_uid", "get_version", "test",
  "set_config A", "set_mode N", "set_illumination N", "calibrate N",
  "save_config", "load_config", "defaults", "clear_calibration", "ncmd", "cmd N", "get_optics", "get_cal_status", "calibrate_fixed N", "get_fixed_values", "get_fixed_cal", "set_color_sample N A", "get_color_sample N", "get_color_mask", "clear_color_samples"
};
static const uint8_t COMMAND_COUNT=sizeof(COMMANDS)/sizeof(COMMANDS[0]);
void execute(const String &cmd,const uRemoteArg *args,uint8_t argc,uRemoteResponse &reply) {
  if(cmd=="ncmd" && argc==0){reply.addInt(COMMAND_COUNT);return;}
  if(cmd=="cmd"){
    uint8_t index=0;
    if(argc!=1 || !number(args[0],index) || index>=COMMAND_COUNT){reply.setError("cmd expects index 0..29");return;}
    reply.addString(COMMANDS[index]);return;
  }
  refreshSnapshot();const Snapshot &s=*(const Snapshot*)&snapshots[activeSnapshot];
  if(cmd=="get_color_sample") {
    uint8_t label=0;
    if(argc!=1 || !number(args[0],label) || label<Color::RED || label>Color::ORANGE){reply.setError("Expected color label 3..9");return;}
    reply.addBytes(s.colorSample[label-Color::RED],13);return;
  }
  if(argc==0){
    if(cmd=="get_color_mask"){reply.addBytes(&s.colorMask,1);return;}
    if(cmd=="all"){reply.addBytes(s.packet,32);return;}
    if(cmd=="get_config"){reply.addBytes(cfg,20);return;}
    if(cmd=="get_status"){reply.addBytes(s.status,16);return;}
    if(cmd=="get_rgb"){reply.addBytes(rgb,12);return;}
    if(cmd=="get_raw"){reply.addBytes(s.packet+4,8);return;}
    if(cmd=="get_spectral"){reply.addBytes(s.spectral,24);return;}
    if(cmd=="get_scores"){reply.addBytes(scores,4);return;}
    if(cmd=="get_calibration"){reply.addBytes(s.cal,48);return;}
    if(cmd=="get_optics"){reply.addBytes(s.optics,48);return;}
    if(cmd=="get_cal_status"){reply.addBytes(s.calStatus,4);return;}
    if(cmd=="get_uid"){reply.addBytes(uid,12);return;}
    if(cmd=="get_fixed_values"){reply.addBytes(s.fixed,4);return;}
    if(cmd=="get_fixed_cal"){reply.addBytes(s.fixedCal,24);return;}
    if(cmd=="get_version"){reply.addInt(1);reply.addInt(6);return;}
    if(cmd=="test"){reply.addString("Color Sensor");return;}
  }
  uint8_t op=0,data[20],n=0;
  if(cmd=="set_config" && argc==1 && args[0].type==UREMOTE_TYPE_BYTES && args[0].length==20){op=0x10;n=20;memcpy(data,args[0].data,20);}
  else if(cmd=="set_mode" && argc==1 && number(args[0],data[0])){op=0x11;n=1;}
  else if(cmd=="set_illumination" && argc==1 && number(args[0],data[0])){op=0x12;n=1;}
  else if(cmd=="calibrate" && argc==1 && number(args[0],data[0])){op=0x13;n=1;}
  else if(cmd=="calibrate_fixed" && argc==1 && number(args[0],data[0])){op=0x18;n=1;}
  else if(cmd=="set_color_sample" && argc==2 && number(args[0],data[0]) && args[1].type==UREMOTE_TYPE_BYTES && args[1].length==12){op=0x19;n=13;memcpy(data+1,args[1].data,12);}
  else if(cmd=="clear_color_samples" && !argc)op=0x1A;
  else if(cmd=="save_config" && !argc)op=0x14;
  else if(cmd=="load_config" && !argc)op=0x15;
  else if(cmd=="defaults" && !argc)op=0x16;
  else if(cmd=="clear_calibration" && !argc)op=0x17;
  if(!op){reply.setError("Unknown command or invalid arguments");return;}
  if(!mutate(op,data,n)){reply.setError(String("Command rejected, error ")+String(lastError));return;}
  reply.addBool(true);
}
void setup() {
  memcpy(cfg,DEFAULTS,20);clearCalibration();loadSettings();lastError=0;
  for(int i=0;i<12;i++)uid[i]=*((volatile uint8_t*)0x1FFFF7E8UL+i);
  for(int i=0;i<4;i++)pinMode(adcPins[i],INPUT_ANALOG);
  analogReadResolution(12);pixels.begin();pixels.clear();pixels.show();delay(100);
  Serial.begin(115200);SerialA.begin(115200);
  restart();refreshSnapshot();Wire.setSDA(PB7);Wire.setSCL(PB6);
  Wire.begin(0x33);Wire.onReceive(i2cReceive);Wire.onRequest(i2cRead);
}
void loop() {
  processI2c();sampleSensors();uartRemote.process();sampleSensors();usbRemote.process();sampleSensors();refreshSnapshot();
}
