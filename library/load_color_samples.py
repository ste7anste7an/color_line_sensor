"""Load recorded RGB color references only when the sensor calibration still matches."""
import argparse
import json
import struct
from uremote import uRemote


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('references',help='e.g. diagnostics/color-sample-references.json')
    parser.add_argument('--port',required=True)
    parser.add_argument('--save',action='store_true',help='Explicitly save profiles and settings to flash')
    args=parser.parse_args()
    with open(args.references)as f:document=json.load(f)
    profiles={int(k):bytes(v)for k,v in document['profiles'].items()}
    for label,values in profiles.items():
        if label not in range(3,10)or len(values)!=12:raise ValueError('Invalid color sample file')
        for i in range(4):
            v=values[i*3:i*3+3]
            if max(v)!=255 or max(v)-min(v)<=8:raise ValueError('Invalid normalized RGB sample')
    with uRemote(args.port)as remote:
        major,minor=remote.call('get_version')
        if major!=1 or minor<6:raise RuntimeError('Flash firmware 1.6 or newer first')
        packet=remote.call('all')
        if packet[1]&16 or packet[1]&12!=12:raise RuntimeError('Finish calibration and load valid RGB black/white references first')
        if list(struct.unpack('<24H',remote.call('get_calibration')))!=document['rgb_calibration']:
            raise RuntimeError('RGB calibration differs from the recording. Teach the colors again using the dashboard.')
        # Check every candidate against the full final model before applying changes.
        complete={}
        for label in range(3,10):
            stored=remote.call('get_color_sample',label)
            if stored[0]:complete[label]=stored[1:]
        # Refuse transient collisions with existing classes before making any write.
        for label,a in profiles.items():
            for other,b in complete.items():
                if other==label:continue
                if any(sum(abs(a[i*3+c]-b[i*3+c])for c in range(3))<=8 for i in range(4)):
                    raise RuntimeError('An existing taught class overlaps a new sample. Clear taught colors first, then retry.')
        complete.update(profiles)
        for label,a in complete.items():
            for other,b in complete.items():
                if other<=label:continue
                for i in range(4):
                    if sum(abs(a[i*3+c]-b[i*3+c])for c in range(3))<=8:
                        raise RuntimeError(f'Color samples {label} and {other} overlap on detector S{i+1}; teach them again')
        for label,values in profiles.items():
            remote.call('set_color_sample',label,values)
            print('Loaded color label',label)
        if args.save:
            remote.call('save_config');print('Saved profiles and settings to flash')
        else:print('Applied in RAM only; use Save color samples to flash in the dashboard to persist')


if __name__=='__main__':main()
