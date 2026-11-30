import csv,json,argparse
from pathlib import Path
import numpy as np
import matplotlib
matplotlib.use('Agg')
import matplotlib.pyplot as plt
parser=argparse.ArgumentParser(description='Plot steady, rapid-change, correction and low-tone board evidence')
parser.add_argument('run',type=Path)
ROOT=parser.parse_args().run
rows=list(csv.DictReader((ROOT/'metrics.csv').open()))
out=ROOT/'figures'
out.mkdir(exist_ok=True)
def save(fig,name):
 fig.tight_layout()
 for ext in ('svg','pdf'):fig.savefig(out/(name+'.'+ext))
 plt.close(fig)
# Per-frequency independent trials, including the low-note spread.
freq=[];errors=[]
for r in rows:
 if r['case'].startswith('B_') and r['mae_cents']:
  n=int(r['case'][2:]);freq.append(440*2**((n-69)/12));errors.append(float(r['mae_cents']))
fig,ax=plt.subplots(figsize=(7,3.6));ax.scatter(freq,errors,alpha=.7)
ax.set(xscale='log',xlabel='Reference frequency (Hz)',ylabel='Absolute error (cents)')
ax.set_xticks(sorted(set(freq)),[f'{x:.1f}' for x in sorted(set(freq))]);ax.grid(alpha=.25)
save(fig,'steady_error')
# Duty of correct/incorrect/missing frames is separate from per-note hit probability.
fig,ax=plt.subplots(figsize=(7,3.6))
for ms in (80,100,150,200):
 v=[float(r['hits'])/float(r['total'])*100 for r in rows if r['case']==f'C_{ms}' and r['hits']!='']
 ax.scatter([ms]*len(v),v,marker='o',color='#246c61')
ax.set(xlabel='Note duration (ms)',ylabel='Per-run hit rate (%)',ylim=(0,105));ax.grid(alpha=.25)
save(fig,'live_repeats')
# Demonstrate real 3rd-note wrong/correct event from a successful correction prefix.
r=list(csv.DictReader((ROOT/'D_wrong-02/events.csv').open()))[:6]
fig,ax=plt.subplots(figsize=(7,3.6))
for event in r:
 t=float(event['sample'])/16000; m=int(event['midi']); wrong=event['result']=='WRONG'
 ax.scatter(t,m,color='#b34842' if wrong else '#246c61')
 ax.annotate(f"#{event['position']} {'wrong' if wrong else 'correct'}",(t,m),xytext=(3,7),textcoords='offset points',fontsize=8)
ax.set(xlabel='Time after practice start (s)',ylabel='Detected MIDI');ax.grid(alpha=.3)
save(fig,'real_wrong_correction')
# Example weak C3 vs stronger C4 RMS, aligned to reference sample time.
fig,ax=plt.subplots(figsize=(7,3.6))
for name in ('B_48-01','B_60-01'):
 d=ROOT/name;m=json.loads((d/'metrics.json').read_text())
 blocks=np.loadtxt(d/'blocks.csv',delimiter=',',skiprows=1)
 ax.plot((blocks[:,0]-m['offset_samples'])/16000,blocks[:,1],label='C3' if '48' in name else 'C4')
ax.set(xlabel='Estimated reference time (s)',ylabel='Block RMS / FS')
ax.legend();ax.grid(alpha=.2)
save(fig,'low_frequency_response')
