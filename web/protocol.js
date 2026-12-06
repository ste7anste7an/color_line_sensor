export const labels=['Unknown','Black','White','Red','Green','Blue','Yellow','Cyan','Magenta','Orange'];
export const defaults=()=>Uint8Array.from([2,0,0,0,255,184,11,4,1,0,3,100,20,180,30,255,232,3,184,11]);
export function decodePacket(bytes){
  if(!(bytes instanceof Uint8Array)||bytes.length!==32)throw Error('Expected a 32-byte sensor frame');
  const v=new DataView(bytes.buffer,bytes.byteOffset,bytes.byteLength);
  return {mode:bytes[0],flags:bytes[1],sequence:v.getUint16(2,true),raw:Array.from({length:4},(_,i)=>v.getUint16(4+i*2,true)),
    rgb:Array.from({length:4},(_,i)=>Array.from(bytes.slice(12+i*3,15+i*3))),labels:Array.from(bytes.slice(24,28)),position:v.getInt16(28,true),mask:bytes[30],phase:bytes[31]};
}
export function decodeStatus(bytes){
  if(!(bytes instanceof Uint8Array)||bytes.length!==16)throw Error('Expected a 16-byte status');
  const v=new DataView(bytes.buffer,bytes.byteOffset,bytes.byteLength);
  return {error:bytes[2],capture:bytes[3],uptime:v.getUint32(4,true),age:v.getUint32(8,true),duration:v.getUint32(12,true)};
}

export function readTiming(config) {
  if(config.length!==20 || config[0]!==2 || config[1]!==0)throw Error('Unsupported firmware configuration; use the matching 1.1 firmware and dashboard');
  const view=new DataView(config.buffer,config.byteOffset,config.byteLength);
  return {settle:view.getUint16(5,true),measure:view.getUint16(16,true),offDelay:view.getUint16(18,true)};
}
export function writeTiming(config,{settle,measure,offDelay}) {
  readTiming(config);
  for(const [name,value,min]of [['settle',settle,500],['measure',measure,100],['offDelay',offDelay,100]])
    if(!Number.isInteger(value)||value<min||value>50000)throw Error(`${name}: enter ${min}–50000 µs`);
  const next=config.slice(),view=new DataView(next.buffer);
  view.setUint16(5,settle,true);view.setUint16(16,measure,true);view.setUint16(18,offDelay,true);
  return next;
}

export function decodeWords(bytes,count) {
  if(!(bytes instanceof Uint8Array)||bytes.length!==count*2)throw Error(`Expected ${count} ADC words`);
  const view=new DataView(bytes.buffer,bytes.byteOffset,bytes.byteLength);
  return Array.from({length:count},(_,i)=>view.getUint16(i*2,true));
}
export function analyzeOptics(bytes) {
  const words=decodeWords(bytes,24),on=words.slice(0,12),off=words.slice(12);
  const delta=on.map((v,i)=>v-off[i]);
  const positive=delta.filter(v=>v>8).length,negative=delta.filter(v=>v< -8).length;
  const active=positive+negative;
  const polarity=positive>=3&&positive/active>=0.75?'rising':negative>=3&&negative/active>=0.75?'falling':active>=3?'mixed':'weak';
  return {on,off,delta,polarity,saturated:on.some(v=>v>=4091)||off.some(v=>v>=4091)};
}

export function decodeFixedCalibration(bytes) {
  if(!(bytes instanceof Uint8Array)||bytes.length!==24||bytes[0]!==1)throw Error('Invalid fixed calibration status');
  const view=new DataView(bytes.buffer,bytes.byteOffset,bytes.byteLength);
  return {color:bytes[1],mask:bytes[2],active:Boolean(bytes[3]),result:bytes[4],readyMask:bytes[5],count:view.getUint16(6,true),
    minimum:Array.from({length:4},(_,i)=>view.getInt16(8+i*2,true)),maximum:Array.from({length:4},(_,i)=>view.getInt16(16+i*2,true))};
}

export function scaleSpectrum(spectrum,calibration) {
  const values=decodeWords(spectrum,12),refs=decodeWords(calibration,24);
  return values.map((v,j)=>{
    const low=refs[j],high=refs[j+12];
    if(high<=low)throw Error('RGB references are invalid; capture black and white first');
    return v<=low?0:v>=high?255:Math.floor((v-low)*255/(high-low));
  });
}
export function makeColorSample(frames,black=20,margin=30) {
  if(frames.length<16||frames.some(f=>f.length!==12))throw Error('Collect 16 complete RGB scans first');
  const sample=new Uint8Array(12);
  for(let sensor=0;sensor<4;sensor++){
    const mean=[0,1,2].map(c=>Math.round(frames.reduce((sum,f)=>sum+f[sensor*3+c],0)/frames.length));
    const high=Math.max(...mean),low=Math.min(...mean);
    if(high<=black||high-low<=margin)throw Error(`S${sensor+1}: sample is too dark or neutral; use black/white calibration for those surfaces`);
    for(let c=0;c<3;c++)sample[sensor*3+c]=Math.floor(mean[c]*255/high);
  }
  return sample;
}
