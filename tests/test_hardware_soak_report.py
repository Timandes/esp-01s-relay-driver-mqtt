"""Protect conclusions against missing LED edges and comparing unlike heap states."""
from pathlib import Path
import sys
import tempfile
import json
import unittest
sys.path.insert(0,str(Path(__file__).parents[1]/'scripts'))
from analyze_hardware_soak import analyze_events, load_events


def led(at,level,state=0):return {'kind':'led','at':at,'level':level,'state':state,'phase':'fault','host_s':at/1000}
def sample(at,free=44000,largest=42000,phase='baseline',**kwargs):
    return {'kind':'sample','at':at,'host_s':at/1000,'phase':phase,'free':free,'largest':largest,'frag':0,'minimum':free,'wifi':3,'online':1,'query':1,'candidates':1,'generation':1,'drops':0,**kwargs}
def line(at,text):return {'kind':'line','line':text,'phase':'mqtt_no_connack','host_s':at/1000}
def cycle_started(i,kind):
    return [{'kind':'phase_start','phase':'soak_%03d_%s'%(i,kind),'host_s':i*10-1},line(i*10000-500,'MQTT subscriptions submitted at %d ms'%(i*10000-500))]


class SoakReportTest(unittest.TestCase):
    def test_incomplete_live_tail_can_be_ignored(self):
        with tempfile.TemporaryDirectory() as tmp:
            p=Path(tmp)/'events.jsonl';p.write_text('{"kind":"sample"}\n{"ki')
            self.assertEqual(load_events(p),[{'kind':'sample'}])

    def test_complete_corrupt_tail_is_an_error(self):
        with tempfile.TemporaryDirectory() as tmp:
            p=Path(tmp)/'events.jsonl';p.write_text('{"kind":"sample"}\nBROKEN\n')
            with self.assertRaises(json.JSONDecodeError):load_events(p)

    def test_offline_edges_preserve_actual_intervals(self):
        r=analyze_events([led(0,1),led(1000,0),led(2000,1),led(3000,0),sample(3500)])
        self.assertEqual(r['led']['offline']['interval_count'],2)
        self.assertEqual(r['led']['offline']['max_interval_ms'],1000)
        self.assertEqual(r['led']['violations'],[])

    def test_a_stalled_gpio_is_not_reported_as_stable(self):
        r=analyze_events([led(0,1),led(1800,0),led(2800,1),sample(3000)])
        self.assertGreater(len(r['led']['violations']),0)
        self.assertEqual(r['led']['offline']['max_interval_ms'],1000)
        # The 1800ms start-to-first-edge stall is found even without an earlier edge.
        self.assertEqual(r['led']['violations'][0]['max_gap_ms'],1800)

    def test_timer_runs_inside_blocking_connect(self):
        r=analyze_events([line(0,'D ATTEMPT 0 BEGIN 0'),led(0,1,1),led(300,0,1),led(600,1,1),led(900,0,1),line(1000,'D ATTEMPT 1000 END 0'),sample(1100)])
        self.assertEqual(r['blocking_attempts']['checked'],1)
        self.assertEqual(r['blocking_attempts']['missing_edges'],0)
        self.assertEqual(r['blocking_attempts']['attempts'][0]['edges'],3)

    def test_no_timer_callback_inside_connect_is_detected(self):
        r=analyze_events([led(0,1,0),line(0,'D ATTEMPT 0 BEGIN 0'),line(1000,'D ATTEMPT 1000 END 0'),led(1001,0,0),sample(1100)])
        self.assertEqual(r['blocking_attempts']['missing_edges'],1)

    def test_flat_matched_heap_ignores_other_states(self):
        events=[sample(0,free=20000,largest=18000,online=0)]
        for i in range(1,7):
            events+=cycle_started(i,'closed')+[sample(i*10000,free=44000,phase='soak_%03d_settle'%i)]
        r=analyze_events(events)
        self.assertEqual(r['heap']['matched_trends']['closed']['free']['end_minus_start_bytes'],0)
        self.assertEqual(r['heap']['matched_trends']['closed']['free']['bytes_per_matched_recovery'],0)
        self.assertEqual(r['heap']['minimum_sampled_free_bytes'],20000)

    def test_linear_heap_loss_is_visible(self):
        events=[]
        for i,free in enumerate([44000,43744,43488,43232,42976,42720],1):
            events+=cycle_started(i,'closed')+[sample(i*10000,free=free,phase='soak_%03d_settle'%i)]
        r=analyze_events(events)['heap']['matched_trends']['closed']['free']
        self.assertEqual(r['end_minus_start_bytes'],-768)
        self.assertEqual(r['bytes_per_matched_recovery'],-256)
        self.assertTrue(r['suspected_continuous_loss'])

    def test_warmup_drop_is_distinguished_from_recent_loss(self):
        events=[]
        for i,free in enumerate([46000,45000,44000,44000,44000,44000,44000,44000],1):
            events+=cycle_started(i,'closed')+[sample(i*10000,free=free,phase='soak_%03d_settle'%i)]
        r=analyze_events(events)['heap']['matched_trends']['closed']['free']
        self.assertEqual(r['end_minus_start_bytes'],-1000)
        self.assertEqual(r['recent_bytes_per_matched_recovery'],0)
        self.assertEqual(r['recent_end_minus_start_bytes'],0)

    def test_fragmentation_does_not_hide_behind_total_free(self):
        events=[]
        for i,largest in enumerate([42000,41744,41488,41232,40976,40720],1):
            events+=cycle_started(i,'silent')+[sample(i*10000,largest=largest,phase='soak_%03d_settle'%i)]
        r=analyze_events(events)['heap']['matched_trends']['silent']
        self.assertFalse(r['free']['suspected_continuous_loss'])
        self.assertTrue(r['largest']['suspected_continuous_loss'])

    def test_one_cycle_cannot_establish_heap_stability(self):
        r=analyze_events([{'kind':'phase_start','phase':'soak_001_closed','host_s':1},line(1500,'MQTT subscriptions submitted at 1500 ms'),sample(2000,phase='soak_001_settle')])
        self.assertIsNone(r['checks']['no_suspected_heap_loss'])

    def test_stale_online_state_is_not_a_recovery_sample(self):
        events=[line(9000,'MQTT subscriptions submitted at 9000 ms'),{'kind':'phase_start','phase':'soak_001_wifi','host_s':10},sample(11000,phase='soak_001_settle')]
        self.assertEqual(analyze_events(events)['heap']['matched_cycle_points'],[])

    def test_too_fast_edges_are_outside_tolerance(self):
        for state,period in [(0,500),(1,100)]:
            with self.subTest(state=state):
                events=[led(0,1,state),led(period,0,state),led(period*2,1,state),led(period*3,0,state),sample(period*4)]
                self.assertFalse(analyze_events(events)['checks']['gpio_within_tolerance'])

    def test_recent_loss_cannot_be_hidden_by_flat_whole_window(self):
        events=[]
        for i,free in enumerate([43000,43000,45000,45000,45000,45000,45000,44500,44000,43500,43000,42500],1):
            events+=cycle_started(i,'closed')+[sample(i*10000,free=free,phase='soak_%03d_settle'%i)]
        r=analyze_events(events)
        self.assertTrue(r['heap']['matched_trends']['closed']['free']['recent_suspected_continuous_loss'])
        self.assertFalse(r['checks']['no_suspected_heap_loss'])

    def test_missing_fault_type_prevents_heap_pass(self):
        events=[]
        for i in range(1,5):events+=cycle_started(i,'closed')+[sample(i*10000,phase='soak_%03d_settle'%i)]
        events.append({'kind':'phase_start','phase':'soak_005_wifi','host_s':50})
        r=analyze_events(events)
        self.assertIsNone(r['checks']['no_suspected_heap_loss'])
        self.assertIn('wifi',r['heap']['insufficient_types'])

    def test_group_slope_uses_matched_recovery_not_global_spacing(self):
        events=[]
        for n,i in enumerate(range(5,65,5)):
            events+=cycle_started(i,'wifi')+[sample(i*10000,free=44000-64*n,phase='soak_%03d_settle'%i)]
        r=analyze_events(events)
        self.assertFalse(r['checks']['no_suspected_heap_loss'])
        self.assertEqual(r['heap']['matched_trends']['wifi']['free']['bytes_per_matched_recovery'],-64)

    def test_gpio_across_reboots_is_not_evaluable(self):
        events=[line(0,'Starting wake-up'),led(0,1),led(1000,0),line(5000,'Starting wake-up'),led(0,1),led(1000,0),sample(1100)]
        r=analyze_events(events)
        self.assertIsNone(r['checks']['gpio_within_tolerance'])
        self.assertIsNone(r['checks']['timer_edges_during_blocking_attempts'])
        self.assertIsNone(r['checks']['no_suspected_heap_loss'])
        self.assertIsNone(r['led']['edge_count'])

    def test_impossible_heap_measurements_are_rejected(self):
        with self.assertRaises(ValueError):analyze_events([sample(0,free=40000,largest=41000)])

    def test_dropped_edges_and_reboots_invalidate_evidence(self):
        r=analyze_events([line(0,'Starting wake-up'),line(2000,'Starting wake-up'),sample(3000,drops=4)])
        self.assertEqual(r['startup_count'],2)
        self.assertFalse(r['checks']['no_reboots'])
        self.assertFalse(r['checks']['complete_gpio_capture'])

if __name__=='__main__':unittest.main()
