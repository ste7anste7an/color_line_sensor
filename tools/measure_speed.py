"""Measure complete-frame periods over USB, preserving configuration/calibration."""
import argparse,json,statistics,struct,sys,time
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'library'))
from uremote import uRemote


def main():
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('--port',default='/dev/cu.usbmodem3101');p.add_argument('--seconds',type=float,default=6)
    args=p.parse_args();output=Path('diagnostics/detection-speed.json')
    report={'stages':[]}
    with uRemote(args.port)as r:
        original=bytes(r.call('get_config'));rgb=bytes(r.call('get_calibration'));fixed=bytes(r.call('get_fixed_cal'));packet=r.call('all')
        report.update(firmware=r.call('get_version'),config=list(original),rgb_reference_flags=packet[1]&12,fixed_mask=fixed[2])
        if packet[1]&16:raise RuntimeError('Calibration is active; finish or cancel it before timing modes')
        try:
            for mode,name in [(0,'fixed'),(1,'rgb')]:
                c=bytearray(original);c[2]=mode;r.call('set_config',bytes(c));time.sleep(.3)
                rows=[];last=None;start=time.monotonic();start_packet=r.call('all');start_time=time.monotonic();start_seq=struct.unpack_from('<H',start_packet,2)[0]
                while time.monotonic()-start<args.seconds:
                    first=r.call('all');status=r.call('get_status');second=r.call('all')
                    seq=struct.unpack_from('<H',first,2)[0]
                    if seq==struct.unpack_from('<H',second,2)[0] and seq!=last and first[1]&1:
                        rows.append({'t':time.monotonic()-start,'sequence':seq,'cycle_us':struct.unpack_from('<I',status,12)[0]});last=seq
                    time.sleep(.003)
                end_packet=r.call('all');end_time=time.monotonic();end_seq=struct.unpack_from('<H',end_packet,2)[0]
                cycles=[row['cycle_us']for row in rows]
                result={'mode':name,'unique_frames_sampled':len(rows),'mean_us':round(statistics.mean(cycles),2),'minimum_us':min(cycles),'maximum_us':max(cycles),'median_us':statistics.median(cycles),'stddev_us':round(statistics.pstdev(cycles),2),
                    'wall_mean_us':round((end_time-start_time)*1e6/((end_seq-start_seq)&65535),2),'rows':rows}
                report['stages'].append(result);output.write_text(json.dumps(report,indent=2)+'\n')
                print(name,json.dumps({k:v for k,v in result.items()if k!='rows'}),flush=True)
            report['usb_roundtrip_ms']={}
            for command in ['get_fixed_values','all']:
                samples=[]
                for i in range(30):
                    start=time.perf_counter();r.call(command);samples.append((time.perf_counter()-start)*1000);time.sleep(.005)
                report['usb_roundtrip_ms'][command]={'minimum':round(min(samples),3),'mean':round(statistics.mean(samples),3),'maximum':round(max(samples),3)}
            print('USB round trips',report['usb_roundtrip_ms'],flush=True)
        finally:
            r.call('set_config',original)
            report['config_restored']=bytes(r.call('get_config'))==original
            report['rgb_preserved']=bytes(r.call('get_calibration'))==rgb
            report['fixed_preserved']=bytes(r.call('get_fixed_cal'))==fixed
            output.write_text(json.dumps(report,indent=2)+'\n')
            print('Preservation',report['config_restored'],report['rgb_preserved'],report['fixed_preserved'],flush=True)


if __name__=='__main__':main()
