"""Collect sensor stability measurements without writing non-volatile storage.

Only mode/color are changed; these preserve calibration. Original configuration
is restored in finally. Timing sweeps are intentionally excluded because the
current device clears reference calibration when timings change.
"""
import argparse
import csv
import json
import statistics
import struct
import sys
import time
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'library'))
from uremote import uRemote


def summary(rows):
    result={}
    for channel in range(4):
        values=[r['raw'][channel] for r in rows]
        window=max(1,len(values)//4)
        result['S'+str(channel+1)]={
            'min':min(values),'max':max(values),'mean':round(statistics.mean(values),1),
            'stddev':round(statistics.pstdev(values),1),
            'start_mean':round(statistics.mean(values[:window]),1),
            'end_mean':round(statistics.mean(values[-window:]),1),
        }
    result['reported_cycle_us']={'min':min(r['cycle_us'] for r in rows),'max':max(r['cycle_us'] for r in rows),'median':statistics.median(r['cycle_us'] for r in rows)}
    duration=rows[-1]['wall_s']-rows[0]['wall_s']
    device_duration=((rows[-1]['uptime_ms']-rows[0]['uptime_ms'])&0xffffffff)/1000
    frames=(rows[-1]['sequence']-rows[0]['sequence'])&65535
    result['wall_seconds']=round(duration,3)
    result['device_seconds']=round(device_duration,3)
    result['completed_frames']=frames
    result['wall_cycle_us']=round(duration*1e6/frames,1) if frames else None
    return result


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--port',default='/dev/cu.usbmodem3101')
    parser.add_argument('--output',default='diagnostics/serial-stability.json')
    args=parser.parse_args()
    report={'port':args.port,'stages':[]}
    output=Path(args.output)
    output.parent.mkdir(parents=True,exist_ok=True)
    with uRemote(args.port) as remote:
        original=bytes(remote.call('get_config'))
        calibration=bytes(remote.call('get_calibration'))
        packet=remote.call('all')
        original_flags=packet[1]&12
        report.update(version=remote.call('get_version'),original_config=list(original),original_calibration=list(struct.unpack('<24H',calibration)))
        try:
            for name,mode,color,seconds,interval in [
                ('fixed_original_fast',original[2],original[3],12,0.02),
                ('fixed_original_slow_poll',original[2],original[3],8,0.5),
                ('rgb_on_off',1,original[3],12,0.05),
                ('fixed_red_after_rgb',0,0,8,0.02),
                ('fixed_green',0,1,6,0.02),
                ('fixed_blue',0,2,6,0.02),
                ('fixed_original_restored',original[2],original[3],8,0.02),
            ]:
                desired=bytearray(original);desired[2]=mode;desired[3]=color
                if bytes(remote.call('get_config'))!=desired:remote.call('set_config',bytes(desired))
                time.sleep(0.25)
                rows=[];start=time.monotonic();deadline=start+seconds
                while time.monotonic()<deadline:
                    packet=remote.call('all');status=remote.call('get_status')
                    row={'wall_s':time.monotonic()-start,'sequence':struct.unpack_from('<H',packet,2)[0],
                        'flags':packet[1],'raw':struct.unpack_from('<4H',packet,4),
                        'position':struct.unpack_from('<h',packet,28)[0],
                        'uptime_ms':struct.unpack_from('<I',status,4)[0],
                        'cycle_us':struct.unpack_from('<I',status,12)[0],'error':status[2]}
                    if mode:
                        row['optics']=struct.unpack('<24H',remote.call('get_optics'))
                        row['spectral']=struct.unpack('<12H',remote.call('get_spectral'))
                    if packet[1]&1:rows.append(row)
                    time.sleep(interval)
                stage={'name':name,'config':list(desired),'samples':rows,'summary':summary(rows)}
                report['stages'].append(stage)
                output.write_text(json.dumps(report,indent=2)+'\n')
                print(name,json.dumps(stage['summary']),flush=True)
        finally:
            remote.call('set_config',original)
            report['restored_config']=list(remote.call('get_config'))
            report['calibration_preserved']=bytes(remote.call('get_calibration'))==calibration and (remote.call('all')[1]&12)==original_flags
            output.write_text(json.dumps(report,indent=2)+'\n')
            print('Original configuration restored; calibration preserved:',report['calibration_preserved'],flush=True)


if __name__=='__main__':main()
