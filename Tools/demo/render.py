"""Renders six settings through the plugin and levels them to -16 LUFS.

render.py DWRENDER PLUGIN.vst3 PARTS_DIR [--amp X.nam --cab Y.wav]
Without --amp and --cab the built-in drive and filter are used. Needs a display (xvfb-run) and ffmpeg.
"auto" entries are [parameter name, start s, from, to, ramp s]; from and to are 0..1 over the knob's travel.
"""
import argparse, json, os, re, subprocess
p=argparse.ArgumentParser(); p.add_argument('dwrender'); p.add_argument('plugin'); p.add_argument('parts'); p.add_argument('--amp',default=''); p.add_argument('--cab',default='')
a=p.parse_args(); D=os.path.abspath(a.parts); a.amp=a.amp and os.path.abspath(a.amp); a.cab=a.cab and os.path.abspath(a.cab)
wall=dict(s2on=1,s3on=1)
J=[]
def job(out,inp,st,auto=()): J.append(dict(amp=a.amp,cab=a.cab,**{'in':f'{D}/{inp}','out':f'{D}/r_{out}.wav','set':dict(dict(feedback=0,howl=0,sub=0,level=-4),**st),'auto':list(auto)}))
job('1','riff.wav',dict(input=0))
job('2','riff.wav',dict(input=8,sub=55,**wall))
job('3','chords.wav',dict(input=6,feedback=70,harmonic=2,bloom=2,decay=60,sub=20,**wall),[['Feedback',29,.7,0,2.0]])
job('4','melody.wav',dict(input=6,freezeSource=0,freezeFade=2,freezeLevel=0,sub=40,feedback=35,harmonic=1,bloom=3,decay=4),[['Freeze',2.6,0,1,0],['Freeze',35,1,0,0]])
job('5','sparse.wav',dict(input=10,howl=0,distance=4,freezeSource=1,freezeFade=1.5,freezeLevel=-6,sub=30,**wall),[['Howl',3,0,.45,4],['Distance',9,.5,.15,8],['Freeze',19,0,1,0],['Distance',24,.15,.7,6],['Howl',30,.45,0,3],['Freeze',33,1,0,0]])
job('6','full.wav',dict(input=8,sub=50,feedback=0,harmonic=2,bloom=3,decay=60,freezeFade=3,freezeLevel=0,s4on=1,**wall),[['Feedback',17.9,0,.65,2],['Freeze',20.5,0,1,0],['Feedback',40,.65,0,4],['Freeze',43,1,0,0]])
json.dump(J,open(f'{D}/jobs.json','w'))
subprocess.run([os.path.abspath(a.dwrender),os.path.abspath(a.plugin),f'{D}/jobs.json'],check=True)
names=['Amp only','Wall and Sub','Endless feedback','Freeze drone with melody','Howl and Freeze before amp','Everything']
for i,n in enumerate(names,1):
    f=f'{D}/r_{i}.wav'
    log=subprocess.run(['ffmpeg','-hide_banner','-i',f,'-af','ebur128=peak=true','-f','null','-'],capture_output=True,text=True).stderr.split('Summary')[-1]
    lufs=float(re.search(r'I:\s+(-?[\d.]+)',log)[1]); peak=float(re.search(r'Peak:\s+(-?[\d.]+)',log)[1]); g=min(-16-lufs,-1-peak)
    subprocess.run(['ffmpeg','-v','error','-y','-i',f,'-af',f'volume={g}dB','-b:a','256k',f'{D}/{i} {n}.mp3'],check=True); print(f'{i} {n}: {lufs} LUFS, gain {g:.1f} dB')
