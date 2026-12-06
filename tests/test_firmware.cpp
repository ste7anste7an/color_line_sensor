#include <cassert>
#include <iostream>
#include "../src/main.cpp"
#include "color_sample_fixture.h"
uint32_t fakeMicros=0;
int surfacePercent=100,channelPercent[3]={100,100,100};bool falling=false;
int analogRead(int pin){
  int dark=falling?4000:100;
  if(pixels.color==3)return dark;
  int response=((pin+1)*200)*(pixels.color+1)*surfacePercent/100*channelPercent[pixels.color]/100;
  return falling?dark-response:dark+response;
}
void USART1Stream::begin(uint32_t){}
int USART1Stream::available(){return 0;}
int USART1Stream::read(){return -1;}
int USART1Stream::peek(){return -1;}
void USART1Stream::flush(){}
size_t USART1Stream::write(uint8_t){return 1;}
size_t USART1Stream::write(const uint8_t*,size_t n){return n;}
void phaseSample(){
  assert(pulseStage==SETTLING);
  fakeMicros=phaseStart+Color::get16(cfg+5)+300;
  sampleSensors();assert(pulseStage==MEASURING);
  for(int i=1;i<cfg[7];i++)sampleSensors();
  fakeMicros+=Color::get16(cfg+16);sampleSensors();
  assert(pulseStage==OFF_DELAY && pixels.color==3 && phase==3);
  fakeMicros+=Color::get16(cfg+18)+299;sampleSensors();
  assert(pulseStage==OFF_DELAY && pixels.color==3);
  fakeMicros++;
  for(int i=0;i<cfg[7];i++)sampleSensors();
  assert(pulseStage==SETTLING && pixels.color==scanColor);
}
uRemoteArg numeric(const char *value){uRemoteArg a;a.length=strlen(value);memcpy(a.data,value,a.length);return a;}
int main(){
  memcpy(cfg,DEFAULTS,20);clearCalibration();restart();
  int shows=pixels.shown;
  for(int n=0;n<4;n++)phaseSample();
  assert(sequence==4 && pixels.shown==shows+8 && pixels.color==0);
  assert(raw[0]==300 && raw[3]==900 && !(valid&2));
  uint8_t next[20];memcpy(next,cfg,20);next[2]=1;assert(applyConfig(next));
  uint16_t seq=sequence;
  // Red/off and green/off are not a complete RGB result.
  phaseSample();phaseSample();
  assert(sequence==seq && !(valid&2));
  phaseSample();assert(sequence==uint16_t(seq+1) && (valid&2));
  assert(completedScan[0]==200 && completedScan[1]==400 && completedScan[2]==600);
  for(int i=0;i<4;i++)assert(labels[i]==Color::UNKNOWN);
  uint8_t previous[12];memcpy(previous,rgb,12);phaseSample();phaseSample();
  assert(memcmp(rgb,previous,12)==0 && completedScan[0]==200);
  refreshSnapshot();selectedRegister=0;i2cRead();assert(Wire.out.size()==32);
  assert(Color::get16(Wire.out.data()+2)==sequence);
  // Every discovery index resolves to the specified signature.
  uRemoteResponse count;execute("ncmd",nullptr,0,count);assert(count.number==30);
  for(unsigned i=0;i<COMMAND_COUNT;i++){auto arg=numeric(std::to_string(i).c_str());uRemoteResponse r;execute("cmd",&arg,1,r);assert(!r.error && r.text==COMMANDS[i]);}
  for(const char *bad:{"30","255","-1","x","1x"}){auto a=numeric(bad);uRemoteResponse r;execute("cmd",&a,1,r);assert(r.error);}
  uRemoteResponse missing;execute("cmd",nullptr,0,missing);assert(missing.error);
  auto modeArg=numeric("2");uRemoteResponse badMode;execute("set_mode",&modeArg,1,badMode);assert(badMode.error && cfg[2]==1);
  // Calibration owns a complete scan and rejects concurrent configuration writes.
  surfacePercent=1;
  assert(startCapture(1));assert(!applyConfig(next)&&lastError==2);
  for(int i=0;i<15*3;i++)phaseSample();assert(capture==1 && captureCount==15 && !calFlags);
  for(int i=0;i<3;i++)phaseSample();assert(!capture && (calFlags&1) && captureResult==2);
  assert(blackRef[0]==2 && blackRef[11]==24);
  surfacePercent=10;assert(startCapture(2));
  for(int i=0;i<16*3;i++)phaseSample();
  assert(calFlags==3 && captureResult==2 && whiteRef[0]==20 && whiteRef[11]==240);
  for(int i=0;i<4;i++)assert(labels[i]==Color::WHITE && rgb[i*3]==255);
  assert(completedLight[0]==120 && completedDark[0]==100);
  // Low-amplitude colored response becomes red after per-channel calibration.
  surfacePercent=1;channelPercent[0]=1000;
  for(int i=0;i<3;i++)phaseSample();
  for(int i=0;i<4;i++)assert(labels[i]==Color::RED && rgb[i*3]==255 && rgb[i*3+1]==0);
  channelPercent[0]=100;
  uint16_t savedWhite[12];memcpy(savedWhite,whiteRef,sizeof(savedWhite));assert(startCapture(2));
  for(int i=0;i<16*3;i++)phaseSample();
  assert(captureResult==3 && lastError==5 && memcmp(savedWhite,whiteRef,sizeof(savedWhite))==0);
  surfacePercent=100;
  assert(!startCapture(3));
  // Mutations are deferred out of the I2C interrupt callback.
  Wire.in={0x11,0};Wire.cursor=0;i2cReceive(2);assert(cfg[2]==1);processI2c();assert(cfg[2]==0);
  next[2]=1;Color::put16(next+16,2000);Color::put16(next+18,5000);
  assert(applyConfig(next));assert(calFlags==0);
  // Fractional brightness and old configuration schemas cannot reintroduce PWM.
  next[4]=80;assert(!applyConfig(next));next[4]=255;
  next[0]=1;assert(!applyConfig(next));next[0]=2;
  Color::put16(next+16,99);assert(!applyConfig(next));Color::put16(next+16,2000);
  Color::put16(next+18,99);assert(!applyConfig(next));Color::put16(next+18,5000);
  assert(applyConfig(next));phaseSample();assert(pixels.color==1);
  // Measurements really span the requested window and support >255 ADC sets.
  restart();fakeMicros=phaseStart+Color::get16(cfg+5)+299;sampleSensors();assert(pulseStage==SETTLING);
  fakeMicros++;sampleSensors();
  for(int n=0;n<300;n++)sampleSensors();
  assert(pulseStage==MEASURING && pixels.color==0 && sampleCount==301);
  fakeMicros+=1999;sampleSensors();assert(pulseStage==MEASURING);
  fakeMicros++;sampleSensors();assert(pulseStage==OFF_DELAY && pixels.color==3);
  assert(illuminated[0]==300 && illuminated[3]==900);
  // New persistence records contain all timing bytes and a checksum.
  uint8_t stored[STORE_SIZE];encodeStore(stored);
  assert(STORE_SIZE==210 && memcmp(stored,"COL4",4)==0);
  assert(Color::get16(stored+4+16)==2000 && Color::get16(stored+4+18)==5000);
  assert(Color::get16(stored+208)==Color::crc16(stored,208));
  // The same weak signals also calibrate when voltage falls with illumination.
  falling=true;surfacePercent=1;memcpy(next,cfg,20);next[9]=1;assert(applyConfig(next));assert(startCapture(1));
  for(int i=0;i<16*3;i++)phaseSample();surfacePercent=10;assert(startCapture(2));
  for(int i=0;i<16*3;i++)phaseSample();
  assert(calFlags==3 && labels[0]==Color::WHITE && whiteRef[0]==20);
  refreshSnapshot();selectedRegister=7;i2cRead();assert(Wire.out.size()==24 && Color::get16(Wire.out.data())==3980);
  selectedRegister=9;i2cRead();assert(Wire.out.size()==4 && Wire.out[1]==16 && Wire.out[3]==2);
  // Fixed-mode line scores use per-detector references with ambient enabled.
  memcpy(next,cfg,20);next[2]=0;next[3]=0;next[10]=Color::BLACK;assert(applyConfig(next));
  phaseSample();
  for(int i=0;i<4;i++)assert(scores[i]==0); // White is not mistaken for black.
  surfacePercent=1;phaseSample();
  for(int i=0;i<4;i++)assert(scores[i]==255);
  assert(raw[3]==3992 && lineMask==15); // Raw voltages keep the original contract.
  refreshSnapshot();selectedRegister=7;i2cRead();assert(Color::get16(Wire.out.data()+18)==3992);
  selectedRegister=8;i2cRead();assert(Color::get16(Wire.out.data()+18)==4000);
  // Absolute (ambient-disabled) references also remain valid in fixed mode.
  memcpy(next,cfg,20);next[8]=0;assert(applyConfig(next));
  for(int i=0;i<12;i++){blackRef[i]=102;whiteRef[i]=120;}calFlags=3;
  falling=false;surfacePercent=1;memcpy(next,cfg,20);next[9]=0;assert(applyConfig(next));
  for(int i=0;i<12;i++){blackRef[i]=(i/3+1)*2+100;whiteRef[i]=(i/3+1)*20+100;}calFlags=3;
  surfacePercent=10;phaseSample();for(int i=0;i<4;i++)assert(scores[i]==0);
  surfacePercent=1;phaseSample();for(int i=0;i<4;i++)assert(scores[i]==255);
  // Sweep calibration uses native on/off ranges, even with wrong initial polarity.
  clearCalibration();memcpy(cfg,DEFAULTS,20);cfg[10]=Color::BLACK;restart();
  const uint16_t whiteOn[4]={400,300,1100,1800},blackOn[4]={2100,1700,2900,3300};
  auto fixture=[&](int which){
    for(int k=0;k<4;k++) {
      illuminated[k]=which==-2?blackOn[k]:(which==k?blackOn[k]:whiteOn[k]);
      ambient[k]=4095;raw[k]=illuminated[k];
      int d=cfg[9]?int(ambient[k])-illuminated[k]:int(illuminated[k])-ambient[k];
      scan[k*3+cfg[3]]=d>0?d:0;
    }
    finishFrame();
  };
  assert(fixedSweepAction(1));assert(!startCapture(1)&&lastError==2);
  assert(!applyConfig(cfg)&&lastError==2);assert(!saveSettings()&&lastError==2);
  for(int n=0;n<16;n++)fixture(n%4);
  assert(sweepReadyMask()==15 && !fixedCalMask);
  assert(fixedSweepAction(0) && cfg[9]==1 && fixedCalMask==1 && !calFlags);
  fixture(-1);for(int k=0;k<4;k++)assert(fixedValues[k]==255 && scores[k]==0);
  assert(raw[3]==1800);
  fixture(-2);for(int k=0;k<4;k++)assert(fixedValues[k]==0 && scores[k]==255);
  refreshSnapshot();selectedRegister=10;i2cRead();assert(Wire.out.size()==4 && Wire.out[3]==0);
  selectedRegister=0;i2cRead();assert((Wire.out[1]&128) && Color::get16(Wire.out.data()+10)==3300);
  selectedRegister=11;i2cRead();assert(Wire.out.size()==24 && Wire.out[2]==1 && Wire.out[4]==2);
  // Each sensor records its own endpoints rather than sharing one detector's gain.
  assert(fixedMin[0]==-3695 && fixedMax[0]==-1995);
  assert(fixedMin[9]==-2295 && fixedMax[9]==-795);
  int16_t originalMin[12],originalMax[12];memcpy(originalMin,fixedMin,sizeof(fixedMin));memcpy(originalMax,fixedMax,sizeof(fixedMax));
  assert(fixedSweepAction(1));for(int n=0;n<16;n++)fixture(-1);
  assert(!fixedSweepAction(0)&&sweepResult==3&&fixedCalMask==1);
  assert(memcmp(originalMin,fixedMin,sizeof(fixedMin))==0);
  // A stuck channel rejects the entire candidate; cancel also preserves it.
  assert(fixedSweepAction(1));for(int n=0;n<16;n++)fixture(n%3);
  assert(sweepReadyMask()==7 && !fixedSweepAction(0));
  assert(memcmp(originalMax,fixedMax,sizeof(fixedMax))==0);
  assert(fixedSweepAction(1));fixture(-2);assert(fixedSweepAction(2)&&sweepResult==4);
  assert(memcmp(originalMin,fixedMin,sizeof(fixedMin))==0);
  // Another illumination has an independent profile; mode changes preserve both.
  memcpy(next,cfg,20);next[3]=1;assert(applyConfig(next));assert(fixedCalMask==1);
  assert(fixedSweepAction(1));for(int n=0;n<16;n++)fixture(n%4);assert(fixedSweepAction(0)&&fixedCalMask==3);
  fixture(-1);for(int k=0;k<4;k++)assert(fixedValues[k]==255);
  memcpy(next,cfg,20);next[2]=1;assert(applyConfig(next));assert(!fixedSweepAction(1));
  // New records round-trip signed bounds; legacy COL2 data migrate without fixed profiles.
  uint8_t record[STORE_SIZE];encodeStore(record);clearCalibration();assert(!fixedCalMask);
  assert(decodeStore(record)&&fixedCalMask==3 && fixedMin[9]==-2295);
  record[100]^=1;assert(!decodeStore(record));record[100]^=1;
  Color::put16(record+98, uint16_t(-4000));Color::put16(record+208,Color::crc16(record,208));assert(!decodeStore(record));
  uint8_t legacy[76]={0};memcpy(legacy,"COL2",4);memcpy(legacy+4,DEFAULTS,20);legacy[24]=3;
  for(int j=0;j<12;j++)Color::put16(legacy+50+j*2,4095);
  Color::put16(legacy+74,Color::crc16(legacy,74));assert(decodeStore(legacy)&&fixedCalMask==0&&calFlags==3);
  // Regression: measured light orange had only 10–15% green and was called red.
  for(const auto &frame:observedOrange)for(int sensor=0;sensor<4;sensor++)
    assert(Color::classify(frame+sensor*3,20,180,30)==Color::RED);
  assert(setColorSample(Color::ORANGE,referenceOrange));assert(setColorSample(Color::RED,referenceRed));
  for(const auto &frame:observedOrange)for(int sensor=0;sensor<4;sensor++) {
    uint8_t label=Color::classifySamples(frame+sensor*3,20,180,30,colorSamples,colorSampleMask,sensor);
    assert(label==Color::ORANGE);
    assert(Color::matchSample(frame+sensor*3,Color::RED,colorSamples,colorSampleMask,sensor,label)==0);
    assert(Color::matchSample(frame+sensor*3,Color::ORANGE,colorSamples,colorSampleMask,sensor,label)>240);
  }
  for(const auto &frame:observedRed)for(int sensor=0;sensor<4;sensor++)
    assert(Color::classifySamples(frame+sensor*3,20,180,30,colorSamples,colorSampleMask,sensor)==Color::RED);
  const uint8_t greenSample[3]={0,255,0},blueSample[3]={0,0,255},yellowSample[3]={255,255,0};
  assert(Color::classifySamples(greenSample,20,180,30,colorSamples,colorSampleMask,0)==Color::GREEN);
  assert(Color::classifySamples(blueSample,20,180,30,colorSamples,colorSampleMask,0)==Color::BLUE);
  assert(Color::classifySamples(yellowSample,20,180,30,colorSamples,colorSampleMask,0)==Color::YELLOW);
  uint8_t maskBefore=colorSampleMask;assert(!setColorSample(Color::YELLOW,referenceOrange)&&lastError==7&&colorSampleMask==maskBefore);
  uint8_t badColor[12]={0};assert(!setColorSample(Color::GREEN,badColor));
  uint8_t colorRecord[STORE_SIZE];encodeStore(colorRecord);clearCalibration();assert(!colorSampleMask);
  assert(decodeStore(colorRecord)&&colorSampleMask==65&&memcmp(colorSamples[6],referenceOrange,12)==0);
  uint8_t legacy3[124];memcpy(legacy3,colorRecord,124);memcpy(legacy3,"COL3",4);Color::put16(legacy3+122,Color::crc16(legacy3,122));
  assert(decodeStore(legacy3)&&colorSampleMask==0&&calFlags==3);
  assert(setColorSample(Color::ORANGE,referenceOrange));refreshSnapshot();selectedRegister=0x26;i2cRead();
  assert(Wire.out.size()==13&&Wire.out[0]==1&&Wire.out[1]==255);
  uRemoteArg orangeArg=numeric("9");uRemoteResponse colorReply;execute("get_color_sample",&orangeArg,1,colorReply);
  assert(!colorReply.error&&colorReply.bytes.size()==13&&colorReply.bytes[0]==1);
  // Changing the RGB black/white scale invalidates all taught material references.
  cfg[2]=1;restart();assert(startCapture(1));
  for(int n=0;n<16*3;n++)phaseSample();assert(captureResult==2&&colorSampleMask==0);
  const uint8_t red[3]={255,0,0},white[3]={255,255,255},black[3]={0,0,0};
  assert(Color::classify(red,20,180,30)==Color::RED);
  assert(Color::classify(white,20,180,30)==Color::WHITE);
  assert(Color::classify(black,20,180,30)==Color::BLACK);
  assert(Color::match(red,Color::RED)==255 && Color::match(white,Color::RED)==0);
  assert(Color::scale(100,100,1000)==0 && Color::scale(1000,100,1000)==255);
  uint8_t strength[4]={255,0,0,0},mask;int16_t pos;
  assert(Color::position(strength,100,pos,mask)&&pos==-1000&&mask==1);
  strength[0]=0;assert(!Color::position(strength,100,pos,mask)&&pos==0&&mask==0);
  strength[1]=strength[2]=255;assert(Color::position(strength,100,pos,mask)&&pos==0&&mask==6);
  assert(Color::crc16((const uint8_t*)"123456789",9)==0x29b1);
  std::cout<<"Firmware full-intensity pulses, timing, scan, discovery, storage and color checks passed\n";
}
