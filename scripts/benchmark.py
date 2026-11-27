#!/usr/bin/env python3
"""Report measured presentation intervals; never treat them as logic updates."""
import csv,json,math,statistics,sys
rows=list(csv.DictReader(open(sys.argv[1])))
start=float(sys.argv[2]) if len(sys.argv)>2 else 5
end=float(sys.argv[3]) if len(sys.argv)>3 else float('inf')
rows=[r for r in rows if start*60<=int(r['update'])<end*60 and float(r['present_interval_ms'])>0]
if not rows:raise SystemExit('No samples in selected update interval')
x=[float(r['present_interval_ms']) for r in rows];ordered=sorted(x,reverse=True)
slow=ordered[:max(1,math.ceil(len(x)*.01))]
result={'samples':len(x),'first_update':int(rows[0]['update']),'last_update':int(rows[-1]['update']),'average_fps':1000/statistics.mean(x),'mean_frame_ms':statistics.mean(x),'p99_frame_ms':sorted(x)[min(len(x)-1,math.ceil(len(x)*.99)-1)],'one_percent_low_fps':1000/statistics.mean(slow),'worst_frame_ms':max(x),'distinct_update_ids':len(set(r['update'] for r in rows))}
print(json.dumps(result,indent=2))
