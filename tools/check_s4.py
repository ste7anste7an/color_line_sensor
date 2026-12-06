"""Compare four detector channels on a user-confirmed surface; preserve settings/calibration."""
import argparse,json,statistics,struct,sys,time
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'library'))
from uremote import uRemote


def stats(values):
    return {'min':min(values),'max':max(values),'mean':round(statistics.mean(values),2),'stddev':round(statistics.pstdev(values),2)}


def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--surface',required=True)
    p.add_argument('--seconds',type=float,default=5)
    p.add_argument('--rgb-only',action='store_true')
    p.add_argument('--correct-polarity-black',action='store_true',help='Temporarily select falling polarity and a black target; requires no active calibration')
    p.add_argument('--port',default='/dev/cu.usbmodem3101')
    args=p.parse_args()
    path=Path('diagnostics')/('s4-'+args.surface+'.json')
    with uRemote(args.port) as r:
        original=bytes(r.call('get_config'));cal=bytes(r.call('get_calibration'));flags=r.call('all')[1]&12
        report={'surface':args.surface,'firmware':r.call('get_version'),'original_config':list(original),'original_reference_flags':flags,'calibration':list(struct.unpack('<24H',cal)),'stages':[]}
        if args.correct_polarity_black and flags:
            raise RuntimeError('Refusing polarity change: active calibration would be cleared')
        try:
            stages=[('rgb',1,0)] if args.rgb_only else [('rgb',1,0),('red',0,0),('green',0,1),('blue',0,2)]
            for name,mode,color in stages:
                config=bytearray(original);config[2]=mode;config[3]=color
                if args.correct_polarity_black:config[9]=1;config[10]=1
                r.call('set_config',bytes(config));time.sleep(.2)
                rows=[];start=time.monotonic()
                while time.monotonic()-start<args.seconds:
                    packet=r.call('all')
                    if packet[1]&1:
                        row={'t':time.monotonic()-start,'seq':struct.unpack_from('<H',packet,2)[0],'flags':packet[1],'raw':struct.unpack_from('<4H',packet,4),'rgb':list(packet[12:24]),'labels':list(packet[24:28]),'mask':packet[30],'scores':list(r.call('get_scores'))}
                        if mode:
                            row['optics']=struct.unpack('<24H',r.call('get_optics'))
                            row['spectral']=struct.unpack('<12H',r.call('get_spectral'))
                        rows.append(row)
                    time.sleep(.03)
                result={}
                for i in range(4):
                    channel={'raw':stats([v['raw'][i] for v in rows]),'score':stats([v['scores'][i] for v in rows]),'active_fraction':round(sum(bool(v['mask']&(1<<i)) for v in rows)/len(rows),3)}
                    if mode:
                        channel['rgb_mean']=[round(statistics.mean(v['rgb'][i*3+c] for v in rows),1) for c in range(3)]
                        channel['response_mean']=[round(statistics.mean(v['spectral'][i*3+c] for v in rows),1) for c in range(3)]
                        channel['on_mean']=[round(statistics.mean(v['optics'][i*3+c] for v in rows),1) for c in range(3)]
                        channel['off_mean']=[round(statistics.mean(v['optics'][12+i*3+c] for v in rows),1) for c in range(3)]
                    result['S'+str(i+1)]=channel
                report['stages'].append({'name':name,'config':list(config),'summary':result,'rows':rows})
                path.write_text(json.dumps(report,indent=2)+'\n')
                print(name,json.dumps(result),flush=True)
        finally:
            r.call('set_config',original)
            report['restored']=bytes(r.call('get_config'))==original
            report['calibration_preserved']=bytes(r.call('get_calibration'))==cal and (r.call('all')[1]&12)==flags
            path.write_text(json.dumps(report,indent=2)+'\n')
            print('Restored:',report['restored'],'Calibration preserved:',report['calibration_preserved'],flush=True)


if __name__=='__main__':main()
