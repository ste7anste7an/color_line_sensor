import test from 'node:test';
import assert from 'node:assert/strict';
import {readFile} from 'node:fs/promises';
import {URemoteSerial} from '../web/uremote.js';
import {defaults,readTiming} from '../web/protocol.js';

test('dashboard applies pulse timing controls with full-intensity configuration',async()=>{
  const elements=new Map();
  function parse(html){for(const match of html.matchAll(/<[^>]+\bid="([^"]+)"[^>]*>/g)){
    const tag=match[0],id=match[1],attribute=name=>tag.match(new RegExp(`\\b${name}="([^"]*)"`))?.[1]??'';
    let value=attribute('value');
    elements.set(id,{id,get value(){return value;},set value(v){value=String(v);},type:attribute('type'),min:attribute('min'),max:attribute('max'),checked:false,disabled:false,style:{},textContent:'',classList:{toggle(){}},parentElement:{firstChild:{textContent:id}},set innerHTML(html){parse(html);},device:tag.includes('data-device')});
  }}
  parse(await readFile(new URL('../web/index.html',import.meta.url),'utf8'));
  const get=id=>{assert(elements.has(id),`Missing element ${id}`);return elements.get(id);};
  const oldSetInterval=globalThis.setInterval,oldClearInterval=globalThis.clearInterval;let pollCallback;
  globalThis.setInterval=fn=>{pollCallback=fn;return 1;};globalThis.clearInterval=()=>{};
  const oldDocument=globalThis.document,oldConnect=URemoteSerial.prototype.connect,oldDisconnect=URemoteSerial.prototype.disconnect,oldCall=URemoteSerial.prototype.call;
  let config=defaults(),writes=[],calFlags=0,saves=0,fixedMask=0,fixedActive=false,fixedResult=0,colorMask=0,taughtSample=null,sampleSequence=0;
  globalThis.document={getElementById:get,querySelectorAll:()=>[...elements.values()].filter(e=>e.device)};
  URemoteSerial.prototype.connect=async()=>{};URemoteSerial.prototype.disconnect=async()=>{};
  URemoteSerial.prototype.call=async function(cmd,...args){
    if(cmd==='get_config')return [config.slice()];
    if(cmd==='get_color_mask')return [Uint8Array.of(colorMask)];
    if(cmd==='set_color_sample'){colorMask|=1<<(args[0]-3);taughtSample=args[1];return [true];}
    if(cmd==='clear_color_samples'){colorMask=0;return [true];}
    if(cmd==='get_spectral'){const b=new Uint8Array(24),v=new DataView(b.buffer);for(let i=0;i<4;i++){v.setUint16(i*6,65,true);v.setUint16(i*6+2,18,true);v.setUint16(i*6+4,10,true);}return [b];}
    if(cmd==='get_uid')return [new Uint8Array(12)];
    if(cmd==='ncmd')return [30];
    if(cmd==='get_version')return [1,6];
    if(cmd==='get_calibration'){const words=new Uint16Array(24);words.fill(10,0,12);words.fill(100,12);return [new Uint8Array(words.buffer)];}
    if(cmd==='clear_calibration'){calFlags=0;fixedMask=0;return [true];}
    if(cmd==='calibrate'){calFlags|=args[0]===1?4:8;return [true];}
    if(cmd==='save_config'){saves++;return [true];}
    if(cmd==='get_optics'){const words=new Uint16Array(24);words.fill(100,0,12);words.fill(200,12);return [new Uint8Array(words.buffer)];}
    if(cmd==='get_cal_status')return [Uint8Array.from([0,0,16,0])];
    if(cmd==='set_mode'){config[2]=args[0];return [true];}
    if(cmd==='set_config'){config=args[0].slice();writes.push(config);return [true];}
    if(cmd==='all'){sampleSequence++;const packet=new Uint8Array(32);packet[0]=config[2];new DataView(packet.buffer).setUint16(2,Math.floor(sampleSequence/3),true);packet[1]=3|calFlags|(fixedActive?16:0)|(fixedMask&(1<<config[3])?128:0);return [packet];}
    if(cmd==='get_status')return [new Uint8Array(16)];
    if(cmd==='get_scores')return [new Uint8Array(4)];
    if(cmd==='get_fixed_values')return [Uint8Array.from([0,85,170,255])];
    if(cmd==='calibrate_fixed'){
      if(args[0]===1){fixedActive=true;fixedResult=1;}
      else if(args[0]===0){fixedActive=false;fixedMask|=1<<config[3];fixedResult=2;config[9]=1;}
      else{fixedActive=false;fixedResult=4;}
      return [true];
    }
    if(cmd==='get_fixed_cal'){
      const b=new Uint8Array(24),v=new DataView(b.buffer);b.set([1,config[3],fixedMask,Number(fixedActive),fixedResult,15]);v.setUint16(6,128,true);
      for(let i=0;i<4;i++){v.setInt16(8+i*2,-3000+i*100,true);v.setInt16(16+i*2,-500+i*100,true);}return [b];
    }
    return [true];
  };
  let connected=false;
  try{
    await import('../web/app.js');
    assert.equal(get('measure').value,'1000');assert.equal(get('offDelay').value,'3000');
    assert(!elements.has('brightness'));
    await get('connect').onclick();connected=true;
    get('settle').value=1200;get('measure').value=700;get('offDelay').value=4000;
    await get('applyTiming').onclick();
    assert.equal(writes.length,1);
    assert.deepEqual(readTiming(writes[0]),{settle:1200,measure:700,offDelay:4000});
    assert.equal(writes[0][4],255);
    get('measure').value=99;await get('applyTiming').onclick();
    assert.equal(writes.length,1);assert.match(get('notice').textContent,/100–50000/);
    // Preparation switches to RGB and detects a falling-voltage detector.
    await get('prepareCal').onclick();assert.equal(config[2],1);assert.equal(config[9],1);
    assert.match(get('notice').textContent,/polarity checked/);
    await get('captureWhite').onclick();assert.match(get('notice').textContent,/Capture black first/);
    await get('captureBlack').onclick();assert.match(get('calGuide').textContent,/Black captured/);
    await get('captureWhite').onclick();assert.match(get('calGuide').textContent,/Black and white captured/);
    assert.equal(get('calrange0').textContent,90);
    await get('saveCalibration').onclick();assert.equal(saves,1);assert.match(get('notice').textContent,/non-volatile flash/);
    await get('startFixedCal').onclick();assert.equal(config[2],0);assert.equal(config[10],1);assert.equal(fixedActive,true);
    assert.equal(get('finishFixedCal').disabled,false);assert.equal(get('startFixedCal').disabled,true);
    assert.match(get('fixedGuide').textContent,/All four ranges recorded/);
    await get('finishFixedCal').onclick();assert.equal(config[9],1);assert.equal(fixedMask,1);assert.equal(get('finishFixedCal').disabled,true);
    assert.match(get('fixedGuide').textContent,/Black is 0, white is 255/);
    await pollCallback();assert.equal(get('primary3').textContent,255);assert.equal(get('primaryUnit3').textContent,'CALIBRATED / 255');
    await get('saveFixedCal').onclick();assert.equal(saves,2);
    await get('startFixedCal').onclick();await get('cancelFixedCal').onclick();assert.equal(fixedMask,1);
    assert.match(get('fixedGuide').textContent,/cancelled/);
    get('sampleLabel').value=9;await get('teachColor').onclick();
    assert.match(get('notice').textContent,/Color sample taught/);
    assert(taughtSample instanceof Uint8Array&&taughtSample.length===12&&taughtSample[0]===255);
    assert.match(get('taughtColors').textContent,/Orange/);
    await get('saveColorSamples').onclick();assert.equal(saves,3);
    await get('clearColorSamples').onclick();assert.equal(colorMask,0);
  }finally{
    if(connected)await get('connect').onclick();
    URemoteSerial.prototype.connect=oldConnect;URemoteSerial.prototype.disconnect=oldDisconnect;URemoteSerial.prototype.call=oldCall;globalThis.document=oldDocument;globalThis.setInterval=oldSetInterval;globalThis.clearInterval=oldClearInterval;
  }
});
