import {URemoteSerial} from './uremote.js';
import {labels,defaults,decodePacket,decodeStatus,readTiming,writeTiming,decodeWords,analyzeOptics,decodeFixedCalibration,scaleSpectrum,makeColorSample} from './protocol.js';
const $=id=>document.getElementById(id);
const remote=new URemoteSerial();
let connected=false,demo=false,config=defaults(),mode=0,timer,busy=false,operations=Promise.resolve(),rows=[],lastSequence=-1,lastFlags=0,lastCalRefresh=0,prepared=false,firmwareVersion='1.6',teachingColor=false,taughtMask=0,fixedCalState={active:false,mask:0,color:0};
$('fixedCalibrationRows').innerHTML=Array.from({length:4},(_,i)=>`<tr><td>S${i+1}</td><td id="fixedMin${i}">—</td><td id="fixedMax${i}">—</td><td id="fixedRange${i}">—</td><td id="fixedReady${i}">—</td></tr>`).join('');
$('calibrationRows').innerHTML=Array.from({length:12},(_,j)=>`<tr><td>S${Math.floor(j/3)+1} / ${['R','G','B'][j%3]}</td>${['on','off','delta','black','white','range'].map(name=>`<td id="cal${name}${j}">—</td>`).join('')}</tr>`).join('');
const errors=['None','Invalid command or settings','Calibration busy','I²C queue overflow / oversized request','Flash save failed','Calibration range too small; recapture surfaces','No valid saved settings','Color samples overlap; the detectors cannot distinguish these samples reliably'];
const fieldMap={illumination:3,averages:7,ambient:8,invert:9,target:10,threshold:11,black:12,white:13,margin:14,smoothing:15};
$('sensors').innerHTML=Array.from({length:4},(_,i)=>`<article class="sensor"><div class="sensorhead"><strong>S${i+1}</strong><span>PA${i}</span></div><div class="swatch" id="swatch${i}"></div><div class="colorlabel" id="label${i}">Awaiting data</div><div class="raw" id="primary${i}">—</div><small id="primaryUnit${i}">CALIBRATED / 255</small><div class="rgbrow" id="rawRow${i}"><span>Raw ADC</span><b id="raw${i}">—</b></div><div class="meter"><i id="scaledBar${i}" style="width:0"></i></div>${['R','G','B'].map((c,j)=>`<div class="rgbrow"><span>${c}</span><b id="rgb${i}${j}">—</b></div><div class="meter"><i id="bar${i}${j}" style="width:0;background:${['#ff8686','#80e8be','#83afff'][j]}"></i></div>`).join('')}<div class="rgbrow"><span>Match</span><b id="score${i}">—</b></div></article>`).join('');
function notice(text,error=false){$('notice').textContent=text;$('notice').classList.toggle('error',error);}
function selectMode(n){mode=n;$('fixedMode').classList.toggle('active',n===0);$('rgbMode').classList.toggle('active',n===1);$('illumination').disabled=n===1;}
function syncConfig(){for(const [id,index]of Object.entries(fieldMap)){const el=$(id);if(el.type==='checkbox')el.checked=Boolean(config[index]);else el.value=config[index];} const timing=readTiming(config);for(const id of ['settle','measure','offDelay'])$(id).value=timing[id];selectMode(config[2]);}
function setState(){document.querySelectorAll('[data-device]').forEach(b=>b.disabled=!connected||demo||teachingColor||Boolean(lastFlags&16));$('connect').textContent=connected&&!demo?'Disconnect':'Connect sensor';$('connection').textContent=demo?'Demo · simulated':connected?'Connected':'Disconnected';$('demo').textContent=demo?'Stop demo':'Try demo';$('export').disabled=rows.length===0;$('finishFixedCal').disabled=!connected||demo||teachingColor||!fixedCalState.active;$('cancelFixedCal').disabled=!connected||demo||teachingColor||!fixedCalState.active;}
function bytes(reply){if(!(reply[0] instanceof Uint8Array))throw Error('Invalid uRemote reply');return reply[0];}
function queue(fn){const result=operations.then(fn);operations=result.catch(()=>{});return result;}
async function action(fn,message){try{await queue(async()=>{busy=true;try{await fn();}finally{busy=false;}});if(message)notice(message);}catch(e){if(/timed out/.test(e.message)&&connected&&!demo)await close();notice(e.message,true);}}
function readNumber(id,min,max){const input=$(id),n=Number(input.value);if(input.value.trim()===''||!Number.isInteger(n)||n<min||n>max)throw Error(`${input.parentElement.firstChild.textContent.trim()}: enter ${min}–${max}`);return n;}
async function apply(ids){let next=config.slice();next[2]=mode;for(const id of ids){const i=fieldMap[id];next[i]=$(id).type==='checkbox'?Number($(id).checked):readNumber(id,Number($(id).min||0),Number($(id).max||255));}if(ids.includes('ambient')){next=writeTiming(next,{settle:readNumber('settle',500,50000),measure:readNumber('measure',100,50000),offDelay:readNumber('offDelay',100,50000)});}if(next[12]>=next[13])throw Error('Black cutoff must be below white cutoff');await remote.call('set_config',next);config=bytes(await remote.call('get_config'));syncConfig();lastSequence=-1;}
function render(packet,status,score,fixed=new Uint8Array(4)){const p=decodePacket(packet),s=decodeStatus(status);const fresh=Boolean(p.flags&1)&&s.age<1000;const rgbValid=Boolean(p.flags&2)&&fresh;lastFlags=p.flags;setState();const scaledValid=fresh&&!p.mode&&Boolean((p.flags&128)||(p.flags&12)===12);
  for(let i=0;i<4;i++){$('raw'+i).textContent=fresh?p.raw[i]:'—';$('primary'+i).textContent=p.mode?(fresh?p.raw[i]:'—'):(scaledValid?fixed[i]:'—');$('primaryUnit'+i).textContent=p.mode?'ADC / 4095':'CALIBRATED / 255';$('rawRow'+i).style.display=p.mode?'none':'flex';$('scaledBar'+i).style.width=scaledValid?`${fixed[i]/255*100}%`:'0%';$('label'+i).textContent=rgbValid?labels[p.labels[i]]??'Unknown':p.mode?'Scanning…':fresh?(scaledValid?'Fixed light':'Needs calibration'):'Awaiting data';$('swatch'+i).style.background=rgbValid?`rgb(${p.rgb[i].join(',')})`:'#253546';$('score'+i).textContent=fresh?score[i]:'—';for(let c=0;c<3;c++){$(`rgb${i}${c}`).textContent=rgbValid?p.rgb[i][c]:'—';$(`bar${i}${c}`).style.width=rgbValid?`${p.rgb[i][c]/255*100}%`:'0%';}}
  const found=fresh&&Boolean(p.flags&32);$('positionText').textContent=found?`${p.position>0?'+':''}${p.position}`:'No line';$('position').style.left=`${(p.position+1000)/20}%`;$('position').style.opacity=found?'1':'.2';$('lineInfo').textContent=found?`Active detectors: ${[0,1,2,3].filter(i=>p.mask&(1<<i)).map(i=>'S'+(i+1)).join(', ')}`:'Sensor order: PA0 on the left, PA3 on the right.';
  $('sequence').textContent=p.sequence;$('duration').textContent=(s.duration/1000).toFixed(1)+' ms';$('age').textContent=s.age===0xffffffff?'Waiting':s.age+' ms';$('calState').textContent=!p.mode&&(p.flags&128)?'Fixed sweep':(p.flags&12)===12?'Black + white':p.flags&4?'Black only':p.flags&8?'White only':'Uncalibrated';$('modeBadge').textContent=demo?'SIMULATED':!fresh?'WAITING':p.mode?'RGB SCANNING':'FIXED '+['RED','GREEN','BLUE'][config[3]];
  $('footerState').textContent=`${demo?'Demo data · ':''}Firmware ${firmwareVersion} · ${s.error?'Error: '+(errors[s.error]??s.error):'Device ready'}`;
  if(s.error)notice(errors[s.error]??`Device error ${s.error}`,true);
  if(fresh&&p.sequence!==lastSequence){lastSequence=p.sequence;rows.push([new Date().toISOString(),demo?'demo':'device',p.sequence,p.mode,...p.raw,...p.rgb.flat(),...p.labels,...(scaledValid?[...fixed]:['','','','']),p.position,p.mask,p.flags].join(','));if(rows.length>10000)rows.shift();$('export').disabled=false;}
}
async function poll(){if(!connected||busy)return;await action(async()=>{const p=bytes(await remote.call('all')),s=bytes(await remote.call('get_status')),score=bytes(await remote.call('get_scores')),fixed=bytes(await remote.call('get_fixed_values'));render(p,s,score,fixed);if(performance.now()-lastCalRefresh>500)await refreshCalibration();});}
async function refresh(){config=bytes(await remote.call('get_config'));readTiming(config);syncConfig();}
async function close(){clearInterval(timer);connected=false;demo=false;lastFlags=0;prepared=false;fixedCalState.active=false;setState();await remote.disconnect();$('modeBadge').textContent='NO SIGNAL';}
remote.disconnectHandler=()=>{void close().then(()=>notice('Sensor disconnected. Reconnect to resume.',true));};
$('connect').onclick=()=>action(async()=>{if(connected&&!demo){await close();notice('Disconnected');return;}if(demo){clearInterval(timer);connected=false;demo=false;}try{await remote.connect();connected=true;const version=await remote.call('get_version');firmwareVersion=version.join('.');if(version[0]!==1||version[1]<6)throw Error('Taught color recognition requires firmware 1.6 or newer. Flash the updated UF2 first.');await refresh();const uid=bytes(await remote.call('get_uid'));const [count]=await remote.call('ncmd');$('identity').textContent=`Firmware ${firmwareVersion} · ${[...uid].map(x=>x.toString(16).padStart(2,'0')).join('').toUpperCase()} · ${count} commands`;rows=[];lastSequence=-1;setState();await refreshCalibration();timer=setInterval(poll,100);notice('Connected. Settings loaded from the sensor.');}catch(e){await close();throw e;}});
$('fixedMode').onclick=()=>selectMode(0);$('rgbMode').onclick=()=>selectMode(1);
$('applyAcquisition').onclick=()=>action(()=>apply(['illumination']),'Acquisition settings applied');
$('applyLine').onclick=()=>action(()=>apply(['target','threshold','black','white','margin','smoothing']),'Line settings applied');
$('applyTiming').onclick=()=>action(()=>apply(['averages','ambient','invert']),'Optics and timing applied');
for(const [id,cmd,args,message]of [['clearCal','clear_calibration',[],'Calibration cleared'],['save','save_config',[],'Settings and calibration saved to flash'],['load','load_config',[],'Saved configuration loaded'],['defaults','defaults',[],'Factory defaults applied in RAM']]){$(id).onclick=()=>action(async()=>{await remote.call(cmd,...args);if(['clearCal','defaults','load'].includes(id))prepared=false;if(['load','defaults'].includes(id))await refresh();await refreshCalibration();},message);}
async function refreshCalibration(){
  lastFlags=decodePacket(bytes(await remote.call('all'))).flags;setState();
  const refs=decodeWords(bytes(await remote.call('get_calibration')),24),optics=analyzeOptics(bytes(await remote.call('get_optics'))),progress=bytes(await remote.call('get_cal_status'));
  if(progress.length!==4)throw Error('Invalid calibration progress');
  await refreshFixedCalibration();await refreshColorSamples();lastCalRefresh=performance.now();
  for(let j=0;j<12;j++){
    const hasBlack=Boolean(lastFlags&4),hasWhite=Boolean(lastFlags&8),span=refs[j+12]-refs[j];
    for(const [name,value]of Object.entries({on:optics.on[j],off:optics.off[j],delta:optics.delta[j],black:hasBlack?refs[j]:'—',white:hasWhite?refs[j+12]:'—',range:hasBlack&&hasWhite?span:'—'}))$('cal'+name+j).textContent=value;
    $('calrange'+j).classList.toggle('weak',hasBlack&&hasWhite&&span<32);
  }
  $('captureState').textContent=progress[0]?`${progress[1]} / ${progress[2]} scans`:progress[3]===3?'Capture failed':(lastFlags&12)===12?'Calibrated':'Ready';
  $('calGuide').textContent=progress[0]?`Capturing ${progress[0]===1?'black':'white'}: keep all detectors still until ${progress[2]} scans finish.`:progress[3]===3?'Capture failed: inspect the channel ranges and light response below. Adjust polarity or timing, then prepare and retry.':(lastFlags&12)===12?'Black and white captured. Check colors on the track, then save calibration to flash.':lastFlags&4?'Black captured. Place white under all four detectors and click Capture white.':prepared?'Prepared. Place black under all four detectors and click Capture black.':'Place white under all four detectors and click Prepare on white, then capture black followed by white.';
  const wrong=optics.polarity==='falling'?!config[9]:optics.polarity==='rising'?Boolean(config[9]):false;
  $('signalHelp').textContent=optics.polarity==='weak'?'Little on/off response. Increase settling and off delay, check LED direction, detector wiring and working height.':wrong?'Detector polarity appears reversed. Prepare on white will correct it automatically.':optics.polarity==='mixed'?'Mixed channel polarities. Check wiring and give the detectors more time to settle.':`Detected polarity: voltage ${optics.polarity==='falling'?'falls':'rises'} with light. ${optics.saturated?'Some ADC values are saturated; inspect working height and detector circuitry.':(lastFlags&12)!==12?'Capture black and white to scale these responses to RGB 0–255.':'Each channel is scaled using its own black and white reference.'}`;
}
async function freshRgb(){
  const deadline=performance.now()+3000;
  while(performance.now()<deadline){const p=decodePacket(bytes(await remote.call('all')));lastFlags=p.flags;if(p.flags&2)return;await new Promise(resolve=>setTimeout(resolve,20));}
  throw Error('No completed RGB scan. Check sensor communication and timing.');
}
$('prepareCal').onclick=()=>action(async()=>{
  const next=config.slice();next[2]=1;await remote.call('set_config',next);await remote.call('clear_calibration');await refresh();await freshRgb();
  const optics=analyzeOptics(bytes(await remote.call('get_optics')));
  if(!['rising','falling'].includes(optics.polarity)){await refreshCalibration();throw Error('No consistent light response on white. Check diagnostics below; increase settling/off delay or check detector wiring.');}
  const corrected=config.slice();corrected[9]=Number(optics.polarity==='falling');await remote.call('set_config',corrected);await refresh();lastFlags=0;await freshRgb();prepared=true;await refreshCalibration();
},'RGB calibration prepared; polarity checked. Place black under all detectors and click Capture black.');
for(const [id,kind]of [['captureBlack',1],['captureWhite',2]])$(id).onclick=()=>action(async()=>{
  if(config[2]!==1)throw Error('Click Prepare on white first to enable RGB scanning.');
  if(kind===2&&!(lastFlags&4))throw Error('Capture black first, then capture white.');
  await remote.call('calibrate',kind);lastFlags|=16;setState();await refreshCalibration();
},'Capture started. Keep all detectors still while 16 complete scans are averaged.');
$('saveCalibration').onclick=()=>action(async()=>{if((lastFlags&12)!==12)throw Error('Capture both black and white before saving calibration.');await remote.call('save_config');await refreshCalibration();},'Settings and RGB calibration saved to non-volatile flash.');
async function refreshFixedCalibration(){
  fixedCalState=decodeFixedCalibration(bytes(await remote.call('get_fixed_cal')));const c=fixedCalState;
  const valid=Boolean(c.mask&(1<<c.color));
  $('fixedCaptureState').textContent=c.active?`${c.count} samples` : c.result===3?'Sweep failed':valid?'Calibrated':'Not calibrated';
  for(let i=0;i<4;i++){
    const available=c.count>0||valid,range=c.maximum[i]-c.minimum[i];
    $('fixedMin'+i).textContent=available?c.minimum[i]:'—';$('fixedMax'+i).textContent=available?c.maximum[i]:'—';$('fixedRange'+i).textContent=available?range:'—';
    $('fixedReady'+i).textContent=c.active?(c.readyMask&(1<<i)?'Range recorded':'Move across line'):valid?'Profile stored':'—';
    $('fixedRange'+i).classList.toggle('weak',available&&range<=8);
  }
  $('fixedGuide').textContent=c.active?(c.readyMask===15?'All four ranges recorded. Continue for another pass or click Finish sweep.':'Keep sweeping across the line and white background until every detector records a range.'):
    c.result===3?'Sweep rejected: every detector needs more than 8 counts of range and at least 16 samples, with a consistent light response. The previous calibration is retained.':
    c.result===4?'Sweep cancelled; the previous profile is retained.':valid?`${['Red','Green','Blue'][c.color]} profile ready. Black is 0, white is 255. Save to flash to keep it after power-off.`:
    'Start a sweep and move each detector across the line. Profiles are independent for red, green and blue; each detector must see both surfaces.';
  setState();
}
$('startFixedCal').onclick=()=>action(async()=>{
  const next=config.slice();next[2]=0;next[3]=readNumber('illumination',0,2);next[10]=1;
  await remote.call('set_config',next);await refresh();await remote.call('calibrate_fixed',1);lastFlags|=16;fixedCalState.active=true;setState();await refreshFixedCalibration();
},'Sweep started in fixed mode with BLACK target. Move every detector across the line and white, then finish.');
$('finishFixedCal').onclick=()=>action(async()=>{
  try{await remote.call('calibrate_fixed',0);}finally{await refresh();lastFlags=decodePacket(bytes(await remote.call('all'))).flags;await refreshFixedCalibration();}
},'Sweep calibration applied in RAM; polarity detected automatically. Save to flash when satisfied.');
$('cancelFixedCal').onclick=()=>action(async()=>{await remote.call('calibrate_fixed',2);lastFlags=decodePacket(bytes(await remote.call('all'))).flags;await refreshFixedCalibration();},'Sweep cancelled; previous profile retained.');
$('saveFixedCal').onclick=()=>action(async()=>{if(!(fixedCalState.mask&(1<<config[3])))throw Error('Finish a valid sweep for the selected color first.');await remote.call('save_config');await refreshFixedCalibration();},'Fixed profiles and settings saved to non-volatile flash.');
async function refreshColorSamples(){
  const data=bytes(await remote.call('get_color_mask'));if(data.length!==1)throw Error('Invalid color sample mask');taughtMask=data[0];
  const names=labels.slice(3).filter((_,i)=>taughtMask&(1<<i));
  $('taughtColors').textContent='Taught colors: '+(names.join(', ')||'none');$('colorSampleState').textContent=names.length?`${names.length} colors taught`:'No samples taught';
}
$('teachColor').onclick=()=>action(async()=>{
  const label=readNumber('sampleLabel',3,9);teachingColor=true;setState();
  try{
    if(config[2]!==1){await remote.call('set_mode',1);await refresh();}
    const beforeConfig=bytes(await remote.call('get_config')),references=bytes(await remote.call('get_calibration'));
    const frames=[];let previous=-1;const deadline=performance.now()+15000;
    while(frames.length<16&&performance.now()<deadline){
      const first=decodePacket(bytes(await remote.call('all')));
      if((first.flags&12)!==12)throw Error('Capture RGB black and white references first');
      if(first.mode!==1)throw Error('RGB mode changed during teaching; retry');
      if((first.flags&2)&&first.sequence!==previous){
        const spectral=bytes(await remote.call('get_spectral')),after=decodePacket(bytes(await remote.call('all')));
        if(after.sequence===first.sequence){frames.push(scaleSpectrum(spectral,references));previous=first.sequence;$('colorSampleGuide').textContent=`Teaching ${labels[label]}: ${frames.length} / 16 scans. Keep all detectors still.`;}
      }
      if(frames.length<16)await new Promise(resolve=>setTimeout(resolve,20));
    }
    const currentConfig=bytes(await remote.call('get_config')),currentReferences=bytes(await remote.call('get_calibration'));
    if(!beforeConfig.every((v,i)=>currentConfig[i]===v)||!references.every((v,i)=>currentReferences[i]===v))throw Error('Settings or RGB calibration changed during capture; retry');
    const sample=makeColorSample(frames,config[12],config[14]);await remote.call('set_color_sample',label,sample);await refreshColorSamples();
    $('colorSampleGuide').textContent=`${labels[label]} taught for all four detectors. Test recognition, teach other similar materials if needed, then save to flash.`;
  }finally{teachingColor=false;setState();}
},'Color sample taught in RAM. Save color samples to flash to retain it.');
$('clearColorSamples').onclick=()=>action(async()=>{await remote.call('clear_color_samples');await refreshColorSamples();$('colorSampleGuide').textContent='Taught samples cleared in RAM; standard color rules are active.';},'Taught color samples cleared');
$('saveColorSamples').onclick=()=>action(async()=>{if(!taughtMask)throw Error('Teach a color sample first');await remote.call('save_config');},'Color samples and settings saved to non-volatile flash.');
$('export').onclick=()=>{const header=['time','source','sequence','mode',...Array.from({length:4},(_,i)=>'adc'+i),...Array.from({length:4},(_,i)=>['r','g','b'].map(c=>c+i)).flat(),...Array.from({length:4},(_,i)=>'label'+i),...Array.from({length:4},(_,i)=>'scaled'+i),'position','mask','flags'];const blob=new Blob([[header.join(','),...rows].join('\n')],{type:'text/csv'}),url=URL.createObjectURL(blob),a=document.createElement('a');a.href=url;a.download='color-sensor.csv';a.click();setTimeout(()=>URL.revokeObjectURL(url),1000);};
let demoSeq=0;
function demoFrame(){const p=new Uint8Array(32),v=new DataView(p.buffer),s=new Uint8Array(16),sv=new DataView(s.buffer);p[0]=1;p[1]=47;v.setUint16(2,++demoSeq,true);const pos=Math.round(Math.sin(demoSeq/15)*700);const values=[[30,34,35],[220,30,25],[240,45,25],[22,25,25]];for(let i=0;i<4;i++){v.setUint16(4+i*2,300+i*750,true);p.set(values[i],12+i*3);p[24+i]=[1,3,3,1][i];}v.setInt16(28,pos,true);p[30]=6;sv.setUint32(8,3,true);sv.setUint32(12,14000,true);render(p,s,Uint8Array.from([20,230,240,15]));}
$('demo').onclick=()=>action(async()=>{if(demo){await close();notice('Demo stopped');return;}if(connected)await close();demo=true;connected=true;rows=[];demoSeq=0;config=defaults();config[2]=1;syncConfig();setState();$('identity').textContent='Simulated sensor · no hardware commands are sent';notice('Demo: simulated measurements. Connect a sensor for real readings and controls.');demoFrame();timer=setInterval(demoFrame,100);});
syncConfig();setState();
