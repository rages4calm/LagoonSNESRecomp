from pathlib import Path
import sys,os,subprocess,re,json,concurrent.futures
import argparse,hashlib
from PIL import Image,ImageChops
sys.path.insert(0,str(Path(__file__).resolve().parent));from tas_route import Snapshot
parser=argparse.ArgumentParser(description='Verify the shared modal-resource wait using a privately built Atlas Preview. No game data is bundled.')
parser.add_argument('player',type=Path);parser.add_argument('output',type=Path);args=parser.parse_args()
exe=args.player.resolve(strict=True);base=args.output.resolve();base.mkdir(parents=True,exist_ok=False)
routes={'shop':('11101 11651 joy 4 1\n11660 11737 joy 4 1\n11745 11855 joy 6 1\n11861 11891 joy 4 1\n12020 12069 joy 4 1\n12074 12095 joy 6 1\n12101 12128 joy 4 1\n',12750),'portrait':('11101 11157 joy 4 1\n11164 11292 joy 6 1\n11300 11345 joy 4 1\n',11850)}
def run(case):
 name,on=case;w=base/(name+('-new' if on else '-old'));w.mkdir(exist_ok=False);os.link(exe,w/'Game.exe');(w/'input.tsv').write_text(routes[name][0]);n=routes[name][1]-(40 if on else 0)
 cmd=[str(w/'Game.exe'),'--headless','--mute','--auto-disk','--frames',str(n),'--input-events','input.tsv','--lagoon-modal-check','--lagoon-guest-fixes','--state-slot','end.rrstate','--state-save-at',str(n-1),'--capture','end.ppm']
 if not on:cmd+=['--lagoon-no-guest-fixes']
 with (w/'run.log').open('w') as log:subprocess.run(cmd,cwd=w,stdout=log,stderr=subprocess.STDOUT,check=True,timeout=120)
 s=Snapshot(w/'end.rrstate');waits=[int(x) for x in re.findall(r'\[modal-wait\] frames=(\d+)',(w/'run.log').read_text())]
 stats={'gold':s.word(0x4d06),'flags':bytes(s.data[s.ram+0x4cae:s.ram+0x4cee]).hex(),'items':bytes(s.data[s.ram+0x4d0e:s.ram+0x4d18]).hex(),'hp':s.byte(0x4cff)}
 out={'wait_frames':waits,'site':hex(s.word(0x60f6)),'retry_site':hex(s.word(0x60cc)),'modal':s.byte(0x4d2f),'area':s.byte(0xeccc),'stats':stats,'story_wait':bytes(s.data[s.ram+0xd306:s.ram+0xd320]).hex()};(w/'summary.json').write_text(json.dumps(out,indent=2));print(name,on,out,flush=True)
with concurrent.futures.ThreadPoolExecutor(max_workers=2) as pool:list(pool.map(run,[(n,b) for n in routes for b in [False,True]]))

checks={}
for name in routes:
 old=json.loads((base/(name+'-old')/'summary.json').read_text());new=json.loads((base/(name+'-new')/'summary.json').read_text())
 assert sum(old['wait_frames']) >= 30 and sum(new['wait_frames']) <= 2, 'Successful modal hold not shortened'
 assert old['stats']==new['stats'] and old['story_wait']==new['story_wait'], 'Game state/story timer changed'
 assert old['retry_site']==new['retry_site']=='0x3492', 'Disk retry was changed'
 assert old['site']=='0x3468' and new['site']=='0xfe80'
 assert old['modal']==new['modal']==1
 a=Image.open(base/(name+'-old')/'end.ppm').crop((0,0,256,190));b=Image.open(base/(name+'-new')/'end.ppm').crop((0,0,256,190))
 assert ImageChops.difference(a,b).getbbox() is None, 'Completed UI differs'
 checks[name]={'old_sampled_wait_frames':sum(old['wait_frames']),'new_sampled_wait_frames':sum(new['wait_frames']),'equivalent_ui_40_frames_earlier':True,'quest_inventory_gold_unchanged':True,'retry_and_story_timer_unchanged':True}
 # Test a fresh cancellation in both real shop windows. No input before this is a separate no-auto-action check.
 if name=='shop':
  for mode in ['old','new']:
   w=base/(name+'-'+mode);state=Snapshot(w/'end.rrstate');f=state.input_frame;(w/'cancel.tsv').write_text(f'{f+1} {f+9} joy 0 1\n')
   cmd=[str(w/'Game.exe'),'--headless','--mute','--auto-disk','--frames','300','--input-events','cancel.tsv','--state-slot','end.rrstate','--state-load-start','--state-save-at','299','--lagoon-guest-fixes']
   if mode=='old':cmd+=['--lagoon-no-guest-fixes']
   with (w/'cancel.log').open('w') as log:subprocess.run(cmd,cwd=w,stdout=log,stderr=subprocess.STDOUT,check=True,timeout=90)
   state=Snapshot(w/'end.rrstate');assert state.word(0x4d06)==old['stats']['gold'] and state.byte(0x4d2f)==0,'Cancel failed or unintended purchase'
  checks[name]['fresh_cancel_passed']=True
 for mode in ['old','new']:
  w=base/(name+'-'+mode);(w/'end.rrstate').unlink();(w/'end.ppm').unlink();(w/'Game.exe').unlink()
receipt={'passed':True,'player_sha256':hashlib.sha256(exe.read_bytes()).hexdigest(),'cases':checks,'scope':'Focused shop and portrait replays; not a full campaign or a physical audio-latency guarantee'}
(base/'receipt.json').write_text(json.dumps(receipt,indent=2));print(json.dumps(receipt))
