#!/usr/bin/env python3
"""Analyze timestamped GPIO readbacks and matched-state heap samples from a board fault run.

Input is JSONL, containing `led`, `sample`, `phase_start` and `line` events.
GPIO evidence is internal digitalRead(), not an external voltage measurement.
"""
import argparse
import json
from pathlib import Path
import re
import statistics


def _slope(points):
    xmean=statistics.mean(x for x,_ in points)
    ymean=statistics.mean(y for _,y in points)
    denominator=sum((x-xmean)**2 for x,_ in points)
    return sum((x-xmean)*(y-ymean) for x,y in points)/denominator if denominator else 0


def _trend(points):
    values=[value for _,value in points]
    width=min(3,len(values))
    delta=statistics.median(values[-width:])-statistics.median(values[:width])
    # Fit per matched recovery, not global injection ID (fault frequencies differ).
    ordinal=list(enumerate(values,1))
    slope=_slope(ordinal)
    recent=ordinal[len(ordinal)//2:]
    recent_values=[value for _,value in recent]
    recent_width=min(3,len(recent_values))
    recent_delta=statistics.median(recent_values[-recent_width:])-statistics.median(recent_values[:recent_width])
    recent_slope=_slope(recent)
    return {'points':len(points),'start_median_bytes':statistics.median(values[:width]),
            'end_median_bytes':statistics.median(values[-width:]),'end_minus_start_bytes':delta,
            'bytes_per_matched_recovery':round(slope,3),
            'suspected_continuous_loss':len(points)>=4 and delta<=-512 and slope<=-16,
            'recent_points':len(recent),'recent_end_minus_start_bytes':recent_delta,
            'recent_bytes_per_matched_recovery':round(recent_slope,3),
            'recent_suspected_continuous_loss':len(recent)>=4 and recent_delta<=-512 and recent_slope<=-16}


def analyze_events(events):
    events=list(events)
    samples=[row for row in events if row.get('kind')=='sample']
    if any(not 0<=row['largest']<=row['free'] or not 0<=row.get('frag',0)<=100 for row in samples):
        raise ValueError('Invalid heap telemetry: largest block must fit free heap and fragmentation must be 0..100')
    leds=sorted((row for row in events if row.get('kind')=='led'),key=lambda row:row['at'])
    startups=sum('Starting wake-up' in row.get('line','') for row in events if row.get('kind')=='line')
    multiple_boots=startups>1
    if multiple_boots:leds=[]  # millis() epochs cannot be merged into valid GPIO intervals.
    reset_lines=[row['line'] for row in events if row.get('kind')=='line' and
                 re.search(r'(?:Soft WDT reset|Exception \(|wdt reset)',row.get('line',''),re.I)]
    end=max([row['at'] for row in samples+leds] or [0])
    edges=[]
    previous=None
    for row in leds:
        if previous is not None and row['level']!=previous['level']:edges.append(row)
        previous=row
    intervals={0:[],1:[]}
    short_violations=[]
    for first,second in zip(edges,edges[1:]):
        state=first['state']
        if state not in intervals:continue
        between=[row for row in leds if first['at']<row['at']<=second['at']]
        if all(row['state']==state for row in between):
            interval=second['at']-first['at']
            intervals[state].append(interval)
            expected,tolerance=(1000,100) if state==0 else (300,60)
            if interval<expected-tolerance:
                short_violations.append({'start':first['at'],'end':second['at'],'state':state,'interval_ms':interval,'expected_ms':expected,'tolerance_ms':tolerance,'kind':'too_fast'})
    segments=[]
    for row in leds:
        if not segments or segments[-1]['state']!=row['state']:
            if segments:segments[-1]['end']=row['at']
            segments.append({'start':row['at'],'end':end,'state':row['state']})
    violations=[]
    for segment in segments:
        if segment['state'] not in (0,1):continue
        expected=1000 if segment['state']==0 else 300
        tolerance=100 if segment['state']==0 else 60
        anchors=[segment['start']]+[row['at'] for row in edges if segment['start']<row['at']<segment['end']]+[segment['end']]
        maximum=max((b-a for a,b in zip(anchors,anchors[1:])),default=0)
        if maximum>expected+tolerance:
            violations.append({**segment,'max_gap_ms':maximum,'expected_ms':expected,'tolerance_ms':tolerance})
    violations.extend(short_violations)
    def interval_report(state):
        values=intervals[state]
        return {'interval_count':len(values),'min_interval_ms':min(values) if values else None,
                'median_interval_ms':statistics.median(values) if values else None,
                'max_interval_ms':max(values) if values else None}
    attempts=[]
    pending=None
    for row in events:
        match=re.fullmatch(r'D ATTEMPT (\d+) (BEGIN|END) (\d+)',row.get('line',''))
        if not match:continue
        at,action,value=int(match[1]),match[2],int(match[3])
        if action=='BEGIN':pending={'begin':at,'phase':row.get('phase'),'tcp_blackhole':bool(value)}
        elif pending:
            length=at-pending['begin']
            if length>=800:
                count=sum(pending['begin']<edge['at']<at and edge['state']==1 for edge in edges)
                attempts.append({**pending,'end':at,'duration_ms':length,'connected':bool(value),
                                 'edges':count,'sufficient_edges':count>=2})
            pending=None
    if multiple_boots:attempts=[]
    cycle_types={}
    cycle_started={}
    last_subscription=-1
    settled={}
    for row in events:
        if 'MQTT subscriptions submitted at ' in row.get('line',''):last_subscription=row['host_s']
        match=re.fullmatch(r'soak_(\d+)_(closed|silent|wifi)',row.get('phase',''))
        if match and row.get('kind')=='phase_start':
            cycle_types[int(match[1])]=match[2]
            cycle_started[int(match[1])]=row['host_s']
        match=re.fullmatch(r'soak_(\d+)_settle',row.get('phase',''))
        if match and row.get('kind')=='sample' and row.get('online')==1 and row.get('wifi')==3 and row.get('query')==1 and row.get('candidates')==1 and last_subscription>=cycle_started.get(int(match[1]),float('inf')):
            settled.setdefault(int(match[1]),[]).append(row)
    if multiple_boots:settled={}
    groups={}
    cycle_points=[]
    for cycle,rows in sorted(settled.items()):
        # Last two readings of the same post-recovery settling window.
        point={'cycle':cycle,'type':cycle_types.get(cycle,'unknown'),
               'free':statistics.median(row['free'] for row in rows[-2:]),
               'largest':statistics.median(row['largest'] for row in rows[-2:]),
               'host_s':rows[-1]['host_s']}
        cycle_points.append(point);groups.setdefault(point['type'],[]).append(point)
    trends={key:{metric:_trend([(point['cycle'],point[metric]) for point in points]) for metric in ('free','largest')} for key,points in groups.items()}
    drops=max((row.get('drops',0) for row in samples),default=0)
    suspected=any(t['suspected_continuous_loss'] or t['recent_suspected_continuous_loss'] for group in trends.values() for t in group.values())
    expected_types=set(cycle_types.values())
    insufficient_types=sorted(kind for kind in expected_types if kind not in trends or any(t['points']<4 for t in trends[kind].values()))
    sufficient=bool(expected_types) and not insufficient_types
    result={'sample_count':len(samples),'startup_count':startups,'reset_lines':reset_lines,
            'observed_seconds':round(max((row.get('host_s',0) for row in samples),default=0)-min((row.get('host_s',0) for row in samples),default=0),3),
            'led':{'status':'not_evaluable_multiple_boots' if multiple_boots else 'evaluated','offline':interval_report(0),'connecting':interval_report(1),'edge_count':None if multiple_boots else len(edges),
                   'capture_drops':drops,'violations':violations},
            'blocking_attempts':{'checked':len(attempts),'missing_edges':sum(not row['sufficient_edges'] for row in attempts),'attempts':attempts},
            'heap':{'minimum_sampled_free_bytes':min((row['free'] for row in samples),default=None),
                    'minimum_timer_sampled_free_bytes':min((row.get('minimum',row['free']) for row in samples),default=None),
                    'maximum_sampled_free_bytes':max((row['free'] for row in samples),default=None),
                    'minimum_largest_block_bytes':min((row['largest'] for row in samples),default=None),
                    'maximum_fragmentation_percent':max((row.get('frag',0) for row in samples),default=None),
                    'matched_cycle_points':cycle_points,'matched_trends':trends,'expected_types':sorted(expected_types),'insufficient_types':insufficient_types,'status':'not_evaluable_multiple_boots' if multiple_boots else 'evaluated',
                    'trend_rule':'At least 4 matched cycles; first/last 3 medians decrease >=512 bytes and fitted slope <=-16 bytes per matched recovery flags suspected loss in either whole or recent half window.'},
            'checks':{'no_reboots':startups==1 and not reset_lines,'complete_gpio_capture':False if drops else None if multiple_boots else bool(leds),
                      'gpio_within_tolerance':None if multiple_boots else not violations,'timer_edges_during_blocking_attempts':None if multiple_boots else bool(attempts) and all(row['sufficient_edges'] for row in attempts),
                      'no_suspected_heap_loss':None if multiple_boots else False if suspected else True if sufficient else None}}
    return result


def load_events(path):
    text=Path(path).read_text()
    lines=text.splitlines()
    rows=[]
    for index,line in enumerate(lines):
        if not line.strip():continue
        try:rows.append(json.loads(line))
        except json.JSONDecodeError:
            if index!=len(lines)-1 or text.endswith('\n'):raise
            # A running producer can leave its final line incomplete during a snapshot.
    return rows


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--events',type=Path,required=True)
    parser.add_argument('--output',type=Path,required=True)
    args=parser.parse_args()
    report=analyze_events(load_events(args.events))
    args.output.parent.mkdir(parents=True,exist_ok=True)
    args.output.write_text(json.dumps(report,indent=2)+'\n')
    print(json.dumps({key:report[key] for key in ('sample_count','startup_count','observed_seconds','checks')},indent=2))


if __name__=='__main__':main()
