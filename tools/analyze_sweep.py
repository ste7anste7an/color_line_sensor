"""Analyze recorded on/off ADC scans; calibration estimates are offline only."""
import argparse,csv,json,statistics
from pathlib import Path


def percentile(values,p):
    values=sorted(values);index=(len(values)-1)*p;lower=int(index);upper=min(lower+1,len(values)-1)
    return values[lower]+(values[upper]-values[lower])*(index-lower)


def runs(rows,active):
    out=[];start=None
    for i,state in enumerate(active+[False]):
        if state and start is None:start=i
        if not state and start is not None:
            if i-start>=3:out.append({'start_s':round(rows[start]['t'],2),'end_s':round(rows[i-1]['t'],2),'samples':i-start})
            start=None
    return out


def analyze(path):
    report=json.loads(path.read_text());stage=report['stages'][0];rows=stage['rows']
    # Use the falling-polarity response evidenced by higher dark than light ADC.
    response=[[max(0,row['optics'][12+j]-row['optics'][j]) for j in range(12)]for row in rows]
    black=[percentile([r[j] for r in response],.05)for j in range(12)]
    white=[percentile([r[j] for r in response],.95)for j in range(12)]
    normalized=[[max(0,min(255,round((r[j]-black[j])*255/(white[j]-black[j])))) if white[j]>black[j] else 0 for j in range(12)]for r in response]
    channels={}
    for i in range(4):
        score=[255-max(r[i*3:i*3+3])for r in normalized]
        channels['S'+str(i+1)]={'blue_adc_range':[min(row['raw'][i]for row in rows),max(row['raw'][i]for row in rows)],
            'estimated_black_rgb_response':[round(v,1)for v in black[i*3:i*3+3]],
            'estimated_white_rgb_response':[round(v,1)for v in white[i*3:i*3+3]],
            'response_spans':[round(white[j]-black[j],1)for j in range(i*3,i*3+3)],
            'estimated_black_score_range':[min(score),max(score)],
            'crossings':runs(rows,[v>100 for v in score]),
            'device_active_fraction':round(sum(bool(row['mask']&(1<<i))for row in rows)/len(rows),3)}
    result={'source':str(path),'firmware':report['firmware'],'samples':len(rows),'duration_s':round(rows[-1]['t']-rows[0]['t'],2),
        'calibration_method':'OFFLINE ONLY: per-channel 5th/95th percentiles of falling-polarity on/off response; unverified as absolute black/white standards',
        'channels':channels,'settings_restored':report['restored'],'calibration_preserved':report['calibration_preserved']}
    output=path.with_name(path.stem+'-analysis.json');output.write_text(json.dumps(result,indent=2)+'\n')
    with path.with_name(path.stem+'-response.csv').open('w')as f:
        writer=csv.writer(f);writer.writerow(['time_s',*[f'S{i+1}_{c}_response'for i in range(4)for c in 'RGB'],*[f'S{i+1}_estimated_black_score'for i in range(4)]])
        for row,raw,rgb in zip(rows,response,normalized):writer.writerow([row['t'],*raw,*[255-max(rgb[i*3:i*3+3])for i in range(4)]])
    print(json.dumps(result,indent=2))


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('recording',type=Path);analyze(p.parse_args().recording)
